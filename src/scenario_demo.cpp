#include "continuous_cli.h"
#include <filesystem>
#include <iomanip>

using namespace std;
using namespace baseline;
using namespace routing;

static void require(bool ok,const string& message) {
    if(!ok) throw runtime_error(message);
}
static bool closeCost(double a,double b) {
    return isfinite(a)&&isfinite(b)&&abs(a-b)<=1e-10*max(1.0,abs(b));
}
static size_t indexOf(const string& id) {
    const auto& ids=dp::SELECTED_SENSORS;
    auto it=find(ids.begin(),ids.end(),id);
    require(it!=ids.end(),"unknown sensor");
    return static_cast<size_t>(it-ids.begin());
}
static string pathText(const RouteResult& route) {
    if(!route.reachable) return "unavailable";
    string out;
    for(const auto& id:route.path) {
        if(!out.empty()) out+="-";
        out+="R"+to_string(indexOf(id)+1);
    }
    return out;
}
static const char* readiness(WindowState s) {
    switch(s) {
        case WindowState::Empty: return "empty";
        case WindowState::WarmingUp: return "warming-up";
        case WindowState::Ready: return "ready";
        case WindowState::Unavailable: return "unavailable";
    }
    throw logic_error("unknown window state");
}
static string value(double x) {
    if(!isfinite(x)) return "NA";
    ostringstream out;
    out<<setprecision(numeric_limits<double>::max_digits10)<<x;
    return out.str();
}

// Independent test/report oracle. Never used to choose production routes.
static void enumerate(const ForecastSnapshot& f,const vector<DistanceRecord>& roads,
                      vector<string>& path,const string& target,double cost,vector<double>& results) {
    if(path.back()==target) {results.push_back(cost);return;}
    auto speed=f.find(path.back());
    if(!speed || !speed->available || !isfinite(speed->speedMph) || speed->speedMph<=0) return;
    for(const auto& edge:roads) {
        if(edge.from!=path.back() || find(path.begin(),path.end(),edge.to)!=path.end()) continue;
        const double minutes=edge.distanceM/(speed->speedMph*(1609.344/60.0));
        path.push_back(edge.to);
        enumerate(f,roads,path,target,cost+minutes,results);
        path.pop_back();
    }
}
static void verifyRoute(const RouteResult& route,const DynamicRouteSnapshot& view,
                        const vector<DistanceRecord>& roads) {
    if(!route.reachable) {require(route.path.empty()&&!isfinite(route.etaMinutes),"unavailable route");return;}
    require(!route.path.empty()&&route.path.front()==view.from&&route.path.back()==view.to&&
            route.legs.size()+1==route.path.size(),"route shape");
    set<string> unique(route.path.begin(),route.path.end());
    require(unique.size()==route.path.size(),"simple route");
    double cost=0;
    for(size_t i=0;i<route.legs.size();++i) {
        const auto& leg=route.legs[i];
        auto edge=find_if(roads.begin(),roads.end(),[&](const DistanceRecord& e){return e.from==leg.from&&e.to==leg.to;});
        auto speed=view.routingForecast.find(leg.from);
        require(leg.from==route.path[i]&&leg.to==route.path[i+1]&&edge!=roads.end()&&
                speed&&speed->available&&speed->speedMph>0&&leg.distanceM==edge->distanceM&&
                leg.speedMph==speed->speedMph,"leg metadata");
        const double expected=edge->distanceM/(speed->speedMph*(1609.344/60.0));
        require(expected>0&&closeCost(leg.minutes,expected),"leg cost");
        cost+=expected;
    }
    require(closeCost(route.etaMinutes,cost),"ETA sum");
}
static void verifyView(const DynamicRouteSnapshot& v,const vector<DistanceRecord>& roads) {
    vector<string> path{v.from};
    vector<double> costs;
    enumerate(v.routingForecast,roads,path,v.to,0,costs);
    sort(costs.begin(),costs.end());
    require(v.best.reachable==!costs.empty(),"oracle reachability");
    require(v.alternative.reachable==(costs.size()>1),"oracle alternative availability");
    if(!costs.empty()) require(closeCost(v.best.etaMinutes,costs[0]),"oracle fastest cost");
    if(costs.size()>1) require(v.best.path!=v.alternative.path&&
        closeCost(v.alternative.etaMinutes,costs[1]),"oracle alternate cost");
    verifyRoute(v.best,v,roads);verifyRoute(v.alternative,v,roads);
    auto direct=find_if(roads.begin(),roads.end(),[&](const DistanceRecord& e){return e.from==v.from&&e.to==v.to;});
    auto speed=v.routingForecast.find(v.from);
    const bool directAvailable=direct!=roads.end()&&speed&&speed->available;
    require(v.directEtaMinutes.has_value()==directAvailable,"direct availability");
    if(directAvailable) require(closeCost(*v.directEtaMinutes,direct->distanceM/(speed->speedMph*(1609.344/60.0))),"direct cost");
}

struct Point {
    double speed=0,eta=0;
    CongestionLevel level=CongestionLevel::Unavailable;
    string path;
    bool measured=false,available=false;
};
static Point point(const ApplicationSnapshot& a,size_t s) {
    const auto& p=a.prediction;
    const auto& r=a.classified.route.best;
    return {p.step.frame.events[s].observation.speedMph,r.etaMinutes,
        a.classified.traffic.sensors[s].level,pathText(r),
        p.step.frame.events[s].status==dp::ObservationStatus::Measured,
        p.predictions[s].available&&r.reachable};
}
static vector<string> speedCases(const Point& a,const Point& b,const Point& c) {
    vector<string> result;
    if(!a.measured||!b.measured||!c.measured||!a.available||!b.available||!c.available) return result;
    if(max({a.speed,b.speed,c.speed})-min({a.speed,b.speed,c.speed})<=2 &&
       a.path==b.path&&b.path==c.path&&a.level==b.level&&b.level==c.level&&
       abs(c.eta-a.eta)<=0.1*a.eta&&abs(b.eta-a.eta)<=0.1*a.eta) result.push_back("stable");
    if(a.speed-b.speed>=2&&b.speed-c.speed>=2&&a.speed-c.speed>=8&&c.eta>a.eta) result.push_back("developing");
    if(b.speed-c.speed>=10&&c.eta>b.eta) result.push_back("rapid");
    if(a.speed<50&&a.speed<b.speed&&b.speed<c.speed&&c.speed-a.speed>=8&&c.eta<a.eta) result.push_back("recovery");
    return result;
}
struct Range {size_t first,last;};
using Cases=map<string,Range>;
static const vector<string> names={"stable","developing","rapid","recovery","missing_recovery","waypoint_change",
    "same_path_eta","destination_missing","intermediate_missing","alternative_loss","boundary"};
static void remember(Cases& cases,const string& name,size_t first,size_t last) {
    cases.emplace(name,Range{first,last});
}
static Cases discover(ApplicationSession& app,size_t rows,size_t cutoff,size_t& scanned,ostream& out) {
    Cases cases;
    const auto source=indexOf(app.config().from),dest=indexOf(app.config().to);
    optional<ApplicationSnapshot> prev,older;
    optional<size_t> loss;
    while(auto current=app.advance()) {
        ++scanned;
        auto& a=*current;
        size_t row=a.prediction.step.frame.row;
        const auto& p=a.prediction;
        const auto& r=a.classified.route;
        if(row>=cutoff+2 && prev && older) {
            for(const auto& name:speedCases(point(*older,source),point(*prev,source),point(a,source)))
                remember(cases,name,row-2,row);
        }
        if(row>cutoff && prev) {
            const auto& before=prev->classified.route;
            if(before.best.reachable&&r.best.reachable) {
                if(before.best.path!=r.best.path) remember(cases,"waypoint_change",row-1,row);
                else if(abs(before.best.etaMinutes-r.best.etaMinutes)>0.01) remember(cases,"same_path_eta",row-1,row);
                if(before.alternative.reachable&&!r.alternative.reachable) remember(cases,"alternative_loss",row-1,row);
            }
            if(before.best.reachable&&!r.best.reachable&&prev->prediction.predictions[source].available&&
               p.step.frame.events[source].status==dp::ObservationStatus::Missing&&!loss&&!cases.count("missing_recovery")) loss=row;
            if(loss&&r.best.reachable&&p.predictions[source].available) {
                remember(cases,"missing_recovery",*loss-1,row);loss.reset();
            }
            if(r.best.reachable&&p.step.frame.events[dest].status==dp::ObservationStatus::Missing&&!p.predictions[dest].available)
                remember(cases,"destination_missing",row-1,row);
            if(before.best.reachable&&p.predictions[source].available)
                for(size_t i=1;i+1<before.best.path.size();++i)
                    if(!p.predictions[indexOf(before.best.path[i])].available)
                        remember(cases,"intermediate_missing",row-1,row);
        }
        older=move(prev);prev=move(current);
    }
    require(app.state()==SessionState::Ended && prev && prev->historicalEnded,"scan termination");
    remember(cases,"boundary",rows-2,rows-1);
    if(loss) out<<"SCENARIO_INCOMPLETE missing_recovery loss_row="<<*loss<<" from="<<app.config().from<<" to="<<app.config().to<<'\n';
    for(const auto& name:names) {
        auto it=cases.find(name);
        out<<(it==cases.end()?"SCENARIO_NOT_FOUND ":"SCENARIO_FOUND ")<<name<<" from="<<app.config().from<<" to="<<app.config().to;
        if(it!=cases.end()) out<<" first="<<it->second.first<<" last="<<it->second.last;
        out<<'\n';
    }
    return cases;
}

static void report(const string& name,const ApplicationSnapshot& a,const TrafficSeries& series,
                   const vector<DistanceRecord>& roads,const WindowForecaster& model,ostream& out) {
    const auto& p=a.prediction;
    const auto& v=a.classified.route;
    bool historical=p.source==ObservationSource::Historical;
    const size_t row=p.step.frame.row;
    require(p.targetTime==p.originTime+p.horizonSteps*300 && p.predictions.size()==6 &&
        p.step.frame.events.size()==6 && p.step.windows.size()==6,"forecast metadata");
    require(v.historicalRow==(historical?optional<size_t>(row):nullopt),"row provenance");
    verifyView(v,roads);
    out<<"SCENARIO_FRAME "<<name<<" source="<<(historical?"historical":"illustrative_manual")
        <<" model="<<methodName(p.method)<<" horizon="<<p.horizonSteps*5<<" frame="<<p.framesAccepted
        <<" row="<<(historical?to_string(row):"NA")<<" origin="<<quoted(dp::formatTimestamp(p.originTime))
        <<" target="<<quoted(dp::formatTimestamp(p.targetTime))<<" from="<<v.from<<" to="<<v.to
        <<" best="<<pathText(v.best)<<" eta="<<value(v.best.etaMinutes)
        <<" alternative="<<pathText(v.alternative)<<" alt_eta="<<value(v.alternative.etaMinutes)
        <<" direct_eta="<<(v.directEtaMinutes?value(*v.directEtaMinutes):"NA")
        <<" reason="<<quoted(v.reason)<<" alt_reason="<<quoted(v.alternativeReason)
        <<" ended="<<a.historicalEnded<<'\n';
    for(size_t s=0;s<6;++s) {
        const auto& e=p.step.frame.events[s];const auto& w=p.step.windows[s];const auto& f=p.predictions[s];
        require(e.sensorId==series.sensors[s]&&f.sensorId==e.sensorId&&e.observation.timestamp==p.originTime,"sensor metadata");
        auto priced=v.routingForecast.find(f.sensorId);
        const bool usable=f.available&&isfinite(f.speedMph)&&f.speedMph>0;
        require(priced&&priced->available==usable&&(!usable||priced->speedMph==f.speedMph),"raw forecast to graph pricing");
        const auto expectedLevel=!usable?CongestionLevel::Unavailable:f.speedMph<30?CongestionLevel::Heavy:
            f.speedMph<50?CongestionLevel::Moderate:CongestionLevel::FreeFlow;
        require(a.classified.traffic.sensors[s].level==expectedLevel,"independent congestion label");
        if(historical) {
            require(p.originTime==series.times[row]&&e.status==series.status[s][row]&&
                    (e.observation.speedMph==series.speeds[s][row]||
                    (isnan(e.observation.speedMph)&&isnan(series.speeds[s][row]))),"historical observation");
        } else require(e.status==(e.available?dp::ObservationStatus::Unknown:dp::ObservationStatus::Missing),"manual provenance");
        out<<"  SENSOR "<<e.sensorId<<" observed="<<value(e.observation.speedMph)<<" status="<<static_cast<char>(e.status)
            <<" window_count="<<w.count<<" state="<<readiness(w.state)<<" forecast="<<(f.available?value(f.speedMph):"NA")
            <<" label="<<congestionLabel(a.classified.traffic.sensors[s].level)<<" reason="<<quoted(f.reason)<<'\n';
        if(w.state==WindowState::Ready) {
            require(w.window.observations.size()==6,"ready window size");
            auto direct=model.predict(w.window,p.originTime,p.horizonSteps,p.method);
            require(direct.available==f.available&&(!f.available||direct.speedMph==f.speedMph),"direct inference");
            for(size_t k=0;k<6;++k) {
                const auto& obs=w.window.observations[k];
                require(obs.timestamp==p.originTime-static_cast<long long>(5-k)*300,"window chronology");
                char status='U';
                if(historical) {
                    require(obs.timestamp==series.times[row-5+k]&&obs.speedMph==series.speeds[s][row-5+k],"window historical values");
                    status=static_cast<char>(series.status[s][row-5+k]);
                }
                out<<"    WINDOW "<<e.sensorId<<" "<<quoted(dp::formatTimestamp(obs.timestamp))<<" mph="<<value(obs.speedMph)<<" status="<<status<<'\n';
            }
        }
    }
    for(const auto* route:{&v.best,&v.alternative})
        for(const auto& leg:route->legs)
            out<<"  LEG "<<(route==&v.best?"best":"alternative")<<" "<<leg.from<<" "<<leg.to
                <<" metres="<<value(leg.distanceM)<<" mph="<<value(leg.speedMph)<<" minutes="<<value(leg.minutes)<<'\n';
}

static void replay(const string& name,Range range,ApplicationConfig config,ApplicationSession& app,
                   const TrafficSeries& series,const vector<DistanceRecord>& roads,const WindowForecaster& model,
                   size_t& frames,ostream& out) {
    config.startRow=range.first-5;
    app.configure(config);
    require(!app.latest()&&app.framesAccepted()==0&&app.modelsReady(),"fresh replay");
    vector<Point> selected;
    vector<DynamicRouteSnapshot> selectedRoutes;
    while(auto a=app.advance()) {
        const size_t row=a->prediction.step.frame.row;
        if(row>=range.first) {
            report(name,*a,series,roads,model,out);++frames;
            selected.push_back(point(*a,indexOf(app.config().from)));
            selectedRoutes.push_back(a->classified.route);
        }
        if(row==range.last) break;
    }
    require(!selected.empty()&&selected.size()==range.last-range.first+1,"replay range");
    if(config.method==ForecastMethod::Persistence&&config.horizonSteps==3&&
       (name=="stable"||name=="developing"||name=="rapid"||name=="recovery")) {
        require(selected.size()==3,"three-point selection");
        auto found=speedCases(selected[0],selected[1],selected[2]);
        require(find(found.begin(),found.end(),name)!=found.end(),"replay criteria");
    }
    if(config.method==ForecastMethod::Persistence&&config.horizonSteps==3) {
        const auto& first=selectedRoutes.front();const auto& last=selectedRoutes.back();
        if(name=="waypoint_change") require(first.best.reachable&&last.best.reachable&&first.best.path!=last.best.path,"replay waypoint change");
        if(name=="same_path_eta") require(first.best.reachable&&last.best.reachable&&first.best.path==last.best.path&&abs(first.best.etaMinutes-last.best.etaMinutes)>0.01,"replay ETA change");
        if(name=="missing_recovery") require(first.best.reachable&&last.best.reachable&&selectedRoutes.size()>=8&&!selectedRoutes[1].best.reachable,"replay missing/recovery");
        if(name=="destination_missing") require(last.best.reachable&&!last.routingForecast.find(last.to)->available,"replay missing destination");
        if(name=="intermediate_missing") {
            bool missing=false;
            for(size_t i=1;i+1<first.best.path.size();++i)
                if(!last.routingForecast.find(first.best.path[i])->available) missing=true;
            require(missing,"replay missing intermediate");
        }
        if(name=="alternative_loss") require(first.alternative.reachable&&last.best.reachable&&!last.alternative.reachable,"replay alternative loss");
    }
    if(name=="boundary") require(app.state()==SessionState::Ended&&!app.advance()&&
        app.latest()->prediction.targetTime>series.times.back(),"boundary inference");
    app.reset();require(!app.latest()&&app.modelsReady(),"reset replay");
}

static string manualLine(size_t row) {
    const int source=row==6?45:row==7?35:row==8?25:55;
    return "R1="+to_string(row==8?80:20)+" R2="+(row==9?string("X"):to_string(source))+
        " R3=55 R4="+(row==9?string("X"):string("20"))+" R5=50 R6=30";
}
static void manual(ApplicationSession& app,const TrafficSeries& series,const vector<DistanceRecord>& roads,
                   const WindowForecaster& model,size_t& frames,ostream& out) {
    long long start=0;
    require(dp::parseTimestamp("2026-12-04 10:00:00",start),"manual time");
    for(size_t row=0;row<16;++row) {
        string time=dp::formatTimestamp(start+static_cast<long long>(row)*300);
        if(row==10) {
            const auto before=app.latest()->prediction.originTime;
            auto bad=app.submitText(time,"R1=bad");
            require(!bad.accepted&&!bad.snapshot&&app.framesAccepted()==10&&app.latest()->prediction.originTime==before,"retry atomicity");
            out<<"SCENARIO_REJECT model="<<methodName(app.config().method)<<" horizon="<<app.config().horizonSteps*5
               <<" unchanged_frames=10 reason="<<quoted(bad.reason)<<'\n';
        }
        auto update=app.submitText(time,manualLine(row));
        require(update.accepted&&update.snapshot,"manual accepted");
        const auto& a=*update.snapshot;
        if(row<5|| (row>=9&&row<15)) require(!a.classified.route.best.reachable,"manual unavailability");
        if(row==15) require(a.classified.route.best.reachable,"manual recovery");
        report("manual_sequence",a,series,roads,model,out);++frames;
    }
    app.reset();require(!app.latest()&&app.framesAccepted()==0&&app.modelsReady(),"manual reset");
    auto fresh=app.submitText(dp::formatTimestamp(start),manualLine(0));
    require(fresh.accepted&&fresh.snapshot&&fresh.snapshot->prediction.framesAccepted==1&&
            !fresh.snapshot->classified.route.best.reachable,"manual independent restart");
    report("manual_reset",*fresh.snapshot,series,roads,model,out);++frames;
    out<<"SCENARIO_MANUAL_COMPLETE model="<<methodName(app.config().method)<<" horizon="<<app.config().horizonSteps*5
       <<" frames=16 reset=true recovered=true\n";
    app.reset();
}
// Illustrative sensor outages only: no changes to topology or graph algorithm.
static void manualOutages(ApplicationSession& app,const TrafficSeries& series,
                          const vector<DistanceRecord>& roads,const WindowForecaster& model,
                          size_t& frames,ostream& out) {
    long long start=0;
    require(dp::parseTimestamp("2026-12-04 12:00:00",start),"outage time");
    const string normal="R1=80 R2=40 R3=55 R4=20 R5=50 R6=30";
    for(size_t row=0;row<14;++row) {
        string line=row==6?"R1=X R2=40 R3=55 R4=20 R5=50 R6=30":
                    row==7?"R1=X R2=40 R3=X R4=X R5=X R6=X":normal;
        auto update=app.submitText(dp::formatTimestamp(start+static_cast<long long>(row)*300),line);
        require(update.accepted&&update.snapshot,"outage frame accepted");
        const auto& a=*update.snapshot;
        const auto& v=a.classified.route;
        if(row==5) require(v.best.reachable&&pathText(v.best)=="R2-R1-R6"&&v.alternative.reachable,"initial via R1");
        if(row==6) require(v.best.reachable&&!v.routingForecast.find(series.sensors[0])->available&&
            find(v.best.path.begin(),v.best.path.end(),series.sensors[0])==v.best.path.end()&&v.alternative.reachable,
            "intermediate outage leaves source and alternatives");
        if(row==7) require(v.best.reachable&&pathText(v.best)=="R2-R6"&&!v.routingForecast.find(v.to)->available&&
            !v.alternative.reachable,"destination unavailable and alternative loss");
        if(row==13) require(v.best.reachable&&pathText(v.best)=="R2-R1-R6"&&v.alternative.reachable,"outage recovery");
        report("manual_outages",a,series,roads,model,out);++frames;
    }
    app.reset();require(!app.latest()&&app.modelsReady(),"outage reset");
    out<<"SCENARIO_OUTAGES_COMPLETE frames=14 intermediate_missing=true destination_missing=true alternative_loss=true recovered=true\n";
}
static void unit() {
    Point a{60,3,CongestionLevel::FreeFlow,"R2-R6",true,true},b=a,c=a;
    b.speed=59;c.speed=58;c.eta=3.3;
    auto r=speedCases(a,b,c);require(r==vector<string>{"stable"},"stable boundary");
    b.speed=55;c.speed=48;c.eta=4;
    require(speedCases(a,b,c)==vector<string>{"developing"},"developing");
    c.speed=40;require(speedCases(a,b,c)==vector<string>({"developing","rapid"}),"rapid");
    a.speed=30;b.speed=34;c.speed=40;a.eta=5;c.eta=4;
    require(speedCases(a,b,c)==vector<string>{"recovery"},"recovery");
    c.measured=false;require(speedCases(a,b,c).empty(),"measured only");
    Cases cases;remember(cases,"stable",8,10);remember(cases,"stable",10,12);
    require(cases.size()==1&&cases.at("stable").first==8&&!cases.count("missing"),"earliest/no match");
    cout<<"SCENARIO_UNIT selection=true earliest=true measured_only=true\n";
}
static void full(ostream& out) {
    const auto series=loadTrafficSeries(BaselineConfig().dataPath);
    const SessionModels owner(series);
    const auto& model=owner.forecaster();
    const auto roads=loadSensorDistances("data/sensor_distances.csv");
    require(series.rows()==34272&&roads.size()==30&&model.prepared(),"full resources");
    const vector<pair<string,string>> endpoints={{"R2","R6"},{"R2","R3"},{"R1","R4"}};
    const set<string> allModels={"stable","developing","rapid","recovery","waypoint_change","boundary"};
    size_t scanned=0,historyFrames=0,manualFrames=0,found=0,replays=0;
    ApplicationSession app(model,series,roads,{});
    for(size_t i=0;i<endpoints.size();++i) {
        ApplicationConfig c;c.from=endpoints[i].first;c.to=endpoints[i].second;
        app.configure(c);
        auto cases=discover(app,series.rows(),29130,scanned,out);
        found+=cases.size();
        for(const auto& item:cases) {
            const auto& name=item.first;const auto range=item.second;
            if(i>0&&name!="boundary"&&name!="destination_missing"&&name!=(cases.count("waypoint_change")?"waypoint_change":"stable")) continue;
            for(int horizon:{3,6}) for(auto method:{ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork}) {
                if((i>0||!allModels.count(name))&&(horizon!=3||method!=ForecastMethod::Persistence)) continue;
                c.horizonSteps=horizon;c.method=method;
                replay(name,range,c,app,series,roads,model,historyFrames,out);++replays;
            }
        }
    }
    for(int horizon:{3,6}) for(auto method:{ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork}) {
        ApplicationConfig c;c.source=ObservationSource::Manual;c.method=method;c.horizonSteps=horizon;
        app.configure(c);manual(app,series,roads,model,manualFrames,out);
    }
    ApplicationConfig outageConfig;outageConfig.source=ObservationSource::Manual;
    app.configure(outageConfig);manualOutages(app,series,roads,model,manualFrames,out);
    require(scanned==3*34272&&manualFrames==116&&historyFrames>0&&found>=3,"scenario totals");
    out<<"SCENARIO_COMPLETE scanned="<<scanned<<" found="<<found<<" replays="<<replays
       <<" historical_frames="<<historyFrames<<" manual_frames="<<manualFrames
       <<" oracle_views="<<historyFrames+manualFrames<<" models_ready=true\n";
}
int main(int argc,char** argv) {
    try {
        if(argc==2&&string(argv[1])=="--unit") {unit();return 0;}
        if(argc==2&&string(argv[1])=="--full") {
            if(!filesystem::exists(BaselineConfig().dataPath)) {cout<<"Full data absent; no fixture fallback\n";return 77;}
        } else if(argc!=1) throw invalid_argument("usage: scenario_demo [--unit|--full]");
        full(cout);
        return 0;
    } catch(const exception& e) {cerr<<"SCENARIO_FAILED "<<e.what()<<'\n';return 1;}
}
