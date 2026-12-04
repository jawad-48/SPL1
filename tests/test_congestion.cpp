#include "../src/congestion.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>

using namespace std;
using namespace baseline;
using namespace routing;

static size_t checks=0;
static void check(bool ok,const string& message) {
    if(!ok) throw runtime_error(message);
    ++checks;
}
static bool sameDouble(double a,double b) {return a==b || (isnan(a)&&isnan(b));}
static bool sameForecast(const WindowForecast& a,const WindowForecast& b) {
    return a.sensorId==b.sensorId && a.originTime==b.originTime && a.targetTime==b.targetTime &&
        a.horizonSteps==b.horizonSteps && a.method==b.method && a.available==b.available &&
        a.reason==b.reason && sameDouble(a.speedMph,b.speedMph);
}
static bool sameLeg(const RouteLeg& a,const RouteLeg& b) {
    return a.from==b.from && a.to==b.to && a.distanceM==b.distanceM &&
        a.speedMph==b.speedMph && a.minutes==b.minutes;
}
static void sameRoute(const RouteResult& a,const RouteResult& b) {
    check(a.reachable==b.reachable && a.path==b.path && a.etaMinutes==b.etaMinutes &&
          a.originRow==b.originRow && a.originTime==b.originTime && a.targetTime==b.targetTime &&
          a.horizonSteps==b.horizonSteps && a.legs.size()==b.legs.size() &&
          a.unavailableSensors.size()==b.unavailableSensors.size(),"route result unchanged");
    for(size_t i=0;i<a.legs.size();++i) check(sameLeg(a.legs[i],b.legs[i]),"leg unchanged");
    for(size_t i=0;i<a.unavailableSensors.size();++i)
        check(a.unavailableSensors[i].sensorId==b.unavailableSensors[i].sensorId &&
              a.unavailableSensors[i].reason==b.unavailableSensors[i].reason,"unavailable routing metadata");
}
static void verifyView(const ClassifiedRouteSnapshot& v,const PredictionSnapshot& p,const DynamicRouteSnapshot& r) {
    check(v.traffic.source==p.source && v.traffic.method==p.method &&
          v.traffic.horizonSteps==p.horizonSteps && v.traffic.originTime==p.originTime &&
          v.traffic.targetTime==p.targetTime && v.traffic.framesAccepted==p.framesAccepted &&
          v.traffic.historicalRow==r.historicalRow,"view metadata");
    check(v.route.reason==r.reason && v.route.alternativeReason==r.alternativeReason &&
          v.route.directEtaMinutes==r.directEtaMinutes && v.route.from==r.from && v.route.to==r.to,"route snapshot unchanged");
    sameRoute(v.route.best,r.best);
    sameRoute(v.route.alternative,r.alternative);
    for(size_t i=0;i<6;++i)
        check(sameForecast(v.traffic.sensors[i].forecast,p.predictions[i]),"raw forecast unchanged");
    for(int i=0;i<2;++i) {
        const auto& legs=i==0?v.bestLegs:v.alternativeLegs;
        const auto& original=i==0?r.best.legs:r.alternative.legs;
        check(legs.size()==original.size(),"all legs labeled");
        for(size_t j=0;j<legs.size();++j) {
            check(sameLeg(legs[j].leg,original[j]),"label does not change leg");
            auto it=find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),legs[j].leg.from);
            check(it!=dp::SELECTED_SENSORS.end() &&
                  legs[j].level==v.traffic.sensors[it-dp::SELECTED_SENSORS.begin()].level,"upstream label");
        }
    }
}
static void expectLabel(double speed,CongestionLevel expected,CongestionPolicy policy={}) {
    WindowForecast f;
    f.sensorId=dp::SELECTED_SENSORS[0]; f.speedMph=speed; f.available=true;
    auto result=classifyForecast(f,policy);
    check(result.level==expected && sameForecast(result.forecast,f),"threshold and raw speed");
    check((expected==CongestionLevel::Unavailable)==!result.reason.empty(),"explicit unavailable reason");
}
static void unitTests() {
    using L=CongestionLevel;
    validateCongestionPolicy({});
    for(double x:{nextafter(30.0,0.0),1.0,numeric_limits<double>::denorm_min()}) expectLabel(x,L::Heavy);
    for(double x:{30.0,nextafter(30.0,100.0),nextafter(50.0,0.0)}) expectLabel(x,L::Moderate);
    for(double x:{50.0,nextafter(50.0,100.0),numeric_limits<double>::max()}) expectLabel(x,L::FreeFlow);
    for(double x:{0.0,-1.0,dp::NAN_VALUE,numeric_limits<double>::infinity(),-numeric_limits<double>::infinity()})
        expectLabel(x,L::Unavailable);
    expectLabel(20,L::Moderate,{20,40});
    expectLabel(40,L::FreeFlow,{20,40});
    expectLabel(19.9,L::Heavy,{20,40});
    for(const auto& policy:vector<CongestionPolicy>{{0,50},{-1,50},{30,30},{50,30},{30,dp::NAN_VALUE},{dp::NAN_VALUE,50},{30,numeric_limits<double>::infinity()}}) {
        try {validateCongestionPolicy(policy); throw logic_error("invalid policy accepted");}
        catch(const invalid_argument&) {}
    }
    WindowForecast missing;
    missing.reason="sensor missing"; missing.speedMph=80; missing.available=false;
    auto label=classifyForecast(missing);
    check(label.level==L::Unavailable && label.reason==missing.reason && sameForecast(label.forecast,missing),"explicit unavailable takes priority");
    const auto& ids=dp::SELECTED_SENSORS;
    const vector<DistanceRecord> roads={{ids[1],ids[5],3000},{ids[1],ids[0],1000},{ids[0],ids[5],2500}};
    WindowForecaster f;
    PredictionSession manual(f,{ForecastMethod::Persistence,3,1000});
    DynamicRouter router(roads,"R2","R6");
    check(!classifyLatest(manual),"empty");
    long long start=0;
    check(dp::parseTimestamp("2026-12-04 10:00:00",start),"start");
    for(int row=0;row<15;++row) {
        double speed=row==6?30:row==7?50:row==8?49.99:29.99;
        ostringstream text;
        text<<"R1="<<speed<<" R2=40 R3=55 R4="<<(row==8?"X":"20")<<" R5=50 R6=30";
        if(row==9) {
            const auto before=classifyLatest(manual);
            auto bad=manual.submitText(dp::formatTimestamp(start+row*300),"R1=bad");
            auto after=classifyLatest(manual);
            check(!bad.accepted && !bad.snapshot && before && after &&
                  before->originTime==after->originTime && before->framesAccepted==after->framesAccepted &&
                  before->sensors[0].level==after->sensors[0].level,"rejection preserves labels");
            check(router.latest()->originTime==before->originTime,"route not updated on rejection");
        }
        auto p=manual.submitText(dp::formatTimestamp(start+row*300),text.str());
        check(p.accepted && p.snapshot,"manual frame");
        auto r=router.update(*p.snapshot);
        check(r.accepted && r.snapshot,"manual routing update");
        auto v=classifyRouteSnapshot(*p.snapshot,*r.snapshot);
        verifyView(v,*p.snapshot,*r.snapshot);
        check(v.traffic.sensors[0].level==(row<5?L::Unavailable:row==6?L::Moderate:row==7?L::FreeFlow:row==8?L::Moderate:L::Heavy),"manual threshold transitions");
        check(v.traffic.sensors[3].level==(row<5 || (row>=8 && row<14)?L::Unavailable:L::Heavy),"missing recovery");
        check(classifyLatest(manual)->originTime==p.snapshot->originTime,"latest timestamp");
        auto reordered=*p.snapshot;
        reverse(reordered.predictions.begin(),reordered.predictions.end());
        auto sorted=classifySnapshot(reordered);
        for(size_t i=0;i<6;++i) check(sameForecast(sorted.sensors[i].forecast,p.snapshot->predictions[i]),"canonical order");
        auto bad=*r.snapshot;
        bad.targetTime++;
        try {classifyRouteSnapshot(*p.snapshot,bad); throw logic_error("stale route accepted");}
        catch(const invalid_argument&) {}
        bad=*r.snapshot;
        bad.routingForecast.sensors[0].speedMph=99;
        try {classifyRouteSnapshot(*p.snapshot,bad); throw logic_error("different forecast accepted");}
        catch(const invalid_argument&) {}
        // A routing speed floor does not change the congestion label.
        if(row==5) {
            DynamicRouter floorRouter(roads,"R2","R6",{45});
            auto floor=floorRouter.update(*p.snapshot);
            auto view=classifyRouteSnapshot(*p.snapshot,*floor.snapshot);
            check(!view.route.best.reachable && view.traffic.sensors[1].level==L::Moderate,"route availability separate from label");
        }
    }
    manual.resetManual(); router.reset();
    check(!classifyLatest(manual) && !router.latest(),"reset clears derived state");
    cout<<"CONGESTION_UNIT_CHECKS="<<checks<<'\n';
}

static string readFile(const string& path) {
    ifstream in(path,ios::binary);
    if(!in) throw runtime_error("cannot read "+path);
    return string(istreambuf_iterator<char>(in),istreambuf_iterator<char>());
}
static const char* methodName(ForecastMethod m) {
    return m==ForecastMethod::Persistence?"P":m==ForecastMethod::LinearRegression?"LR":"NN";
}
static size_t oracleLabel(const WindowForecast& f) {
    if(!f.available || !isfinite(f.speedMph) || f.speedMph<=0) return 3;
    if(f.speedMph>=50) return 2;
    if(f.speedMph>=30) return 1;
    return 0;
}
static void fullTests() {
    const auto series=loadTrafficSeries(BaselineConfig().dataPath);
    const auto& ids=dp::SELECTED_SENSORS;
    check(series.rows()==34272 && series.sensors==ids && !series.status.empty(),"full data");
    auto roads=loadSensorDistances("data/sensor_distances.csv");
    check(roads.size()==30,"distance table");
    vector<string> paths,before;
    for(int h:{3,6}) for(const auto& id:ids) {
        paths.push_back("models/metr_la_v1/"+id+"_"+to_string(h*5)+".nn");
        before.push_back(readFile(paths.back()));
    }
    const SessionModels models(series);
    const auto& f=models.forecaster();
    size_t frames=0,classified=0,routeViews=0,legLabels=0;
    cout<<fixed<<setprecision(6);
    for(int h:{3,6}) for(auto m:{ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork}) {
        PredictionSession session(f,{m,h,1000},series);
        DynamicRouter router(roads,"R2","R6");
        size_t counts[6][4]={}, independent[6][4]={}, warmup=0,missing=0,cutoff=0,other=0;
        size_t transitions[6]={}, routeable=0;
        vector<optional<SensorCongestion>> previous(6);
        bool example=false;
        for(size_t row=0;row<series.rows();++row) {
            auto p=session.advance();
            check(p && p->framesAccepted==row+1,"frame");
            auto r=router.update(*p);
            check(r.accepted && r.snapshot,"route update");
            auto v=classifyRouteSnapshot(*p,*r.snapshot);
            verifyView(v,*p,*r.snapshot);
            sameRoute(router.latest()->best,r.snapshot->best);
            sameRoute(router.latest()->alternative,r.snapshot->alternative);
            ++frames; ++routeViews;
            if(r.snapshot->best.reachable) ++routeable;
            legLabels+=v.bestLegs.size()+v.alternativeLegs.size();
            for(size_t s=0;s<6;++s) {
                const auto& raw=p->predictions[s];
                const auto& label=v.traffic.sensors[s];
                auto expected=oracleLabel(raw);
                auto actual=static_cast<size_t>(label.level);
                check(actual<4 && actual==expected && label.forecast.sensorId==ids[s],"independent classification");
                ++counts[s][actual]; ++independent[s][expected]; ++classified;
                if(actual==3) {
                    check(!label.reason.empty(),"unavailability reason");
                    if(raw.reason=="origin before training cutoff") ++cutoff;
                    else if(p->step.windows[s].state==WindowState::WarmingUp) ++warmup;
                    else if(p->step.windows[s].state==WindowState::Unavailable) ++missing;
                    else ++other;
                }
                if(previous[s] && previous[s]->level!=label.level) {
                    ++transitions[s];
                    if(!example && previous[s]->level!=CongestionLevel::Unavailable && label.level!=CongestionLevel::Unavailable) {
                        cout<<"CONGESTION_TRANSITION method="<<methodName(m)<<" horizon="<<h*5
                            <<" sensor="<<ids[s]<<" row="<<row<<" before="<<congestionLabel(previous[s]->level)
                            <<" before_mph="<<previous[s]->forecast.speedMph<<" after="<<congestionLabel(label.level)
                            <<" after_mph="<<raw.speedMph<<'\n';
                        example=true;
                    }
                }
                previous[s]=label;
            }
        }
        check(session.state()==SessionState::Ended && !session.advance(),"end");
        size_t total[4]={}, totalTransitions=0;
        for(size_t s=0;s<6;++s) {
            size_t sum=0;
            for(size_t k=0;k<4;++k) {check(counts[s][k]==independent[s][k],"independent aggregate"); sum+=counts[s][k]; total[k]+=counts[s][k];}
            check(sum==34272,"per sensor denominator");
            totalTransitions+=transitions[s];
            cout<<"CONGESTION_SENSOR method="<<methodName(m)<<" horizon="<<h*5<<" sensor="<<ids[s]
                <<" heavy="<<counts[s][0]<<" moderate="<<counts[s][1]<<" free="<<counts[s][2]
                <<" unavailable="<<counts[s][3]<<" transitions="<<transitions[s]<<'\n';
        }
        check(total[0]+total[1]+total[2]+total[3]==205632 &&
              total[3]==warmup+missing+cutoff+other,"configuration denominator and reasons");
        check(routeable==(m==ForecastMethod::Persistence?32234u:9464u),"Task 25 available route count");
        cout<<"CONGESTION_STATS method="<<methodName(m)<<" horizon="<<h*5<<" total=205632 available="
            <<total[0]+total[1]+total[2]<<" heavy="<<total[0]<<" moderate="<<total[1]<<" free="<<total[2]
            <<" unavailable="<<total[3]<<" warmup="<<warmup<<" missing="<<missing<<" cutoff="<<cutoff
            <<" other="<<other<<" transitions="<<totalTransitions<<" routeable="<<routeable<<'\n';
    }
    check(frames==34272*6 && routeViews==frames && classified==frames*6,"full verification counts");
    for(size_t i=0;i<paths.size();++i) check(readFile(paths[i])==before[i],"frozen checkpoint unchanged");
    cout<<"CONGESTION_EQUIVALENCE frames="<<frames<<" classifications="<<classified
        <<" route_views="<<routeViews<<" leg_labels="<<legLabels<<" checkpoints_unchanged=12\n";
}
int main(int argc,char** argv) {
    try {
        if(argc==1) unitTests();
        else if(argc==2 && string(argv[1])=="--full") {
            if(!filesystem::exists(BaselineConfig().dataPath)) {cout<<"Full data absent; no fixture fallback\n"; return 77;}
            fullTests();
        } else throw invalid_argument("unexpected argument");
        return 0;
    } catch(const exception& e) {cerr<<"CONGESTION_TEST_FAILED "<<e.what()<<'\n'; return 1;}
}
