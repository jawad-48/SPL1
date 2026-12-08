#include "prediction_session.h"
#include "route_planner.h"
#include <array>
#include <filesystem>
#include <iomanip>
#include <numeric>

using namespace std;
using namespace baseline;
using namespace routing;
namespace fs=std::filesystem;
static const array<ForecastMethod,3> methods={ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork};
static const array<string,3> labels={"persistence","lr","nn"};
static void check(bool b,const string& message) {if(!b) throw runtime_error(message);}
static bool positive(double x) {return isfinite(x)&&x>0;}
static double tol(double x) {return 1e-10*max(1.0,abs(x));}
static bool equalCost(double a,double b) {return abs(a-b)<=tol(b);}
static int compareCost(double a,double b,double reference) {
    return abs(a-b)<=tol(reference)?0:a<b?-1:1;
}
static double regret(double cost,double optimal) {
    check(positive(optimal)&&positive(cost)&&cost>=optimal-tol(optimal),"invalid regret");
    return equalCost(cost,optimal)?0:cost-optimal;
}
static size_t band(double speed) {
    check(positive(speed),"invalid target speed");
    return speed<30?0:speed<50?1:2;
}
static const array<string,3> bands={"heavy","moderate","free"};
static bool measured(dp::ObservationStatus status,double speed) {
    return status==dp::ObservationStatus::Measured&&positive(speed);
}
static string pathText(const vector<string>& path) {
    string out;
    for(const auto& id:path) {if(!out.empty()) out+='-';out+=id;}
    return out;
}
static double reprice(const vector<string>& path,const TravelTimeGraph& graph) {
    check(path.size()>=2&&set<string>(path.begin(),path.end()).size()==path.size(),"invalid path");
    double cost=0;
    for(size_t i=1;i<path.size();++i) {
        auto leg=graph.findLeg(path[i-1],path[i]);
        check(leg&&positive(leg->minutes),"missing reference leg");
        cost+=leg->minutes;
    }
    check(positive(cost),"invalid reference cost");
    return cost;
}
static void enumerate(const ForecastSnapshot& f,const vector<DistanceRecord>& roads,
                      vector<string>& path,const string& target,double cost,vector<double>& result) {
    if(path.back()==target) {result.push_back(cost);return;}
    auto speed=f.find(path.back());
    if(!speed||!speed->available||!positive(speed->speedMph)) return;
    for(const auto& d:roads) {
        if(d.from!=path.back()||find(path.begin(),path.end(),d.to)!=path.end()) continue;
        path.push_back(d.to);
        enumerate(f,roads,path,target,cost+d.distanceM/(speed->speedMph*(1609.344/60.0)),result);
        path.pop_back();
    }
}
static void oracle(const ForecastSnapshot& f,const vector<DistanceRecord>& roads,
                   const RouteResult& best,const RouteResult& alt) {
    vector<string> path{best.path.front()};vector<double> costs;
    enumerate(f,roads,path,best.path.back(),0,costs);
    sort(costs.begin(),costs.end());
    check(!costs.empty()&&equalCost(best.etaMinutes,costs[0]),"oracle best");
    check(alt.reachable==(costs.size()>1),"oracle alternative availability");
    if(alt.reachable) check(alt.path!=best.path&&equalCost(alt.etaMinutes,costs[1]),"oracle alternative");
}
struct Decision {
    bool exact=false;
    double predicted=0,repriced=0,optimal=0,direct=0;
    bool altAvailable=false;
    double altPredicted=0,altReference=0;
    string chosen,alternative,reference;
};
static Decision score(const RouteResult& best,const RouteResult& alt,const RouteResult& ref,
                      const TravelTimeGraph& graph) {
    check(best.reachable&&ref.reachable&&best.path.front()==ref.path.front()&&best.path.back()==ref.path.back(),"route alignment");
    Decision d;
    d.exact=best.path==ref.path;d.predicted=best.etaMinutes;d.repriced=reprice(best.path,graph);
    d.optimal=ref.etaMinutes;d.direct=reprice({best.path.front(),best.path.back()},graph);
    d.chosen=pathText(best.path);d.reference=pathText(ref.path);
    d.altAvailable=alt.reachable;
    if(alt.reachable) {
        check(alt.path!=best.path&&alt.path.front()==best.path.front()&&alt.path.back()==best.path.back()&&
              alt.etaMinutes>=best.etaMinutes-tol(best.etaMinutes),"alternative contract");
        d.altPredicted=alt.etaMinutes;d.altReference=reprice(alt.path,graph);d.alternative=pathText(alt.path);
        (void)regret(d.altReference,d.optimal);
    }
    (void)regret(d.repriced,d.optimal);
    return d;
}
struct RouteStats {
    size_t n=0,exact=0,optimal=0,aboveSecond=0,improve=0,tie=0,worse=0,alts=0;
    double relative=0,altCost=0,altRegret=0;
    vector<double> regrets;
    ForecastAccumulator eta;
    set<string> referencePaths,chosenPaths;
    void add(const Decision& d) {
        double g=regret(d.repriced,d.optimal);
        ++n;exact+=d.exact;optimal+=(g==0);aboveSecond+=(g>1.0/60);
        regrets.push_back(g);relative+=100*g/d.optimal;
        int c=compareCost(d.repriced,d.direct,d.direct);
        improve+=(c<0);tie+=(c==0);worse+=(c>0);
        eta.add(d.predicted,d.repriced);
        if(d.altAvailable) {++alts;altCost+=d.altReference;altRegret+=regret(d.altReference,d.optimal);}
        referencePaths.insert(d.reference);chosenPaths.insert(d.chosen);
    }
};
static double div(double x,size_t n) {return n?x/n:dp::NAN_VALUE;}
static double median(const vector<double>& sorted) {
    if(sorted.empty()) return dp::NAN_VALUE;
    size_t i=sorted.size()/2;
    return sorted.size()%2?sorted[i]:(sorted[i-1]+sorted[i])/2;
}
static double p95(const vector<double>& sorted) {
    if(sorted.empty()) return dp::NAN_VALUE;
    return sorted[static_cast<size_t>(ceil(0.95*sorted.size()))-1];
}
static const string routeHeader="horizon,scope,group,model,n,exact,optimal,mean_regret_min,median_regret_min,rmse_regret_min,p95_regret_min,max_regret_min,mean_regret_sec,mean_relative_pct,regret_gt_1sec,eta_mae_min,eta_rmse_min,eta_bias_min,direct_improve,direct_tie,direct_worse,alt_available,alt_mean_ref_min,alt_mean_regret_min,reference_sequences,chosen_sequences";
static string statsRow(int h,const string& scope,const string& group,size_t m,const RouteStats& s) {
    auto sorted=s.regrets;sort(sorted.begin(),sorted.end());
    double sum=accumulate(sorted.begin(),sorted.end(),0.0),sq=inner_product(sorted.begin(),sorted.end(),sorted.begin(),0.0);
    auto e=s.eta.result();
    ostringstream o;o<<setprecision(17)<<h*5<<','<<scope<<','<<group<<','<<labels[m]<<','<<s.n<<','<<s.exact<<','<<s.optimal
       <<','<<div(sum,s.n)<<','<<median(sorted)<<','<<sqrt(div(sq,s.n))<<','<<p95(sorted)<<','<<(sorted.empty()?dp::NAN_VALUE:sorted.back())
       <<','<<60*div(sum,s.n)<<','<<div(s.relative,s.n)<<','<<s.aboveSecond<<','<<e.errors.mae<<','<<e.errors.rmse<<','<<e.bias
       <<','<<s.improve<<','<<s.tie<<','<<s.worse<<','<<s.alts<<','<<div(s.altCost,s.alts)<<','<<div(s.altRegret,s.alts)
       <<','<<s.referencePaths.size()<<','<<s.chosenPaths.size();
    check(s.n==s.regrets.size()&&s.n==s.improve+s.tie+s.worse&&s.exact<=s.optimal&&s.optimal<=s.n,"metric counts");
    return o.str();
}
struct PairStats {
    size_t win=0,tie=0,loss=0;double difference=0;
    void add(const Decision& a,const Decision& b) {
        check(equalCost(a.optimal,b.optimal),"paired reference");
        double x=regret(a.repriced,a.optimal),y=regret(b.repriced,b.optimal);
        int c=compareCost(x,y,a.optimal);
        win+=(c<0);tie+=(c==0);loss+=(c>0);difference+=x-y;
    }
};
struct Cohort {
    size_t candidates=0,input=0,target=0,model=0,retained=0;
    array<size_t,3> allAvailable{},eligibleAvailable{};
};
static bool allPositive(const ForecastSnapshot& f) {
    return f.sensors.size()==6&&all_of(f.sensors.begin(),f.sensors.end(),[](const SensorForecast& s){return s.available&&positive(s.speedMph);});
}
static ForecastSnapshot forecast(const WindowForecaster& model,const vector<HistoricalWindow>& windows,
                                size_t row,long long time,int h,ForecastMethod method) {
    ForecastSnapshot f;f.originRow=row;f.originTime=time;f.targetTime=time+h*300;f.horizonSteps=h;
    for(const auto& p:model.predictAll(windows,time,h,method)) {
        check(p.originTime==time&&p.targetTime==f.targetTime&&p.horizonSteps==h&&p.method==method,"prediction metadata");
        f.sensors.push_back({p.sensorId,p.available,p.speedMph,p.reason});
    }
    return f;
}
static ForecastSnapshot reference(const TrafficSeries& s,size_t row,int h) {
    ForecastSnapshot f;f.originRow=row;f.originTime=s.times[row];f.targetTime=s.times[row+h];f.horizonSteps=h;
    for(size_t i=0;i<6;++i) {
        double speed=s.speeds[i][row+h];bool ok=measured(s.status[i][row+h],speed);
        f.sensors.push_back({s.sensors[i],ok,speed,ok?"":"target not measured positive"});
    }
    return f;
}
static ofstream output(const fs::path& dir,const string& name,const string& header) {
    ofstream f(dir/name);if(!f) throw runtime_error("cannot write "+name);
    f<<setprecision(17)<<header<<'\n';return f;
}
static void unit() {
    check(measured(dp::ObservationStatus::Measured,20)&&!measured(dp::ObservationStatus::Imputed,20)&&
          !measured(dp::ObservationStatus::Measured,0)&&!measured(dp::ObservationStatus::Measured,dp::NAN_VALUE),"target eligibility");
    check(band(29.9)==0&&band(30)==1&&band(50)==2,"bands");
    check(regret(2,2)==0&&regret(3,2)==1&&regret(2+1e-12,2)==0,"regret");
    bool rejected=false;try{(void)regret(1,2);}catch(const runtime_error&){rejected=true;}check(rejected,"negative regret");
    check(median({1,2,3,4})==2.5&&p95({1,2,3,4})==4&&isnan(median({})),"quantiles");
    ForecastSnapshot actual,pred;
    const auto& ids=dp::SELECTED_SENSORS;
    for(size_t i=0;i<6;++i) {actual.sensors.push_back({ids[i],true,i==1?10.0:40.0,""});pred.sensors.push_back({ids[i],true,i==1?80.0:40.0,""});}
    vector<DistanceRecord> roads={{ids[0],ids[2],3000},{ids[0],ids[1],1000},{ids[1],ids[2],2000}};
    auto best=planRouteFromSnapshot(pred,roads,ids[0],ids[2]);
    auto alt=planAlternativeFromSnapshot(pred,roads,best);
    auto ref=planRouteFromSnapshot(actual,roads,ids[0],ids[2]);
    auto refAlt=planAlternativeFromSnapshot(actual,roads,ref);
    oracle(pred,roads,best,alt);oracle(actual,roads,ref,refAlt);
    auto d=score(best,alt,ref,buildTravelTimeGraph(roads,actual));
    check(!d.exact&&d.repriced>d.optimal&&equalCost(d.direct,d.optimal),"wrong under reference");
    RouteStats stats;stats.add(d);check(stats.n==1&&stats.optimal==0&&stats.worse==1&&stats.eta.result().bias<0,"stats");
    auto good=score(ref,refAlt,ref,buildTravelTimeGraph(roads,actual));
    PairStats paired;paired.add(good,d);paired.add(d,good);paired.add(good,good);
    check(paired.win==1&&paired.tie==1&&paired.loss==1&&abs(paired.difference)<1e-10,"paired");
    actual.sensors[1].speedMph=40;
    ref=planRouteFromSnapshot(actual,roads,ids[0],ids[2]);refAlt=planAlternativeFromSnapshot(actual,roads,ref);
    oracle(actual,roads,ref,refAlt);
    check(equalCost(ref.etaMinutes,refAlt.etaMinutes)&&ref.path!=refAlt.path,"equal cost distinct");
    auto tied=score(refAlt,ref,ref,buildTravelTimeGraph(roads,actual));
    check(!tied.exact&&regret(tied.repriced,tied.optimal)==0,"distinct cost-optimal route");
    // Repricing under different future measurements does not change the chosen path.
    const auto selectedPath=best.path;
    auto changed=score(best,alt,ref,buildTravelTimeGraph(roads,actual));
    check(best.path==selectedPath&&changed.chosen==pathText(selectedPath)&&
          changed.repriced<d.repriced,"future reference changes score only");
    actual.sensors[0].available=false;check(!allPositive(actual),"all-six availability");
    actual.sensors[0].available=true;actual.sensors[0].speedMph=-1;
    check(!allPositive(actual),"nonpositive forecast eligibility");
    actual.sensors[0].speedMph=dp::NAN_VALUE;check(!allPositive(actual),"nonfinite forecast eligibility");
    cout<<"ROUTING_COMPARE_UNIT eligibility=true regret=true ties=true paired=true quantiles=true oracle=true\n";
}
static void full(const fs::path& dir) {
    const auto series=loadTrafficSeries(BaselineConfig().dataPath);
    const SessionModels owner(series);const auto& model=owner.forecaster();
    const auto roads=loadSensorDistances("data/sensor_distances.csv");
    check(series.rows()==34272&&roads.size()==30&&model.prepared(),"full data required");
    const auto split=chronologicalBoundaries(series.rows(),.70,.15);check(split.validationEnd==29131,"split");
    fs::create_directories(dir);
    auto cohorts=output(dir,"cohort.csv","horizon,candidates,input_excluded,target_excluded,model_excluded,retained,p_all,lr_all,nn_all,p_eligible,lr_eligible,nn_eligible");
    auto scores=output(dir,"routing_metrics.csv",routeHeader);
    auto speeds=output(dir,"speed_metrics.csv","horizon,group,model,n,mae_mph,rmse_mph,bias_mph,band_agreement");
    auto pairs=output(dir,"paired.csv","horizon,first,second,n,win,tie,loss,mean_first_minus_second_min");
    auto decisions=output(dir,"decisions.csv","horizon,origin_row,target_row,origin,target,from,to,source_band,model,chosen,reference,alternative,predicted_eta_min,repriced_min,optimal_min,direct_min,regret_min,alt_predicted_min,alt_reference_min");
    auto examples=output(dir,"examples.csv","horizon,origin_row,from,to,model,chosen,reference,repriced_min,optimal_min,regret_min");
    size_t totalDecisions=0,totalOracle=0;
    for(int h:{3,6}) {
        Cohort counts;
        array<set<size_t>,6> eligible;
        for(size_t s=0;s<6;++s) {
            auto parts=partitionSamples(series,s,{6,h});
            for(const auto& p:parts.test) eligible[s].insert(p.originRow);
        }
        array<RouteStats,3> pooled;
        array<array<RouteStats,3>,30> endpoints;
        array<array<RouteStats,3>,3> conditions;
        array<array<ForecastAccumulator,3>,7> speedScores;
        array<array<size_t,3>,7> bandCorrect{};
        array<PairStats,3> paired;
        const array<pair<size_t,size_t>,3> comparisons={{{0,1},{0,2},{1,2}}};
        bool differenceExample=false;size_t firstRetained=0,lastRetained=0,lastScored=0;
        // Identify last complete case for the oracle in an independent eligibility pass.
        size_t lastCandidate=series.rows()-1-static_cast<size_t>(h);
        for(size_t row=split.validationEnd-1;row<=lastCandidate;++row) {
            bool all=true;for(const auto& set:eligible) all=all&&set.count(row);
            if(all) lastRetained=row;
        }
        for(size_t row=split.validationEnd-1;row<=lastCandidate;++row) {
            ++counts.candidates;
            vector<HistoricalWindow> windows;bool inputOk=true;
            for(size_t s=0;s<6;++s) {
                HistoricalWindow w;w.sensorId=series.sensors[s];
                Vector x;bool ok=extractWindow(series,s,row,6,x).empty();
                inputOk=inputOk&&ok;
                if(ok) for(size_t k=row-5;k<=row;++k) w.observations.push_back({series.times[k],series.speeds[s][k]});
                windows.push_back(move(w));
            }
            array<ForecastSnapshot,3> predicted;array<bool,3> available{};
            for(size_t m=0;m<3;++m) {
                predicted[m]=forecast(model,windows,row,series.times[row],h,methods[m]);
                available[m]=allPositive(predicted[m]);counts.allAvailable[m]+=available[m];
            }
            // Reference data is read only AFTER the forecasts have been generated.
            auto actual=reference(series,row,h);
            bool targetOk=allPositive(actual),shared=true;
            for(const auto& set:eligible) shared=shared&&set.count(row);
            check(shared==(inputOk&&targetOk),"shared partition eligibility mismatch");
            if(!inputOk) {++counts.input;continue;}
            if(!targetOk) {++counts.target;continue;}
            for(size_t m=0;m<3;++m) counts.eligibleAvailable[m]+=available[m];
            if(!all_of(available.begin(),available.end(),[](bool v){return v;})) {++counts.model;continue;}
            ++counts.retained;if(counts.retained==1) firstRetained=row;lastScored=row;
            const bool checkOracle=row==firstRetained||row==lastRetained||row%997==0;
            auto refGraph=buildTravelTimeGraph(roads,actual);
            for(size_t s=0;s<6;++s) for(size_t m=0;m<3;++m) {
                auto a=actual.sensors[s].speedMph,p=predicted[m].sensors[s].speedMph;
                check(predicted[m].sensors[s].sensorId==series.sensors[s],"sensor order");
                for(size_t group:{s,size_t(6)}) {speedScores[group][m].add(p,a);bandCorrect[group][m]+=(band(p)==band(a));}
            }
            size_t endpoint=0;
            for(size_t i=0;i<6;++i) for(size_t j=0;j<6;++j) if(i!=j) {
                const auto& from=series.sensors[i];const auto& to=series.sensors[j];
                const auto ref=planRouteFromSnapshot(actual,roads,from,to);
                if(checkOracle) {oracle(actual,roads,ref,planAlternativeFromSnapshot(actual,roads,ref));++totalOracle;}
                array<Decision,3> ds;
                const size_t condition=band(actual.sensors[i].speedMph);
                for(size_t m=0;m<3;++m) {
                    auto best=planRouteFromSnapshot(predicted[m],roads,from,to);
                    auto alt=planAlternativeFromSnapshot(predicted[m],roads,best);
                    if(checkOracle) {oracle(predicted[m],roads,best,alt);++totalOracle;}
                    auto d=score(best,alt,ref,refGraph);ds[m]=d;
                    pooled[m].add(d);endpoints[endpoint][m].add(d);conditions[condition][m].add(d);++totalDecisions;
                    decisions<<h*5<<','<<row<<','<<row+h<<','<<dp::formatTimestamp(actual.originTime)<<','<<dp::formatTimestamp(actual.targetTime)
                        <<','<<from<<','<<to<<','<<bands[condition]<<','<<labels[m]<<','<<d.chosen<<','<<d.reference<<','<<d.alternative
                        <<','<<d.predicted<<','<<d.repriced<<','<<d.optimal<<','<<d.direct<<','<<regret(d.repriced,d.optimal)<<','
                        <<(d.altAvailable?d.altPredicted:dp::NAN_VALUE)<<','<<(d.altAvailable?d.altReference:dp::NAN_VALUE)<<'\n';
                }
                for(size_t k=0;k<3;++k) paired[k].add(ds[comparisons[k].first],ds[comparisons[k].second]);
                const bool firstExample=row==firstRetained&&((i==1&&(j==5||j==2))||(i==0&&j==3));
                const bool diff=!differenceExample&&compareCost(ds[1].repriced,ds[2].repriced,ds[1].optimal)!=0;
                if(firstExample||diff) for(size_t m=0;m<3;++m) {
                    const auto& d=ds[m];
                    examples<<h*5<<','<<row<<','<<from<<','<<to<<','<<labels[m]<<','<<d.chosen<<','<<d.reference<<','<<d.repriced<<','<<d.optimal<<','<<regret(d.repriced,d.optimal)<<'\n';
                }
                if(diff) differenceExample=true;
                ++endpoint;
            }
            check(endpoint==30,"endpoint count");
        }
        check(counts.retained>0&&counts.candidates==counts.input+counts.target+counts.model+counts.retained,"cohort accounting");
        // The last complete-input measured-target origin is expected to be
        // forecastable by all models under this frozen experiment. If not,
        // explicitly oracle-check the actual last scored row.
        if(lastScored!=lastRetained&&lastScored%997!=0&&lastScored!=firstRetained) {
            vector<HistoricalWindow> windows;
            for(size_t s=0;s<6;++s) {
                HistoricalWindow w;w.sensorId=series.sensors[s];
                for(size_t k=lastScored-5;k<=lastScored;++k) w.observations.push_back({series.times[k],series.speeds[s][k]});
                windows.push_back(move(w));
            }
            array<ForecastSnapshot,4> snapshots;
            for(size_t m=0;m<3;++m) snapshots[m]=forecast(model,windows,lastScored,series.times[lastScored],h,methods[m]);
            snapshots[3]=reference(series,lastScored,h);
            for(const auto& f:snapshots) for(const auto& from:series.sensors) for(const auto& to:series.sensors) if(from!=to) {
                auto best=planRouteFromSnapshot(f,roads,from,to);
                oracle(f,roads,best,planAlternativeFromSnapshot(f,roads,best));++totalOracle;
            }
        }
        ostringstream c;c<<h*5<<','<<counts.candidates<<','<<counts.input<<','<<counts.target<<','<<counts.model<<','<<counts.retained;
        for(auto x:counts.allAvailable)c<<','<<x;
        for(auto x:counts.eligibleAvailable)c<<','<<x;
        cohorts<<c.str()<<'\n';cout<<"ROUTING_COHORT "<<c.str()<<'\n';
        for(size_t m=0;m<3;++m) {
            check(pooled[m].n==30*counts.retained,"route denominator");
            auto line=statsRow(h,"pooled","all",m,pooled[m]);scores<<line<<'\n';cout<<"ROUTING_METRICS "<<line<<'\n';
            size_t endpoint=0;
            for(size_t i=0;i<6;++i)for(size_t j=0;j<6;++j)if(i!=j) {
                check(endpoints[endpoint][m].n==counts.retained,"endpoint denominator");
                scores<<statsRow(h,"endpoint",series.sensors[i]+"-"+series.sensors[j],m,endpoints[endpoint++][m])<<'\n';
            }
            size_t sum=0;
            for(size_t b=0;b<3;++b) {sum+=conditions[b][m].n;auto line2=statsRow(h,"condition",bands[b],m,conditions[b][m]);scores<<line2<<'\n';cout<<"ROUTING_CONDITION "<<line2<<'\n';}
            check(sum==pooled[m].n,"condition denominator");
            for(size_t s=0;s<7;++s) {
                auto e=speedScores[s][m].result();check(e.errors.n==counts.retained*(s==6?6:1),"speed denominator");
                ostringstream out;out<<setprecision(17)<<h*5<<','<<(s==6?"all":series.sensors[s])<<','<<labels[m]<<','<<e.errors.n<<','<<e.errors.mae<<','<<e.errors.rmse<<','<<e.bias<<','<<bandCorrect[s][m];
                speeds<<out.str()<<'\n';if(s==6) cout<<"ROUTING_SPEED "<<out.str()<<'\n';
            }
        }
        for(size_t k=0;k<3;++k) {
            const auto& p=paired[k];size_t n=p.win+p.tie+p.loss;check(n==counts.retained*30,"paired denominator");
            ostringstream out;out<<setprecision(17)<<h*5<<','<<labels[comparisons[k].first]<<','<<labels[comparisons[k].second]<<','<<n<<','<<p.win<<','<<p.tie<<','<<p.loss<<','<<div(p.difference,n);
            pairs<<out.str()<<'\n';cout<<"ROUTING_PAIRED "<<out.str()<<'\n';
        }
    }
    for(auto* f:{&cohorts,&scores,&speeds,&pairs,&decisions,&examples}) {f->flush();check(bool(*f),"report write failure");}
    cout<<"ROUTING_COMPARE_COMPLETE decisions="<<totalDecisions<<" oracle_views="<<totalOracle<<" models_ready=true\n";
}
int main(int argc,char** argv) {
    try {
        if(argc==2&&string(argv[1])=="--unit") {unit();return 0;}
        if(argc==2&&string(argv[1])=="--full") {
            if(!fs::exists(BaselineConfig().dataPath)) {cout<<"Full data absent; no fixture fallback\n";return 77;}
            full("build/routing_comparison");return 0;
        }
        if(argc>2)throw invalid_argument("usage: routing_comparison [output_directory|--unit|--full]");
        full(argc==2?argv[1]:"build/routing_comparison");return 0;
    } catch(const exception& e) {cerr<<"ROUTING_COMPARE_FAILED "<<e.what()<<'\n';return 1;}
}
