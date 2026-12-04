#include "dynamic_routing.h"
#include <iomanip>
#include <iostream>

using namespace std;
using namespace baseline;
using namespace routing;

static string label(const string& id) {
    return "R"+to_string(find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),id)-dp::SELECTED_SENSORS.begin()+1);
}

static void displayPath(const RouteResult& route,const string& reason) {
    if(!route.reachable) {cout<<"unavailable: "<<reason; return;}
    for(size_t i=0;i<route.path.size();++i) {
        if(i) cout<<" -> ";
        cout<<label(route.path[i]);
    }
    cout<<" ETA="<<route.etaMinutes<<" min";
}

static void display(const PredictionSnapshot& p,const DynamicRouteSnapshot& route) {
    cout<<(p.source==ObservationSource::Historical?"historical":"illustrative manual")
        <<" frame="<<p.framesAccepted<<" origin="<<dp::formatTimestamp(p.originTime)
        <<" target="<<dp::formatTimestamp(p.targetTime)
        <<" method="<<(p.method==ForecastMethod::NeuralNetwork?"NN":
                        p.method==ForecastMethod::LinearRegression?"LR":"persistence")<<'\n';
    for(const auto& f:p.predictions) {
        cout<<"  "<<label(f.sensorId)<<" ";
        if(f.available) cout<<f.speedMph<<" mph";
        else cout<<"unavailable: "<<f.reason;
        cout<<'\n';
    }
    cout<<"  best: "; displayPath(route.best,route.reason); cout<<'\n';
    cout<<"  alternative: "; displayPath(route.alternative,route.alternativeReason); cout<<'\n';
    for(const auto& leg:route.best.legs)
        cout<<"  leg "<<label(leg.from)<<" -> "<<label(leg.to)<<" distance="<<leg.distanceM
            <<" m speed="<<leg.speedMph<<" mph minutes="<<leg.minutes<<'\n';
}

int main() {
    try {
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        const auto roads=loadSensorDistances("data/sensor_distances.csv");
        const SessionModels models(series);
        const auto& f=models.forecaster();
        cout<<fixed<<setprecision(4);
        PredictionSession historical(f,{ForecastMethod::NeuralNetwork,3,1000},series,series.rows()-8);
        DynamicRouter router(roads,"R2","R6");
        while(auto p=historical.advance()) {
            auto r=router.update(*p);
            if(!r.accepted || !r.snapshot) throw runtime_error(r.reason);
            display(*p,*r.snapshot);
        }
        cout<<"DYNAMIC_HISTORICAL_END frames="<<historical.framesAccepted()<<'\n';
        router.reset();
        PredictionSession manual(f,{ForecastMethod::Persistence,3,1000});
        long long t=0;
        if(!dp::parseTimestamp("2026-12-04 10:00:00",t)) throw logic_error("demo time");
        const auto& ids=dp::SELECTED_SENSORS;
        for(int row=0;row<15;++row) {
            ostringstream line;
            line<<"R1="<<(row==6?80:20)<<" R2=";
            if(row==8) line<<"X"; else line<<40;
            line<<" R3=20 R4=20 R5=20 R6=20";
            auto p=manual.submitText(dp::formatTimestamp(t+row*300),line.str());
            if(!p.accepted || !p.snapshot) throw runtime_error(p.reason);
            auto r=router.update(*p.snapshot);
            if(!r.accepted || !r.snapshot) throw runtime_error(r.reason);
            display(*p.snapshot,*r.snapshot);
            if(row==5 || row==7 || row==14) {
                if(r.snapshot->best.path!=vector<string>{ids[1],ids[5]})
                    throw logic_error("expected direct route");
            } else if(row==6) {
                if(r.snapshot->best.path!=vector<string>{ids[1],ids[0],ids[5]})
                    throw logic_error("expected intermediate waypoint");
            } else if(r.snapshot->best.reachable) throw logic_error("unexpected route during warmup/recovery");
        }
        cout<<"DYNAMIC_DEMO_COMPLETE historical=8 manual=15 direct_via_direct=true recovered=true\n";
        return 0;
    } catch(const exception& e) {
        cerr<<"DYNAMIC_DEMO_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
