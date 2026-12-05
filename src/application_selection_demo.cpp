#include "continuous_cli.h"
#include <iomanip>

using namespace std;
using namespace baseline;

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
                for(const auto& result:app.advanceElapsed(config.intervalMs.value_or(1000))) renderApplicationSnapshot(result,cout);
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
                renderApplicationSnapshot(*result.snapshot,cout);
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
