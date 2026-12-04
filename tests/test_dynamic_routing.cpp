#include "../src/dynamic_routing.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>

using namespace std;
using namespace baseline;
using namespace routing;

static size_t checks=0;
static void check(bool ok,const string& message) {
    if(!ok) throw runtime_error(message);
    ++checks;
}

static const auto& ids=dp::SELECTED_SENSORS;
static const string& a=ids[1]; // R2
static const string& b=ids[0]; // R1
static const string& c=ids[5]; // R6

static PredictionSnapshot sample(size_t frame,double first,double second,
                                 ObservationSource source=ObservationSource::Manual) {
    PredictionSnapshot p;
    p.source=source; p.method=ForecastMethod::Persistence;
    p.horizonSteps=3; p.framesAccepted=frame;
    long long start=0;
    check(dp::parseTimestamp("2026-12-04 10:00:00",start),"sample time");
    p.originTime=start+static_cast<long long>(frame-1)*300;
    p.targetTime=p.originTime+900;
    p.step.frame.timestamp=p.originTime;
    p.step.frame.row=source==ObservationSource::Manual?frame-1:frame+99;
    for(size_t i=0;i<6;++i)
        p.predictions.push_back({ids[i],p.originTime,p.targetTime,3,p.method,
            i==1?first:i==0?second:25.0,true,""});
    return p;
}

static vector<DistanceRecord> smallDistances() {
    return {{a,c,3000},{a,b,1000},{b,c,2500}};
}

static string pathText(const vector<string>& path) {
    string text;
    for(const auto& id:path) {
        if(!text.empty()) text+=">";
        auto it=find(ids.begin(),ids.end(),id);
        text+="R"+to_string(it-ids.begin()+1);
    }
    return text;
}

static void closeCost(double got,double want,const string& message) {
    check(isfinite(got) && isfinite(want) &&
          abs(got-want)<=1e-10*max(1.0,abs(want)),message);
}

// Independent exhaustive simple-path oracle. Test-only, not a second production planner.
struct OraclePath { double cost; vector<string> path; };
static void enumerate(const ForecastSnapshot& f,const vector<DistanceRecord>& roads,
                      const string& end,vector<string>& path,double cost,vector<OraclePath>& out) {
    if(path.back()==end) {out.push_back({cost,path}); return;}
    const auto* sensor=f.find(path.back());
    if(!sensor || !sensor->available) return;
    const string current=path.back();
    for(const auto& road:roads) {
        if(road.from!=current || find(path.begin(),path.end(),road.to)!=path.end()) continue;
        double weight=road.distanceM/(sensor->speedMph*26.8224);
        path.push_back(road.to);
        enumerate(f,roads,end,path,cost+weight,out);
        path.pop_back();
    }
}

static void verifyOracle(const DynamicRouteSnapshot& r,const vector<DistanceRecord>& roads) {
    vector<OraclePath> paths;
    vector<string> path{r.from};
    if(r.routingForecast.find(r.from)->available)
        enumerate(r.routingForecast,roads,r.to,path,0,paths);
    sort(paths.begin(),paths.end(),[](const OraclePath& x,const OraclePath& y){return x.cost<y.cost;});
    check(r.best.reachable==!paths.empty(),"oracle availability");
    if(paths.empty()) {check(!r.alternative.reachable,"unavailable alternative"); return;}
    closeCost(r.best.etaMinutes,paths[0].cost,"oracle best cost");
    auto chosen=find_if(paths.begin(),paths.end(),[&](const OraclePath& q){return q.path==r.best.path;});
    check(chosen!=paths.end(),"best path valid");
    closeCost(r.best.etaMinutes,chosen->cost,"best path cost");
    auto alt=find_if(paths.begin(),paths.end(),[&](const OraclePath& q){return q.path!=r.best.path;});
    check(r.alternative.reachable==(alt!=paths.end()),"oracle alternative availability");
    if(alt!=paths.end()) {
        closeCost(r.alternative.etaMinutes,alt->cost,"oracle second best");
        check(r.alternative.path!=r.best.path,"distinct alternative");
        auto actual=find_if(paths.begin(),paths.end(),[&](const OraclePath& q){return q.path==r.alternative.path;});
        check(actual!=paths.end(),"alternative path valid");
        closeCost(r.alternative.etaMinutes,actual->cost,"alternative path cost");
    }
}

static void unitTests() {
    auto roads=smallDistances();
    DynamicRouter router(roads,"r2","R6");
    auto p=sample(1,30,30);
    reverse(p.predictions.begin(),p.predictions.end());
    auto r=router.update(p);
    check(r.accepted && r.snapshot && !r.snapshot->historicalRow &&
          r.snapshot->routingForecast.originRow==NO_HISTORICAL_ROW,"manual provenance");
    check(r.snapshot->best.path==vector<string>{a,c},"initial direct");
    closeCost(r.snapshot->best.etaMinutes,3000/(30*26.8224),"direct cost");
    closeCost(r.snapshot->alternative.etaMinutes,3500/(30*26.8224),"alternative cost");
    for(size_t i=0;i<6;++i) check(r.snapshot->routingForecast.sensors[i].sensorId==ids[i],"canonical order");
    verifyOracle(*r.snapshot,roads);
    r=router.update(sample(2,30,75));
    check(r.accepted && r.snapshot->best.path==vector<string>{a,b,c},"switch to waypoint");
    closeCost(r.snapshot->best.etaMinutes,1000/(30*26.8224)+2500/(75*26.8224),"waypoint cost");
    verifyOracle(*r.snapshot,roads);
    r=router.update(sample(3,30,30));
    check(r.snapshot->best.path==vector<string>{a,c},"switch back");
    r=router.update(sample(4,40,30));
    check(r.snapshot->best.path==vector<string>{a,c},"same route updated ETA");
    closeCost(r.snapshot->best.etaMinutes,3000/(40*26.8224),"changed ETA");
    const auto before=*router.latest();
    auto reject=[&](PredictionSnapshot bad) {
        auto x=router.update(bad);
        check(!x.accepted && !x.snapshot && router.latest()->framesAccepted==before.framesAccepted &&
              router.latest()->best.etaMinutes==before.best.etaMinutes,"rejected snapshot atomicity");
    };
    reject(sample(4,30,30));
    auto bad=sample(5,30,30); bad.originTime=before.originTime; reject(bad);
    bad=sample(5,30,30); bad.predictions.pop_back(); reject(bad);
    bad=sample(5,30,30); bad.predictions[5].sensorId=ids[0]; reject(bad);
    bad=sample(5,30,30); bad.predictions[5].sensorId="unknown"; reject(bad);
    bad=sample(5,30,30); bad.targetTime+=1; reject(bad);
    bad=sample(5,30,30); bad.predictions[0].originTime++; reject(bad);
    bad=sample(5,30,30); bad.horizonSteps=4; reject(bad);
    bad=sample(5,30,30); bad.method=static_cast<ForecastMethod>(99); reject(bad);
    bad=sample(5,30,30); bad.source=static_cast<ObservationSource>(99); reject(bad);
    bad=sample(5,30,30); bad.step.frame.row++; reject(bad);
    reject(sample(5,30,30,ObservationSource::Historical));

    p=sample(5,30,75); p.predictions[1].available=false; p.predictions[1].reason="missing";
    r=router.update(p);
    check(r.accepted && !r.snapshot->best.reachable && !r.snapshot->directEtaMinutes &&
          !r.snapshot->reason.empty() && router.latest()->framesAccepted==5 &&
          isinf(r.snapshot->best.etaMinutes),"new unavailable route replaces old");
    check(r.snapshot->best.originTime==p.originTime && r.snapshot->alternative.targetTime==p.targetTime,"unavailable metadata");
    p=sample(6,30,75); p.predictions[0].available=false; p.predictions[0].reason="missing";
    r=router.update(p);
    check(r.snapshot->best.path==vector<string>{a,c} && !r.snapshot->alternative.reachable,"source recovers; intermediate unavailable");
    p=sample(7,30,75); p.predictions[5].available=false; p.predictions[5].reason="missing";
    r=router.update(p);
    check(r.snapshot->best.path==vector<string>{a,b,c},"destination may be unavailable");
    verifyOracle(*r.snapshot,roads);
    for(double invalid:{0.0,-1.0,dp::NAN_VALUE,numeric_limits<double>::infinity(),numeric_limits<double>::max()}) {
        p=sample(router.latest()->framesAccepted+1,invalid,75);
        r=router.update(p);
        check(r.accepted && !r.snapshot->best.reachable && !r.snapshot->routingForecast.find(a)->available,"invalid speed unavailable");
        check(isnan(invalid)?isnan(p.predictions[1].speedMph):p.predictions[1].speedMph==invalid,"raw prediction preserved");
    }
    DynamicRouter floor(roads,a,c,{40});
    r=floor.update(sample(1,39.9,75));
    check(r.accepted && !r.snapshot->best.reachable,"floor unavailable");
    r=floor.update(sample(2,40,75));
    check(r.snapshot->best.reachable,"floor equality");
    DynamicRouter unreachable({{a,b,1000}},a,c);
    r=unreachable.update(sample(1,30,30));
    check(r.accepted && !r.snapshot->best.reachable && r.snapshot->reason=="no reachable waypoint route","unreachable");
    DynamicRouter same(roads,a,a);
    r=same.update(sample(1,30,30));
    check(r.snapshot->best.reachable && r.snapshot->best.path==vector<string>{a} &&
          r.snapshot->best.etaMinutes==0 && !r.snapshot->alternative.reachable,"same endpoint");
    r=same.update(sample(2,0,30));
    check(!r.snapshot->best.reachable,"same endpoint unavailable source");
    router.reset();
    check(!router.latest(),"reset");
    r=router.update(sample(1,30,75,ObservationSource::Historical));
    check(r.accepted && r.snapshot->historicalRow==100 && r.snapshot->best.originRow==100,"historical row");
    for(const string endpoint:{"unknown","R7"}) {
        try {DynamicRouter invalid(roads,endpoint,c); throw logic_error("bad endpoint accepted");}
        catch(const invalid_argument&) {}
    }
    try {DynamicRouter invalid(roads,a,c,{-1}); throw logic_error("bad floor accepted");}
    catch(const invalid_argument&) {}
    auto duplicate=roads; duplicate.push_back(roads[0]);
    try {DynamicRouter invalid(duplicate,a,c); throw logic_error("bad distance accepted");}
    catch(const invalid_argument&) {}
    // Real manual session, fixture-free persistence; six consecutive input frames.
    WindowForecaster f;
    PredictionSession manual(f,{ForecastMethod::Persistence,3,1000});
    DynamicRouter manualRouter(roads,a,c);
    for(size_t k=1;k<=8;++k) {
        auto time=sample(k,30,30).originTime;
        auto input=manual.submitText(dp::formatTimestamp(time),k==7?
            "R1=75 R2=30 R3=25 R4=25 R5=25 R6=25":
            "R1=30 R2=30 R3=25 R4=25 R5=25 R6=25");
        check(input.accepted && input.snapshot,"manual snapshot");
        auto result=manualRouter.update(*input.snapshot);
        check(result.accepted && result.snapshot->best.reachable==(k>=6),"manual routing readiness");
        if(k>=6) check(result.snapshot->best.path==(k==7?vector<string>{a,b,c}:vector<string>{a,c}),"manual switch");
    }
    cout<<"DYNAMIC_ROUTING_UNIT_CHECKS="<<checks<<'\n';
}

static string readFile(const string& path) {
    ifstream in(path,ios::binary);
    if(!in) throw runtime_error("cannot read "+path);
    return string(istreambuf_iterator<char>(in),istreambuf_iterator<char>());
}

static const char* methodName(ForecastMethod method) {
    if(method==ForecastMethod::Persistence) return "P";
    if(method==ForecastMethod::LinearRegression) return "LR";
    return "NN";
}

struct Stats {
    size_t frames=0,available=0,unavailable=0,preAvailable=0,preUnavailable=0;
    size_t postAvailable=0,postUnavailable=0,losses=0,recoveries=0,changes=0,comparable=0;
    size_t via=0,directAvailable=0,directBetter=0,etaChanges=0,oracles=0;
    double savings=0,maxSavings=0;
    map<string,size_t> sequences;
    optional<DynamicRouteSnapshot> previous;
    bool viaExample=false,changeExample=false;
};

static void collect(Stats& stats,const DynamicRouteSnapshot& r,size_t row,
                    const vector<DistanceRecord>& roads) {
    ++stats.frames;
    const bool ok=r.best.reachable;
    const bool pre=row<23989;
    if(ok) {++stats.available; if(pre) ++stats.preAvailable; else ++stats.postAvailable;}
    else {++stats.unavailable; if(pre) ++stats.preUnavailable; else ++stats.postUnavailable;}
    if(stats.previous) {
        bool was=stats.previous->best.reachable;
        if(was && !ok) ++stats.losses;
        if(!was && ok) ++stats.recoveries;
        if(was && ok) {
            ++stats.comparable;
            if(stats.previous->best.etaMinutes!=r.best.etaMinutes) ++stats.etaChanges;
            if(stats.previous->best.path!=r.best.path) {
                ++stats.changes;
                if(!stats.changeExample) {
                    cout<<"DYNAMIC_SWITCH method="<<methodName(r.method)<<" horizon="<<r.horizonSteps*5
                        <<" pair="<<pathText({r.from,r.to})<<" row="<<row
                        <<" before="<<pathText(stats.previous->best.path)
                        <<" before_eta="<<stats.previous->best.etaMinutes
                        <<" after="<<pathText(r.best.path)<<" after_eta="<<r.best.etaMinutes<<'\n';
                    stats.changeExample=true;
                }
            }
        }
    }
    if(ok) {
        ++stats.sequences[pathText(r.best.path)];
        if(r.best.path.size()>2) {
            ++stats.via;
            if(!stats.viaExample) {
                cout<<"DYNAMIC_VIA method="<<methodName(r.method)<<" horizon="<<r.horizonSteps*5
                    <<" pair="<<pathText({r.from,r.to})<<" row="<<row<<" path="<<pathText(r.best.path)
                    <<" eta="<<r.best.etaMinutes<<" direct_eta="<<r.directEtaMinutes.value_or(-1)<<'\n';
                stats.viaExample=true;
            }
        }
        double total=0;
        for(const auto& leg:r.best.legs) {
            const auto* upstream=r.routingForecast.find(leg.from);
            check(upstream && upstream->available && upstream->speedMph==leg.speedMph,"upstream speed");
            closeCost(leg.minutes,leg.distanceM/(leg.speedMph*26.8224),"independent edge");
            total+=leg.minutes;
        }
        closeCost(total,r.best.etaMinutes,"sum of route legs");
    } else check(r.best.path.empty() && isinf(r.best.etaMinutes) && !r.reason.empty(),"unavailable current route");
    if(r.directEtaMinutes) {
        ++stats.directAvailable;
        check(ok && r.best.etaMinutes<=*r.directEtaMinutes+1e-10,"best no slower than direct");
        double saving=max(0.0,*r.directEtaMinutes-r.best.etaMinutes);
        if(saving>1e-10) ++stats.directBetter;
        stats.savings+=saving;
        stats.maxSavings=max(stats.maxSavings,saving);
    }
    if(row%997==0 || row==23989 || row==34271 ||
       (stats.previous && stats.previous->best.path!=r.best.path)) {
        verifyOracle(r,roads);
        ++stats.oracles;
    }
    stats.previous=r;
}

static void fullTests() {
    const auto series=loadTrafficSeries(BaselineConfig().dataPath);
    check(series.rows()==34272 && series.sensors==ids && !series.status.empty(),"full dataset");
    const auto roads=loadSensorDistances("data/sensor_distances.csv");
    check(roads.size()==30,"full topology");
    vector<string> paths,before;
    for(int h:{3,6}) for(const auto& id:ids) {
        paths.push_back("models/metr_la_v1/"+id+"_"+to_string(h*5)+".nn");
        before.push_back(readFile(paths.back()));
    }
    const SessionModels models(series);
    const auto& f=models.forecaster();
    const vector<pair<string,string>> pairs={{a,c},{a,ids[2]}};
    size_t updates=0,oracles=0;
    cout<<fixed<<setprecision(8);
    for(int h:{3,6}) for(auto method:{ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork}) {
        PredictionSession session(f,{method,h,1000},series);
        vector<DynamicRouter> routers;
        for(const auto& pair:pairs) routers.emplace_back(roads,pair.first,pair.second);
        vector<Stats> stats(pairs.size());
        for(size_t row=0;row<series.rows();++row) {
            auto p=session.advance();
            check(p && p->step.frame.row==row && p->framesAccepted==row+1,"full session frame");
            for(size_t j=0;j<routers.size();++j) {
                auto result=routers[j].update(*p);
                check(result.accepted && result.snapshot && result.snapshot->historicalRow==row &&
                      result.snapshot->originTime==series.times[row] &&
                      result.snapshot->targetTime==series.times[row]+h*300 &&
                      result.snapshot->method==method && result.snapshot->horizonSteps==h,"dynamic metadata");
                if(method!=ForecastMethod::Persistence && row<23989)
                    check(!result.snapshot->best.reachable,"pretraining cutoff");
                collect(stats[j],*result.snapshot,row,roads);
                ++updates;
            }
        }
        check(session.state()==SessionState::Ended && !session.advance(),"historical end");
        for(size_t j=0;j<stats.size();++j) {
            auto& s=stats[j];
            check(s.frames==34272 && s.available+s.unavailable==s.frames &&
                  s.preAvailable+s.preUnavailable==23989 &&
                  s.postAvailable+s.postUnavailable==10283 &&
                  s.available==s.preAvailable+s.postAvailable,"partition counts");
            check(s.directAvailable==s.available && s.via<=s.available && s.changes<=s.comparable,"complete graph counts");
            if(method!=ForecastMethod::Persistence) check(s.preAvailable==0,"learned cutoff count");
            size_t sum=0; for(const auto& kv:s.sequences) sum+=kv.second;
            check(sum==s.available,"route sequence counts");
            oracles+=s.oracles;
            cout<<"DYNAMIC_STATS method="<<methodName(method)<<" horizon="<<h*5
                <<" pair="<<pathText({pairs[j].first,pairs[j].second})<<" frames="<<s.frames
                <<" available="<<s.available<<" unavailable="<<s.unavailable
                <<" pre_available="<<s.preAvailable<<" pre_unavailable="<<s.preUnavailable
                <<" post_available="<<s.postAvailable<<" post_unavailable="<<s.postUnavailable
                <<" losses="<<s.losses<<" recoveries="<<s.recoveries
                <<" changes="<<s.changes<<" consecutive_available="<<s.comparable
                <<" eta_changes="<<s.etaChanges<<" distinct="<<s.sequences.size()<<" via="<<s.via
                <<" direct_available="<<s.directAvailable<<" faster_than_direct="<<s.directBetter
                <<" mean_saving_min="<<(s.directAvailable?s.savings/s.directAvailable:0)
                <<" max_saving_min="<<s.maxSavings<<" oracles="<<s.oracles<<'\n';
            for(const auto& kv:s.sequences)
                cout<<"DYNAMIC_SEQUENCE method="<<methodName(method)<<" horizon="<<h*5
                    <<" pair="<<pathText({pairs[j].first,pairs[j].second})
                    <<" path="<<kv.first<<" count="<<kv.second<<'\n';
        }
    }
    check(updates==34272*6*2 && oracles>0,"full update count");
    for(size_t i=0;i<paths.size();++i) check(readFile(paths[i])==before[i],"frozen checkpoint bytes");
    cout<<"DYNAMIC_EQUIVALENCE frames_per_configuration=34272 configurations=6 pairs=2 updates="<<updates
        <<" oracle_checks="<<oracles<<" checkpoints_unchanged=12\n";
}

int main(int argc,char** argv) {
    try {
        if(argc==1) unitTests();
        else if(argc==2 && string(argv[1])=="--full") {
            if(!filesystem::exists(BaselineConfig().dataPath)) {
                cout<<"Full data absent; no fixture fallback\n"; return 77;
            }
            fullTests();
        } else throw invalid_argument("unexpected argument");
        return 0;
    } catch(const exception& e) {
        cerr<<"DYNAMIC_TEST_FAILED "<<e.what()<<'\n'; return 1;
    }
}
