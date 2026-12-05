#include "../src/continuous_cli.h"
#include <filesystem>
#include <iomanip>
#include <iostream>

using namespace std;
using namespace baseline;
using namespace routing;

static size_t checks=0,frames=0,routeChecks=0,directChecks=0;
static void check(bool ok,const string& why) {
    if(!ok) throw runtime_error(why);
    ++checks;
}
static bool equal(double a,double b) {return a==b || (isnan(a)&&isnan(b));}
static bool close(double a,double b) {return abs(a-b)<=1e-10*max(1.0,abs(b));}
static const auto& ids=dp::SELECTED_SENSORS;
static CongestionLevel expectedLabel(const WindowForecast& f,const CongestionPolicy& c) {
    if(!f.available || !isfinite(f.speedMph) || f.speedMph<=0) return CongestionLevel::Unavailable;
    if(f.speedMph<c.moderateAtMph) return CongestionLevel::Heavy;
    if(f.speedMph<c.freeFlowAtMph) return CongestionLevel::Moderate;
    return CongestionLevel::FreeFlow;
}
static void routeInvariant(const RouteResult& r,const vector<LegCongestion>& labels,
                           const ApplicationSnapshot& a,const vector<DistanceRecord>& roads) {
    const auto& p=a.prediction;
    const auto& v=a.classified;
    check(r.originTime==p.originTime && r.targetTime==p.targetTime && r.horizonSteps==p.horizonSteps &&
          r.originRow==v.route.routingForecast.originRow,"route timestamp and provenance");
    if(!r.reachable) {
        check(r.path.empty() && r.legs.empty() && labels.empty() && isinf(r.etaMinutes),"unreachable contract");
        return;
    }
    check(!r.path.empty() && r.path.front()==v.route.from && r.path.back()==v.route.to &&
          r.legs.size()+1==r.path.size() && labels.size()==r.legs.size() &&
          set<string>(r.path.begin(),r.path.end()).size()==r.path.size(),"simple route endpoints");
    double sum=0;
    for(size_t i=0;i<r.legs.size();++i) {
        const auto& l=r.legs[i];
        const auto* upstream=v.route.routingForecast.find(l.from);
        auto d=find_if(roads.begin(),roads.end(),[&](const DistanceRecord& x){return x.from==l.from && x.to==l.to;});
        auto sensor=find(ids.begin(),ids.end(),l.from);
        check(sensor!=ids.end() && l.from==r.path[i] && l.to==r.path[i+1] &&
              upstream && upstream->available && upstream->speedMph==l.speedMph &&
              d!=roads.end() && d->distanceM==l.distanceM,"valid upstream leg");
        check(close(l.minutes,l.distanceM/(l.speedMph*26.8224)) && l.minutes>0 &&
              labels[i].leg.minutes==l.minutes && labels[i].level==v.traffic.sensors[sensor-ids.begin()].level,"leg cost and label");
        sum+=l.minutes;
    }
    check(isfinite(r.etaMinutes) && close(sum,r.etaMinutes),"ETA sums");
    ++routeChecks;
}
// Independent exhaustive simple paths for a six-vertex test graph.
static void costs(const ForecastSnapshot& f,const vector<DistanceRecord>& roads,
                  vector<string>& path,const string& end,double cost,vector<double>& out) {
    if(path.back()==end) {out.push_back(cost);return;}
    const auto* sensor=f.find(path.back());
    if(!sensor || !sensor->available) return;
    const string from=path.back();
    for(const auto& d:roads) if(d.from==from && find(path.begin(),path.end(),d.to)==path.end()) {
        path.push_back(d.to);
        costs(f,roads,path,end,cost+d.distanceM/(sensor->speedMph*26.8224),out);
        path.pop_back();
    }
}
static void invariant(const ApplicationSnapshot& a,const ApplicationConfig& c,
                      const vector<DistanceRecord>& roads,const WindowForecaster& f,size_t totalRows) {
    const auto& p=a.prediction;
    const auto& v=a.classified;
    check(p.source==c.source && p.method==c.method && p.horizonSteps==c.horizonSteps &&
          p.framesAccepted>0 && p.targetTime==p.originTime+p.horizonSteps*300 &&
          p.step.frame.timestamp==p.originTime,"frame metadata");
    check(p.predictions.size()==6 && p.step.windows.size()==6 && p.step.frame.events.size()==6 &&
          v.traffic.sensors.size()==6 && v.route.routingForecast.sensors.size()==6,"six sensors");
    const auto row=c.source==ObservationSource::Historical?optional<size_t>(p.step.frame.row):nullopt;
    check(v.route.historicalRow==row && v.traffic.historicalRow==row &&
          v.route.routingForecast.originRow==row.value_or(NO_HISTORICAL_ROW) &&
          a.historicalEnded==(row && *row+1==totalRows),"row provenance and termination");
    if(!row) check(p.step.frame.row+1==p.framesAccepted,"manual sequence");
    check(v.traffic.source==p.source && v.route.source==p.source &&
          v.traffic.method==p.method && v.route.method==p.method &&
          v.traffic.horizonSteps==p.horizonSteps && v.route.horizonSteps==p.horizonSteps &&
          v.traffic.originTime==p.originTime && v.route.originTime==p.originTime &&
          v.traffic.targetTime==p.targetTime && v.route.targetTime==p.targetTime &&
          v.traffic.framesAccepted==p.framesAccepted && v.route.framesAccepted==p.framesAccepted &&
          v.route.from==normalizeManualSensor(c.from) && v.route.to==normalizeManualSensor(c.to),"unified metadata");
    for(size_t i=0;i<6;++i) {
        const auto& e=p.step.frame.events[i];
        const auto& w=p.step.windows[i];
        const auto& q=p.predictions[i];
        const auto& l=v.traffic.sensors[i];
        const auto& r=v.route.routingForecast.sensors[i];
        check(e.sensorId==ids[i] && w.window.sensorId==ids[i] && q.sensorId==ids[i] &&
              l.forecast.sensorId==ids[i] && r.sensorId==ids[i],"canonical IDs");
        check(e.observation.timestamp==p.originTime && w.latestTimestamp==p.originTime &&
              q.originTime==p.originTime && q.targetTime==p.targetTime &&
              q.method==p.method && q.horizonSteps==p.horizonSteps,"sensor timestamps");
        if(!row) check(e.status==(e.available?dp::ObservationStatus::Unknown:dp::ObservationStatus::Missing),"manual provenance");
        check(e.available==(isfinite(e.observation.speedMph)&&e.observation.speedMph>0) &&
              w.count<=6 && (q.available?q.reason.empty():!q.reason.empty()),"availability");
        if(w.state==WindowState::Ready) {
            check(w.count==6 && w.window.observations.size()==6,"ready window size");
            for(size_t k=0;k<6;++k) check(w.window.observations[k].timestamp==p.originTime-static_cast<long long>(5-k)*300,"causal window");
            check(w.window.observations.back().speedMph==e.observation.speedMph,"latest speed");
            auto direct=f.predict(w.window,p.originTime,p.horizonSteps,p.method);
            check(direct.available==q.available && equal(direct.speedMph,q.speedMph) && direct.reason==q.reason,"direct inference");
            ++directChecks;
        } else check(w.window.observations.empty() && !q.available,"nonready unavailable");
        check(equal(l.forecast.speedMph,q.speedMph) && l.forecast.available==q.available &&
              l.forecast.reason==q.reason && l.forecast.targetTime==q.targetTime &&
              l.level==expectedLabel(q,c.congestion),"raw forecast and label");
        check(equal(r.speedMph,q.speedMph) && (!r.available || (q.available && isfinite(q.speedMph) &&
              q.speedMph>0 && q.speedMph>=c.routing.minSpeedMph)),"route restriction independent");
    }
    routeInvariant(v.route.best,v.bestLegs,a,roads);
    routeInvariant(v.route.alternative,v.alternativeLegs,a,roads);
    vector<double> oracle;
    vector<string> path{v.route.from};
    if(v.route.routingForecast.find(v.route.from)->available)
        costs(v.route.routingForecast,roads,path,v.route.to,0,oracle);
    sort(oracle.begin(),oracle.end());
    check(v.route.best.reachable==!oracle.empty(),"oracle reachability");
    if(!oracle.empty()) check(close(v.route.best.etaMinutes,oracle[0]),"oracle fastest");
    check(v.route.alternative.reachable==(oracle.size()>1),"oracle alternative availability");
    if(oracle.size()>1) check(v.route.alternative.path!=v.route.best.path &&
        close(v.route.alternative.etaMinutes,oracle[1]),"oracle distinct second cost");
    ++frames;
}
static void equivalent(const ApplicationSnapshot& a,const ApplicationSnapshot& b,bool sameSource=true) {
    const auto& x=a.prediction;const auto& y=b.prediction;
    check(x.originTime==y.originTime && x.targetTime==y.targetTime && x.method==y.method &&
          x.horizonSteps==y.horizonSteps && x.framesAccepted==y.framesAccepted,"equivalent timestamps");
    for(size_t s=0;s<6;++s) {
        const auto& p=x.predictions[s]; const auto& q=y.predictions[s];
        const auto& w=x.step.windows[s];const auto& z=y.step.windows[s];
        check(p.sensorId==q.sensorId && p.available==q.available && equal(p.speedMph,q.speedMph) &&
              p.reason==q.reason && w.state==z.state && w.count==z.count && w.reason==z.reason &&
              w.latestTimestamp==z.latestTimestamp && w.window.observations.size()==z.window.observations.size() &&
              equal(x.step.frame.events[s].observation.speedMph,y.step.frame.events[s].observation.speedMph) &&
              a.classified.traffic.sensors[s].level==b.classified.traffic.sensors[s].level,"equivalent observations and forecasts");
        for(size_t k=0;k<w.window.observations.size();++k)
            check(w.window.observations[k].timestamp==z.window.observations[k].timestamp &&
                  w.window.observations[k].speedMph==z.window.observations[k].speedMph,"equivalent window");
    }
    for(int i=0;i<2;++i) {
        const auto& r=i?a.classified.route.alternative:a.classified.route.best;
        const auto& t=i?b.classified.route.alternative:b.classified.route.best;
        check(r.path==t.path && r.reachable==t.reachable && r.etaMinutes==t.etaMinutes &&
              r.legs.size()==t.legs.size(),"equivalent routes");
        for(size_t k=0;k<r.legs.size();++k)
            check(r.legs[k].from==t.legs[k].from && r.legs[k].to==t.legs[k].to &&
                  r.legs[k].speedMph==t.legs[k].speedMph && r.legs[k].minutes==t.legs[k].minutes,"equivalent legs");
    }
    if(sameSource) {
        ostringstream aText,bText;
        renderApplicationSnapshot(a,aText);renderApplicationSnapshot(b,bText);
        check(aText.str()==bText.str(),"equivalent terminal presentation");
    }
}
static string readings(const TrafficSeries& s,size_t row) {
    ostringstream out;out<<setprecision(numeric_limits<double>::max_digits10);
    for(int i=5;i>=0;--i) {
        if(i!=5) out<<" ";
        out<<(i%2?ids[i]:"r"+to_string(i+1))<<"=";
        if(isfinite(s.speeds[i][row]) && s.speeds[i][row]>0) out<<s.speeds[i][row];else out<<"X";
    }
    return out.str();
}
static TrafficSeries fixture() {
    TrafficSeries s;s.sensors=ids;s.speeds.resize(6);s.status.resize(6);
    long long t=0;check(dp::parseTimestamp("2026-12-04 10:00:00",t),"time");
    for(int r=0;r<20;++r) {
        s.times.push_back(t+r*300);
        for(size_t i=0;i<6;++i) {
            bool missing=(r==8 && i==1)||(r==10 && (i==0 || i==5));
            double v=i==0?(r==5?40:r==6?80:r==7?nextafter(30.0,0.0):30):i==1?40:i==5?50:55;
            s.speeds[i].push_back(missing?dp::NAN_VALUE:v);
            s.status[i].push_back(missing?dp::ObservationStatus::Missing:dp::ObservationStatus::Measured);
        }
    }
    return s;
}
static void fixtureTests() {
    const auto s=fixture();const WindowForecaster f;
    const vector<DistanceRecord> roads={{ids[1],ids[5],3000},{ids[1],ids[0],1000},{ids[0],ids[5],2000}};
    ApplicationConfig c;c.intervalMs=100;
    ApplicationSession h(f,s,roads,c),batch(f,s,roads,c);
    auto m=c;m.source=ObservationSource::Manual;m.intervalMs.reset();
    ApplicationSession manual(f,s,roads,m);
    check(batch.advanceElapsed(60).empty(),"partial interval");
    batch.pause();check(batch.advanceElapsed(1000).empty(),"pause discards time");batch.resume();
    auto updates=batch.advanceElapsed(940);
    check(updates.size()==10,"batch interval remainder");
    for(size_t row=0;row<s.rows();++row) {
        auto a=h.advance();check(a.has_value(),"historical step");
        const auto t=dp::formatTimestamp(s.times[row]);
        if(row==6) {
            auto old=*manual.latest();
            const vector<pair<string,string>> bad={{dp::formatTimestamp(s.times[row-1]),readings(s,row)},
                {dp::formatTimestamp(s.times[row-2]),readings(s,row)},
                {dp::formatTimestamp(s.times[row+1]),readings(s,row)},
                {t,"R1=20 716328=30 R3=20 R4=30 R5=40 R6=50"},
                {t,"R7=20 R2=30 R3=20 R4=30 R5=40 R6=50"},{t,"R1=20"},
                {t,"R1=nan R2=30 R3=20 R4=30 R5=40 R6=50"},
                {t,"R1=-1 R2=30 R3=20 R4=30 R5=40 R6=50"}};
            for(const auto& b:bad) {
                auto r=manual.submitText(b.first,b.second);
                check(!r.accepted && !r.snapshot && !r.reason.empty() && manual.framesAccepted()==6,"reject atomically");
                equivalent(*manual.latest(),old);
            }
        }
        auto b=manual.submitText(t,readings(s,row));check(b.accepted && b.snapshot,"manual retry");
        invariant(*a,c,roads,f,s.rows());invariant(*b.snapshot,m,roads,f,s.rows());
        equivalent(*a,*b.snapshot,false);
        if(row<10) equivalent(*a,updates[row]);
        if(row==5) check(close(a->classified.route.best.etaMinutes,a->classified.route.alternative.etaMinutes),"equal cost alternatives");
        if(row==6) check(a->classified.route.best.path==vector<string>{ids[1],ids[0],ids[5]},"via");
        if(row==8) check(!a->classified.route.best.reachable,"source missing");
        if(row==14) check(a->classified.route.best.reachable && !a->prediction.predictions[0].available &&
                         !a->prediction.predictions[5].available,"source recovery before independent destination recovery");
    }
    check(!h.advance() && h.advanceElapsed(999).empty(),"end stable");
    auto last=*manual.latest();h.reset();check(!h.latest() && h.framesAccepted()==0,"reset end");
    equivalent(*manual.latest(),last);
    check(h.advance()->prediction.originTime==s.times.front(),"restart");
    h.reset();check(!h.latest(),"reset warmup");
    auto invalid=c;invalid.from="R7";
    try {manual.configure(invalid);throw logic_error("bad config accepted");}catch(const invalid_argument&){}
    equivalent(*manual.latest(),last);
    // Same raw forecasts under two different label policies.
    auto custom=m;custom.congestion={10,20};
    ApplicationSession p(f,s,roads,custom);
    auto same=m;same.to=same.from;
    ApplicationSession z(f,s,roads,same);
    auto floor=m;floor.routing.minSpeedMph=45;
    ApplicationSession blocked(f,s,roads,floor);
    auto sparse=m;sparse.to="R3";
    ApplicationSession unreachable(f,s,roads,sparse);
    manual.reset();
    for(size_t row=0;row<6;++row) {
        auto t=dp::formatTimestamp(s.times[row]),line=readings(s,row);
        auto a=manual.submitText(t,line),b=p.submitText(t,line),q=z.submitText(t,line),
             d=blocked.submitText(t,line),e=unreachable.submitText(t,line);
        check(a.accepted&&b.accepted&&q.accepted&&d.accepted&&e.accepted,"policy sessions");
        invariant(*b.snapshot,custom,roads,f,s.rows());invariant(*q.snapshot,same,roads,f,s.rows());
        invariant(*d.snapshot,floor,roads,f,s.rows());invariant(*e.snapshot,sparse,roads,f,s.rows());
        if(row==5) {
            check(a.snapshot->classified.route.best.path==b.snapshot->classified.route.best.path &&
                  a.snapshot->classified.route.best.etaMinutes==b.snapshot->classified.route.best.etaMinutes &&
                  a.snapshot->prediction.predictions[1].speedMph==b.snapshot->prediction.predictions[1].speedMph &&
                  b.snapshot->classified.traffic.sensors[1].level==CongestionLevel::FreeFlow,"label policy cannot change route");
            check(q.snapshot->classified.route.best.reachable && q.snapshot->classified.route.best.etaMinutes==0,"same endpoint");
            check(!d.snapshot->classified.route.best.reachable &&
                  d.snapshot->classified.traffic.sensors[1].level==CongestionLevel::Moderate,"floor independent");
            check(!e.snapshot->classified.route.best.reachable,"sparse unreachable");
        }
    }
    cout<<"INTEGRATION_FIXTURE frames="<<frames<<" assertions="<<checks<<" route_checks="<<routeChecks
        <<" direct_checks="<<directChecks<<" rejected=8"<<endl;
}
static void fullTests() {
    const auto s=loadTrafficSeries(BaselineConfig().dataPath);
    const auto roads=loadSensorDistances("data/sensor_distances.csv");
    check(s.rows()==34272 && s.sensors==ids && !s.status.empty() && roads.size()==30,"full data");
    const SessionModels models(s);const auto& f=models.forecaster();
    size_t combinations=0;
    // One shared owner, independent sessions, explicit reconfiguration across all combinations.
    ApplicationSession h(f,s,roads,{}),m(f,s,roads,{});
    for(auto method:{ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork})
        for(int horizon:{3,6}) {
            ApplicationConfig c;c.method=method;c.horizonSteps=horizon;
            c.from=horizon==3?"R2":"R3";c.to=horizon==3?"R6":"R3";
            c.startTime=s.times[34264];c.intervalMs=100;
            h.configure(c);auto mc=c;mc.source=ObservationSource::Manual;mc.startTime.reset();mc.intervalMs.reset();
            m.configure(mc);
            check(!h.latest() && !m.latest() && h.modelsReady() && m.modelsReady(),"reconfigured empty");
            auto batch=h.advanceElapsed(800);check(batch.size()==8,"final batch");
            for(size_t i=0;i<batch.size();++i) {
                size_t row=34264+i;
                auto b=m.submitText(dp::formatTimestamp(s.times[row]),readings(s,row));
                check(b.accepted && b.snapshot,"full manual equivalent");
                invariant(batch[i],c,roads,f,s.rows());invariant(*b.snapshot,mc,roads,f,s.rows());
                equivalent(batch[i],*b.snapshot,false);
            }
            check(h.state()==SessionState::Ended && !h.advance() && h.advanceElapsed(1000).empty() &&
                  h.latest()->prediction.targetTime>s.times.back(),"final forecast beyond data");
            auto old=*m.latest();h.reset();check(!h.latest(),"reset end");equivalent(*m.latest(),old);
            ++combinations;
        }
    // Train cutoff and future isolation: same immutable prepared model, altered future only.
    ApplicationConfig c;c.method=ForecastMethod::NeuralNetwork;c.startRow=23980;c.intervalMs=100;
    auto altered=s;
    for(size_t i=23990;i<altered.rows();++i) for(size_t k=0;k<6;++k) {
        altered.speeds[k][i]=10+k;altered.status[k][i]=dp::ObservationStatus::Measured;
    }
    h.configure(c);ApplicationSession other(f,altered,roads,c);
    auto first=h.advanceElapsed(1000);
    check(first.size()==10,"cutoff batch");
    size_t availableAtCutoff=0,readyBeforeCutoff=0;
    for(size_t i=0;i<first.size();++i) {
        auto b=other.advance();check(b.has_value(),"future changed replay");
        invariant(first[i],c,roads,f,s.rows());equivalent(first[i],*b);
        if(i<9) for(size_t k=0;k<6;++k) {
            check(!first[i].prediction.predictions[k].available,"before cutoff unavailable");
            if(first[i].prediction.step.windows[k].state==WindowState::Ready) ++readyBeforeCutoff;
        }
        else for(const auto& p:first[i].prediction.predictions) if(p.available) ++availableAtCutoff;
    }
    check(readyBeforeCutoff>0 && availableAtCutoff>0,"actual cutoff exercised");
    c.startRow=0;h.configure(c);
    auto start=h.advance();check(start && start->prediction.step.frame.row==0,"first dataset row");
    invariant(*start,c,roads,f,s.rows());
    h.reset();check(!h.latest() && h.modelsReady(),"reset warmup");
    cout<<"INTEGRATION_FULL configurations="<<combinations*2<<" frames="<<frames<<" assertions="<<checks
        <<" route_checks="<<routeChecks<<" direct_checks="<<directChecks
        <<" cutoff_available="<<availableAtCutoff<<" future_isolation=true"<<endl;
}
int main(int argc,char** argv) {
    try {
        if(argc==1) fixtureTests();
        else if(argc==2 && string(argv[1])=="--full") {
            if(!filesystem::exists(BaselineConfig().dataPath)) {cout<<"Full data absent; no fixture fallback\n";return 77;}
            fullTests();
        } else throw invalid_argument("unexpected arguments");
        return 0;
    }catch(const exception& e){cerr<<"INTEGRATION_FAILED "<<e.what()<<endl;return 1;}
}
