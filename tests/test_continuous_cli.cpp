#include "../src/continuous_cli.h"
#include "../src/routing_cli.h"
#include <filesystem>
#include <iomanip>
#include <iostream>

using namespace std;
using namespace baseline;
using namespace routing;

static size_t checks=0;
static void check(bool ok,const string& message) {
    if(!ok) throw runtime_error(message);
    ++checks;
}
static void contains(const string& text,const string& token) {
    check(text.find(token)!=string::npos,"missing output: "+token);
}
static size_t occurrences(const string& text,const string& token) {
    size_t n=0,pos=0;
    while((pos=text.find(token,pos))!=string::npos) {++n;pos+=token.size();}
    return n;
}
static vector<string> args(ObservationSource source,ForecastMethod method,int h) {
    return {"--mode",sourceName(source),"--model",methodName(method),
            "--horizon",to_string(h*5),"--from","r2","--to","773062"};
}
static string number(double v) {
    ostringstream s;s<<fixed<<setprecision(4)<<v;return s.str();
}
static string sensor(const string& id) {
    const auto& ids=dp::SELECTED_SENSORS;
    return "R"+to_string(find(ids.begin(),ids.end(),id)-ids.begin()+1)+" ("+id+")";
}
static vector<string> blocks(const string& text) {
    vector<string> out;
    size_t pos=text.find("FRAME ");
    while(pos!=string::npos) {
        auto next=text.find("FRAME ",pos+6);
        out.push_back(text.substr(pos,next==string::npos?string::npos:next-pos));
        pos=next;
    }
    return out;
}
static void verifyRouteText(const string& block,const string& name,const RouteResult& route,
                            const string& reason,const vector<LegCongestion>& labels) {
    string prefix="  "+name+": ";
    if(!route.reachable) {contains(block,prefix+"unavailable: "+reason);return;}
    string line=prefix;
    for(size_t i=0;i<route.path.size();++i) {
        if(i) line+=" -> ";
        line+=sensor(route.path[i]);
    }
    contains(block,line+" ETA="+number(route.etaMinutes)+" min\n");
    for(const auto& l:labels)
        contains(block,sensor(l.leg.from)+" -> "+sensor(l.leg.to)+" distance="+number(l.leg.distanceM)+
            " m speed="+number(l.leg.speedMph)+" mph time="+number(l.leg.minutes)+
            " min label="+congestionLabel(l.level));
}
static void verifyFrame(const string& block,const ApplicationSnapshot& a) {
    const auto& p=a.prediction;
    const auto& c=a.classified;
    contains(block,"FRAME "+to_string(p.framesAccepted)+" origin="+dp::formatTimestamp(p.originTime)+
        " target="+dp::formatTimestamp(p.targetTime)+" mode="+sourceName(p.source)+" model="+
        methodName(p.method)+" horizon="+to_string(p.horizonSteps*5)+" ended="+(a.historicalEnded?"true":"false"));
    const char* states[]={"empty","warming-up","ready","unavailable"};
    for(size_t i=0;i<6;++i) {
        const auto& f=p.predictions[i];
        const auto& e=p.step.frame.events[i];
        const auto& w=p.step.windows[i];
        const auto& label=c.traffic.sensors[i];
        string line="  "+sensor(f.sensorId)+" observed="+
            (e.available?number(e.observation.speedMph)+" mph":"missing")+
            " status="+static_cast<char>(e.status)+" window="+to_string(w.count)+"/6 "+
            states[static_cast<int>(w.state)]+" forecast=";
        if(f.available && isfinite(f.speedMph)&&f.speedMph>0) line+=number(f.speedMph)+" mph";
        else line+="unavailable: "+(f.reason.empty()?label.reason:f.reason);
        contains(block,line+" label="+congestionLabel(label.level)+"\n");
    }
    verifyRouteText(block,"best",c.route.best,c.route.reason,c.bestLegs);
    verifyRouteText(block,"alternative",c.route.alternative,c.route.alternativeReason,c.alternativeLegs);
}
static TrafficSeries fixture() {
    TrafficSeries s;
    s.sensors=dp::SELECTED_SENSORS;s.speeds.resize(6);s.status.resize(6);
    long long t=0;
    check(dp::parseTimestamp("2026-12-04 10:00:00",t),"fixture timestamp");
    for(size_t row=0;row<15;++row) {
        s.times.push_back(t+static_cast<long long>(row)*300);
        for(size_t i=0;i<6;++i) {
            bool missing=row==8 && (i==1 || i==3);
            double v=i==0?(row==6?80:20):i==1?40:55;
            s.speeds[i].push_back(missing?dp::NAN_VALUE:v);
            s.status[i].push_back(missing?dp::ObservationStatus::Missing:dp::ObservationStatus::Measured);
        }
    }
    return s;
}
static string manualInput(const TrafficSeries& s) {
    ostringstream out;
    for(size_t r=0;r<s.rows();++r) {
        const string time=dp::formatTimestamp(s.times[r]);
        if(r==9) out<<time<<"\nR1=bad\n";
        out<<time<<'\n';
        for(size_t i=0;i<6;++i) {
            if(i) out<<" ";
            out<<"R"<<i+1<<"=";
            if(isfinite(s.speeds[i][r])) out<<s.speeds[i][r];else out<<"X";
        }
        out<<'\n';
    }
    return out.str();
}
static void unitTests() {
    auto base=args(ObservationSource::Historical,ForecastMethod::Persistence,3);
    auto reject=[&](vector<string> a) {
        istringstream in;ostringstream out,err;
        check(runContinuousCli(a,in,out,err)==2,"invalid selection exit");
        contains(err.str(),"SELECTION_ERROR");
        check(out.str().empty(),"no setup before invalid selection");
    };
    reject({});
    auto bad=base;bad.pop_back();reject(bad);
    for(size_t i:{1u,3u,5u,7u,9u}) {bad=base;bad[i]="unknown";reject(bad);}
    for(const auto& extra:vector<vector<string>>{{"--frames","0"},{"--frames","-2"},{"--frames","1.5"},
        {"--frames","999999999999999999999"},{"--frames"},{"--noninteractive","--noninteractive"},
        {"--model","nn"},{"--row","0","--time","2026-12-04 10:00:00"},{"--interval-ms","0"},
        {"--free-flow-at","30"},{"--speed-floor","nan"},{"--unknown","1"},{"--help"}}) {
        bad=base;bad.insert(bad.end(),extra.begin(),extra.end());reject(bad);
    }
    bad=args(ObservationSource::Manual,ForecastMethod::Persistence,3);
    bad.insert(bad.end(),{"--row","0"});reject(bad);
    istringstream empty;ostringstream help,helpErr;
    check(runContinuousCli({"--help"},empty,help,helpErr)==0 && helpErr.str().empty(),"help");
    contains(help.str(),"step [N]");contains(help.str(),"--frames N");contains(help.str(),"not live traffic");
    ostringstream oldHelp,oldErr;
    check(runRoutingCli({"--help"},oldHelp,oldErr)==0,"legacy help");
    contains(oldHelp.str(),"--latest");contains(oldHelp.str(),"--auto-clock");
    const auto s=fixture();const auto& ids=s.sensors;
    const vector<DistanceRecord> roads={{ids[1],ids[5],3000},{ids[1],ids[0],1000},{ids[0],ids[5],2500}};
    const WindowForecaster f; // fixture-only persistence
    auto h=parseContinuousOptions(base);
    h.application.intervalMs=100;
    ApplicationSession app(f,s,roads,h.application);
    istringstream commands("step 2\npause\nstep 3\nelapsed 500\nresume\nelapsed 50\nelapsed 150\nstep 0\nstep bad\nstep 1 extra\nunknown\nreset\nstep 100\nstep\nquit\n");
    ostringstream out,err;
    check(runContinuousSession(app,h,commands,out,err)==0,"historical commands");
    check(blocks(out.str()).size()==19,"every due frame rendered, no pause consumption");
    contains(out.str(),"CLI_PAUSED no frames advanced");contains(out.str(),"CLI_RESUMED");
    contains(out.str(),"CLI_RESET frames=0 models_ready=false");contains(out.str(),"CLI_END historical dataset exhausted");
    contains(out.str(),"CLI_COMPLETE frames=19 session_frames=15 ended=true reason=quit");
    check(occurrences(err.str(),"COMMAND_ERROR")==4,"recoverable command errors");
    check(app.latest() && app.latest()->historicalEnded,"end snapshot retained");
    app.reset();
    h.frameLimit=6;h.noninteractive=true;
    istringstream none;ostringstream autoOut,autoErr;
    check(runContinuousSession(app,h,none,autoOut,autoErr)==0 && autoErr.str().empty(),"bounded automatic");
    auto b=blocks(autoOut.str());check(b.size()==6,"bounded frames");
    contains(b[0],"window=1/6 warming-up forecast=unavailable");
    contains(b[5],"window=6/6 ready forecast=40.0000 mph label=moderate");
    contains(b[5],"best: R2 (716331) -> R6 (773062) ETA=2.7962 min");
    contains(b[5],"alternative: R2 (716331) -> R1 (716328) -> R6 (773062)");
    contains(autoOut.str(),"CLI_COMPLETE frames=6 session_frames=6 ended=false reason=frame-limit");
    auto invalid=*app.latest();
    invalid.prediction.predictions[0].speedMph=numeric_limits<double>::infinity();
    invalid.classified.route.best.etaMinutes=numeric_limits<double>::infinity();
    ostringstream guarded;
    renderApplicationSnapshot(invalid,guarded);
    contains(guarded.str(),"forecast=unavailable: invalid forecast speed");
    contains(guarded.str(),"best: unavailable: invalid route ETA");
    check(guarded.str().find("inf mph")==string::npos && guarded.str().find("ETA=inf")==string::npos,"no invalid numeric output");
    auto m=parseContinuousOptions(args(ObservationSource::Manual,ForecastMethod::Persistence,3));
    m.noninteractive=true;app.configure(m.application);
    istringstream manual(manualInput(s));ostringstream mo,me;
    check(runContinuousSession(app,m,manual,mo,me)==0,"manual EOF");
    b=blocks(mo.str());check(b.size()==15,"manual accepted frames");
    contains(b[5],"best: R2 (716331) -> R6 (773062)");
    contains(b[6],"best: R2 (716331) -> R1 (716328) -> R6 (773062)");
    contains(b[6],"forecast=80.0000 mph label=free-flowing");
    contains(b[7],"best: R2 (716331) -> R6 (773062)");
    contains(b[8],"best: unavailable: source unavailable");
    check(b[8].find(" ETA=")==string::npos,"no stale ETA on unavailable frame");
    contains(b[8],"R4 (717446) observed=missing status=X window=0/6 unavailable");
    contains(b[14],"best: R2 (716331) -> R6 (773062)");
    contains(me.str(),"CLI_REJECT unchanged_frames=9");contains(mo.str(),"reason=eof");
    app.reset();
    const string one=manualInput(s).substr(0,manualInput(s).find(dp::formatTimestamp(s.times[1])));
    istringstream resets(one+"reset\n"+one+"quit\n");ostringstream ro,re;
    check(runContinuousSession(app,m,resets,ro,re)==0 && re.str().empty(),"manual reset quit");
    contains(ro.str(),"CLI_COMPLETE frames=2 session_frames=1 ended=false reason=quit");
    contains(ro.str(),"CLI_RESET frames=0 models_ready=false");
    check(occurrences(ro.str(),"FRAME 1 origin=")==2,"reset sequence");
    app.reset();istringstream incomplete("2026-12-04 10:00:00\n");ostringstream io,ie;
    check(runContinuousSession(app,m,incomplete,io,ie)==2 && !app.latest(),"incomplete frame");
    contains(ie.str(),"incomplete manual frame");
    istringstream broken;broken.setstate(ios::badbit);ostringstream bo,be;
    check(runContinuousSession(app,m,broken,bo,be)==1,"input stream failure");
    contains(be.str(),"input stream failed");
    ostringstream failedOutput,fe;failedOutput.setstate(ios::badbit);
    istringstream unused;
    check(runContinuousSession(app,m,unused,failedOutput,fe)==1,"output stream failure");
    contains(fe.str(),"output stream failed");
    cout<<"CONTINUOUS_CLI_UNIT_CHECKS="<<checks<<"\n";
}

static void fullTests() {
    const auto series=loadTrafficSeries(BaselineConfig().dataPath);
    const auto roads=loadSensorDistances("data/sensor_distances.csv");
    check(series.rows()==34272 && series.sensors==dp::SELECTED_SENSORS &&
          !series.status.empty() && roads.size()==30,"full data");
    const SessionModels models(series);
    const auto& f=models.forecaster();
    ifstream inputFile("tests/application_selection_input.txt");
    check(static_cast<bool>(inputFile),"manual demo file");
    string manualText((istreambuf_iterator<char>(inputFile)),istreambuf_iterator<char>());
    size_t combinations=0,frames=0,sensors=0,routeViews=0;
    for(int h:{3,6}) for(auto m:{ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork})
        for(auto source:{ObservationSource::Historical,ObservationSource::Manual}) {
            auto a=args(source,m,h);
            a.push_back("--noninteractive");
            if(source==ObservationSource::Historical)
                a.insert(a.end(),{"--row","34264","--interval-ms","100","--frames","8"});
            else a.insert(a.end(),{"--frames","15"});
            const auto options=parseContinuousOptions(a);
            ApplicationSession app(f,series,roads,options.application);
            ApplicationSession reference(f,series,roads,options.application);
            istringstream in(source==ObservationSource::Manual?manualText:"");
            ostringstream out,err;
            check(runContinuousSession(app,options,in,out,err)==0,"full CLI execution");
            const auto result=blocks(out.str());
            contains(out.str(),"SELECTED "+describeSelection(options.application));
            size_t n=0;
            if(source==ObservationSource::Historical) {
                while(auto p=reference.advance()) {
                    check(n<result.size(),"historical output count");
                    verifyFrame(result[n++],*p);
                }
                check(n==8 && app.state()==SessionState::Ended && err.str().empty(),"historical demo end");
                contains(out.str(),"CLI_COMPLETE frames=8 session_frames=8 ended=true reason=end-of-data");
            } else {
                istringstream refIn(manualText);
                string t,line;
                while(getline(refIn,t) && getline(refIn,line)) {
                    auto p=reference.submitText(t,line);
                    if(!p.accepted) continue;
                    check(n<result.size(),"manual output count");
                    verifyFrame(result[n++],*p.snapshot);
                }
                check(n==15,"manual demo count");
                contains(err.str(),"CLI_REJECT unchanged_frames=9");
                contains(out.str(),"CLI_COMPLETE frames=15 session_frames=15 ended=false reason=frame-limit");
            }
            check(n==result.size() && app.framesAccepted()==n && app.modelsReady(),"no skipped or extra output");
            frames+=n;sensors+=n*6;routeViews+=n*2;++combinations;
            cout<<"CLI_CONFIG mode="<<sourceName(source)<<" model="<<methodName(m)<<" horizon="<<h*5
                <<" frames="<<n<<" sensor_rows="<<n*6<<" route_views="<<n*2<<"\n";
        }
    check(combinations==12 && frames==138 && sensors==828 && routeViews==276,"full CLI totals");
    cout<<"CLI_EQUIVALENCE configurations="<<combinations<<" frames="<<frames
        <<" sensor_rows="<<sensors<<" route_views="<<routeViews<<"\n";
}
int main(int argc,char** argv) {
    try {
        if(argc==1) unitTests();
        else if(argc==2 && string(argv[1])=="--full") {
            if(!filesystem::exists(BaselineConfig().dataPath)) {
                cout<<"Full data absent; no fixture fallback\n";return 77;
            }
            fullTests();
        } else throw invalid_argument("unexpected argument");
        return 0;
    } catch(const exception& e) {cerr<<"CONTINUOUS_CLI_TEST_FAILED "<<e.what()<<'\n';return 1;}
}
