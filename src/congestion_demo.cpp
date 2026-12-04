#include "congestion.h"
#include <iomanip>
#include <iostream>

using namespace std;
using namespace baseline;
using namespace routing;

static void display(const ClassifiedRouteSnapshot& v) {
    const auto& t=v.traffic;
    cout<<(t.source==ObservationSource::Historical?"historical":"illustrative manual")
        <<" frame="<<t.framesAccepted<<" origin="<<dp::formatTimestamp(t.originTime)
        <<" target="<<dp::formatTimestamp(t.targetTime)<<" method="
        <<(t.method==ForecastMethod::NeuralNetwork?"NN":t.method==ForecastMethod::LinearRegression?"LR":"P")
        <<" horizon="<<t.horizonSteps*5<<'\n';
    for(const auto& s:t.sensors) {
        cout<<"  "<<s.forecast.sensorId<<" ";
        if(s.forecast.available) cout<<s.forecast.speedMph<<" mph ";
        cout<<congestionLabel(s.level);
        if(!s.reason.empty()) cout<<": "<<s.reason;
        cout<<'\n';
    }
    cout<<"  best: ";
    if(v.route.best.reachable) {
        for(const auto& id:v.route.best.path) cout<<id<<" ";
        cout<<"ETA="<<v.route.best.etaMinutes<<" min\n";
        for(const auto& leg:v.bestLegs)
            cout<<"    "<<leg.leg.from<<" -> "<<leg.leg.to<<" "<<congestionLabel(leg.level)<<'\n';
    } else cout<<"unavailable: "<<v.route.reason<<'\n';
    cout<<"  alternative: ";
    if(v.route.alternative.reachable) {
        for(const auto& id:v.route.alternative.path) cout<<id<<" ";
        cout<<"ETA="<<v.route.alternative.etaMinutes<<" min\n";
        for(const auto& leg:v.alternativeLegs)
            cout<<"    "<<leg.leg.from<<" -> "<<leg.leg.to<<" "<<congestionLabel(leg.level)<<'\n';
    } else cout<<"unavailable: "<<v.route.alternativeReason<<'\n';
}

int main() {
    try {
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        const auto roads=loadSensorDistances("data/sensor_distances.csv");
        const SessionModels models(series);
        const auto& f=models.forecaster();
        cout<<fixed<<setprecision(4)<<"Illustrative absolute-speed labels; not validated road congestion measurements\n";
        PredictionSession historical(f,{ForecastMethod::NeuralNetwork,3,1000},series,series.rows()-8);
        DynamicRouter router(roads,"R2","R6");
        while(auto p=historical.advance()) {
            auto r=router.update(*p);
            if(!r.accepted || !r.snapshot) throw runtime_error(r.reason);
            display(classifyRouteSnapshot(*p,*r.snapshot));
        }
        router.reset();
        PredictionSession manual(f,{ForecastMethod::Persistence,3,1000});
        long long start=0;
        if(!dp::parseTimestamp("2026-12-04 10:00:00",start)) throw logic_error("demo time");
        const double sequence[]={29.99,30,49.99,50};
        for(int row=0;row<15;++row) {
            auto timestamp=dp::formatTimestamp(start+row*300);
            if(row==9) {
                auto old=classifyLatest(manual);
                auto rejected=manual.submitText(timestamp,"R1=bad");
                auto now=classifyLatest(manual);
                if(rejected.accepted || !old || !now || old->originTime!=now->originTime)
                    throw logic_error("rejected update changed labels");
                cout<<"CONGESTION_REJECT unchanged_frame="<<now->framesAccepted<<'\n';
            }
            double speed=row>=5 && row<=8?sequence[row-5]:29.99;
            ostringstream line;
            line<<"R1="<<speed<<" R2=40 R3=55 R4="<<(row==8?"X":"20")<<" R5=50 R6=30";
            auto p=manual.submitText(timestamp,line.str());
            if(!p.accepted || !p.snapshot) throw runtime_error(p.reason);
            auto r=router.update(*p.snapshot);
            if(!r.accepted || !r.snapshot) throw runtime_error(r.reason);
            auto v=classifyRouteSnapshot(*p.snapshot,*r.snapshot);
            display(v);
            if(row>=5 && row<=8)
                cout<<"CONGESTION_BOUNDARY speed="<<speed<<" label="<<congestionLabel(v.traffic.sensors[0].level)<<'\n';
        }
        auto last=classifyLatest(manual);
        if(!last || last->sensors[3].level!=CongestionLevel::Heavy)
            throw logic_error("missing sensor did not recover");
        manual.resetManual(); router.reset();
        if(classifyLatest(manual) || router.latest()) throw logic_error("reset mismatch");
        cout<<"CONGESTION_DEMO_COMPLETE historical=8 manual=15 recovered=true reset=true\n";
        return 0;
    } catch(const exception& e) {
        cerr<<"CONGESTION_DEMO_FAILED "<<e.what()<<'\n'; return 1;
    }
}
