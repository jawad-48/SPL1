#include "application_session.h"
#include <iomanip>

using namespace std;
using namespace baseline;

static void showRoute(const routing::RouteResult& r,const string& reason,const vector<LegCongestion>& legs) {
    if(!r.reachable) {cout<<"unavailable: "<<reason<<'\n'; return;}
    for(const auto& id:r.path) cout<<id<<" ";
    cout<<"ETA="<<r.etaMinutes<<" min\n";
    for(const auto& leg:legs)
        cout<<"    "<<leg.leg.from<<" -> "<<leg.leg.to<<" "<<congestionLabel(leg.level)
            <<" ("<<leg.leg.minutes<<" min)\n";
}
static void display(const ApplicationSnapshot& a) {
    const auto& p=a.prediction;
    const auto& v=a.classified;
    cout<<"FRAME "<<p.framesAccepted<<" origin="<<dp::formatTimestamp(p.originTime)
        <<" target="<<dp::formatTimestamp(p.targetTime)
        <<" mode="<<sourceName(p.source)<<" model="<<methodName(p.method)
        <<" horizon="<<p.horizonSteps*5<<" ended="<<boolalpha<<a.historicalEnded<<'\n';
    for(size_t s=0;s<p.predictions.size();++s) {
        const auto& event=p.step.frame.events[s];
        const auto& f=p.predictions[s];
        cout<<"  "<<f.sensorId<<" observed=";
        if(event.available) cout<<event.observation.speedMph; else cout<<"missing";
        cout<<" status="<<static_cast<char>(event.status)<<" window="<<p.step.windows[s].count
            <<" forecast=";
        if(f.available) cout<<f.speedMph<<" mph"; else cout<<"unavailable: "<<f.reason;
        cout<<" label="<<congestionLabel(v.traffic.sensors[s].level)<<'\n';
    }
    cout<<"  best: "; showRoute(v.route.best,v.route.reason,v.bestLegs);
    cout<<"  alternative: "; showRoute(v.route.alternative,v.route.alternativeReason,v.alternativeLegs);
}
static void help() {
    cout<<"Usage: application_selection_demo --mode historical|manual --model persistence|lr|nn"
        <<" --horizon 15|30 --from SENSOR --to SENSOR\n"
        <<"Historical only: [--row N | --time \"YYYY-MM-DD HH:MM:SS\"] [--interval-ms N]\n"
        <<"Both: [--moderate-at MPH] [--free-flow-at MPH] [--speed-floor MPH]\n"
        <<"Historical starts at row 0 by default, 1000 ms virtual interval, up to 8 frames.\n"
        <<"Manual reads alternating timestamp and six sensor=speed entries (X for missing), up to 15 accepted frames or EOF.\n"
        <<"Defaults: thresholds 30/50 mph, speed floor 0. Full data required. Not a live traffic service.\n";
}
int main(int argc,char** argv) {
    vector<string> args(argv+1,argv+argc);
    if(args==vector<string>{"--help"} || args==vector<string>{"-h"}) {help();return 0;}
    ApplicationConfig config;
    try {config=parseApplicationSelection(args);}
    catch(const exception& e) {cerr<<"SELECTION_ERROR "<<e.what()<<'\n';return 2;}
    try {
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        const SessionModels models(series);
        const auto roads=routing::loadSensorDistances("data/sensor_distances.csv");
        ApplicationSession app(models.forecaster(),series,roads,config);
        cout<<fixed<<setprecision(4)<<"SELECTED "<<describeSelection(app.config())<<'\n';
        cout<<"Historical replay or user-supplied manual values; not live traffic. Labels are heuristic.\n";
        if(config.source==ObservationSource::Historical) {
            for(int i=0;i<8 && app.state()!=SessionState::Ended;++i)
                for(const auto& result:app.advanceElapsed(config.intervalMs.value_or(1000))) display(result);
        } else {
            string time,line;
            while(app.framesAccepted()<15 && getline(cin,time)) {
                if(!getline(cin,line)) {
                    cerr<<"SELECTION_ERROR incomplete manual frame; no frame accepted\n";return 2;
                }
                auto result=app.submitText(time,line);
                if(!result.accepted) {
                    cout<<"APPLICATION_REJECT unchanged_frames="<<app.framesAccepted()<<" reason="<<result.reason<<'\n';
                    continue;
                }
                display(*result.snapshot);
            }
            if(cin.bad()) throw runtime_error("manual input stream failed");
        }
        cout<<"APPLICATION_DEMO_COMPLETE "<<describeSelection(app.config())<<" frames="<<app.framesAccepted()
            <<" ended="<<boolalpha<<(app.state()==SessionState::Ended)<<'\n';
        app.reset();
        if(app.latest() || app.framesAccepted()!=0 || !app.modelsReady()) throw logic_error("reset invariant");
        cout<<"APPLICATION_RESET models_ready=true frames=0\n";
        return 0;
    } catch(const exception& e) {cerr<<"APPLICATION_ERROR "<<e.what()<<'\n';return 1;}
}
