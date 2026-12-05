#include "continuous_cli.h"
#include <charconv>
#include <iomanip>

using namespace std;

namespace baseline {

static long long nonnegativeInteger(const string& text) {
    long long n=0;
    auto r=from_chars(text.data(),text.data()+text.size(),n);
    if(r.ec!=errc() || r.ptr!=text.data()+text.size() || n<0)
        throw invalid_argument("expected nonnegative integer: "+text);
    return n;
}

ContinuousCliOptions parseContinuousOptions(const vector<string>& args) {
    ContinuousCliOptions options;
    vector<string> selection;
    set<string> seen;
    for(size_t i=0;i<args.size();) {
        string key=args[i++];
        if(!seen.insert(key).second) throw invalid_argument("repeated option: "+key);
        if(key=="--noninteractive") {
            options.noninteractive=true;
            continue;
        }
        if(i==args.size() || args[i].rfind("--",0)==0)
            throw invalid_argument("missing value: "+key);
        string value=args[i++];
        if(key=="--frames") {
            auto n=nonnegativeInteger(value);
            if(n==0 || static_cast<unsigned long long>(n)>numeric_limits<size_t>::max())
                throw invalid_argument("frame limit must be a positive integer");
            options.frameLimit=static_cast<size_t>(n);
        } else {
            selection.push_back(key);
            selection.push_back(value);
        }
    }
    options.application=parseApplicationSelection(selection);
    return options;
}

static string sensorName(const string& id) {
    auto it=find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),id);
    if(it==dp::SELECTED_SENSORS.end()) return id;
    return "R"+to_string(it-dp::SELECTED_SENSORS.begin()+1)+" ("+id+")";
}
static const char* windowName(WindowState state) {
    switch(state) {
        case WindowState::Empty: return "empty";
        case WindowState::WarmingUp: return "warming-up";
        case WindowState::Ready: return "ready";
        case WindowState::Unavailable: return "unavailable";
    }
    return "unknown";
}
static bool usableSpeed(double speed) { return isfinite(speed) && speed>0; }

static void showRoute(ostream& out,const routing::RouteResult& route,
                      const string& reason,const vector<LegCongestion>& legs) {
    if(!route.reachable || !isfinite(route.etaMinutes) || route.etaMinutes<0) {
        out<<"unavailable: "<<(reason.empty()?"invalid route ETA":reason)<<'\n';
        return;
    }
    for(size_t i=0;i<route.path.size();++i) {
        if(i) out<<" -> ";
        out<<sensorName(route.path[i]);
    }
    out<<" ETA="<<route.etaMinutes<<" min\n";
    for(const auto& labeled:legs) {
        const auto& leg=labeled.leg;
        out<<"    "<<sensorName(leg.from)<<" -> "<<sensorName(leg.to);
        if(isfinite(leg.distanceM) && leg.distanceM>0 && usableSpeed(leg.speedMph) &&
           isfinite(leg.minutes) && leg.minutes>0)
            out<<" distance="<<leg.distanceM<<" m speed="<<leg.speedMph<<" mph time="<<leg.minutes<<" min";
        else out<<" invalid leg values";
        out<<" label="<<congestionLabel(labeled.level)<<'\n';
    }
}

void renderApplicationSnapshot(const ApplicationSnapshot& a,ostream& output) {
    // Local formatting: never change the caller's stream precision or flags.
    ostringstream out;
    out<<fixed<<setprecision(4)<<boolalpha;
    const auto& p=a.prediction;
    const auto& v=a.classified;
    out<<"FRAME "<<p.framesAccepted<<" origin="<<dp::formatTimestamp(p.originTime)
        <<" target="<<dp::formatTimestamp(p.targetTime)
        <<" mode="<<sourceName(p.source)<<" model="<<methodName(p.method)
        <<" horizon="<<p.horizonSteps*5<<" ended="<<a.historicalEnded<<'\n';
    for(size_t i=0;i<p.predictions.size();++i) {
        const auto& f=p.predictions[i];
        const auto& e=p.step.frame.events.at(i);
        const auto& w=p.step.windows.at(i);
        const auto& label=v.traffic.sensors.at(i);
        out<<"  "<<sensorName(f.sensorId)<<" observed=";
        if(e.available && usableSpeed(e.observation.speedMph)) out<<e.observation.speedMph<<" mph";
        else out<<"missing";
        out<<" status="<<static_cast<char>(e.status)
            <<" window="<<w.count<<"/6 "<<windowName(w.state)<<" forecast=";
        if(f.available && usableSpeed(f.speedMph)) out<<f.speedMph<<" mph";
        else out<<"unavailable: "<<(f.reason.empty()?
            (label.reason.empty()?"invalid forecast speed":label.reason):f.reason);
        out<<" label="<<congestionLabel(label.level)<<'\n';
    }
    out<<"  best: ";showRoute(out,v.route.best,v.route.reason,v.bestLegs);
    out<<"  alternative: ";showRoute(out,v.route.alternative,v.route.alternativeReason,v.alternativeLegs);
    for(const auto& sensor:v.route.best.unavailableSensors)
        out<<"  routing unavailable "<<sensorName(sensor.sensorId)<<": "<<sensor.reason<<'\n';
    output<<out.str();
}

void printContinuousHelp(ostream& out) {
    out<<"Usage: continuous_routing --mode historical|manual --model persistence|lr|nn\n"
        <<"       --horizon 15|30 --from SENSOR --to SENSOR [options]\n"
        <<"Sensors: R1-R6 or canonical IDs. Historical: --row N or --time \"YYYY-MM-DD HH:MM:SS\"\n"
        <<"  --interval-ms N (virtual interval, default 1000; start row default 0)\n"
        <<"Both modes: --moderate-at MPH --free-flow-at MPH --speed-floor MPH\n"
        <<"  Defaults: 30/50 mph thresholds, speed floor 0. --frames N limits total published frames.\n"
        <<"  --noninteractive suppresses prompts; historical runs automatically until limit/end.\n"
        <<"  Historical --frames also selects automatic playback.\n"
        <<"Historical commands: step [N], elapsed MS, pause, resume, reset, quit, help.\n"
        <<"Manual: enter timestamp then six sensor=speed entries (X for missing); reset/quit/help at timestamp prompt.\n"
        <<"Examples:\n"
        <<"  continuous_routing --mode historical --model nn --horizon 15 --from R2 --to R6 --row 34264 --frames 8\n"
        <<"  continuous_routing --mode manual --model lr --horizon 30 --from R2 --to R6\n"
        <<"Full data required. Historical replay and manual input are not live traffic.\n"
        <<"Exit codes: 0 normal completion, 1 setup/stream/internal error, 2 invalid options or incomplete frame.\n";
}

static void requireOutput(ostream& out) {
    if(!out) throw runtime_error("output stream failed");
}
static bool cleanRead(istream& in,string& line) {
    if(getline(in,line)) return true;
    if(in.bad() || !in.eof()) throw runtime_error("input stream failed");
    return false;
}

static void controls(ostream& out,ObservationSource source) {
    if(source==ObservationSource::Historical)
        out<<"Commands: step [N] | elapsed MS | pause | resume | reset | quit | help\n";
    else out<<"Enter timestamp YYYY-MM-DD HH:MM:SS, then R1=30 R2=40 R3=50 R4=X R5=60 R6=70.\n"
            <<"At timestamp prompt: reset | quit | help\n";
}

int runContinuousSession(ApplicationSession& app,const ContinuousCliOptions& options,
                         istream& in,ostream& out,ostream& err) {
    try {
        const auto requested=validateApplicationConfig(options.application);
        const auto config=app.config();
        if(requested.source!=config.source || requested.method!=config.method ||
           requested.horizonSteps!=config.horizonSteps || requested.from!=config.from ||
           requested.to!=config.to || requested.startRow!=config.startRow ||
           requested.startTime!=config.startTime || requested.intervalMs!=config.intervalMs ||
           requested.congestion.moderateAtMph!=config.congestion.moderateAtMph ||
           requested.congestion.freeFlowAtMph!=config.congestion.freeFlowAtMph ||
           requested.routing.minSpeedMph!=config.routing.minSpeedMph ||
           (options.frameLimit && *options.frameLimit==0) || app.framesAccepted()!=0 || app.latest()) {
            err<<"CLI_ERROR controller requires a fresh matching application configuration\n";
            return 2;
        }
        // No accepted frames does not imply an untouched clock: a caller may
        // have paused or supplied a partial interval. Start a fresh controller
        // with its configured reset state before accepting commands.
        app.reset();
        const bool historical=config.source==ObservationSource::Historical;
        const bool automatic=historical && (options.noninteractive || options.frameLimit.has_value());
        size_t published=0;
        bool paused=false;
        string stop;
        auto limitReached=[&](){return options.frameLimit && published>=*options.frameLimit;};
        auto publish=[&](const ApplicationSnapshot& snapshot) {
            renderApplicationSnapshot(snapshot,out);
            ++published;
            requireOutput(out);
        };
        auto step=[&](long long n) {
            for(long long i=0;i<n && !limitReached() && app.state()!=SessionState::Ended;++i) {
                auto updates=app.advanceElapsed(config.intervalMs.value_or(1000));
                for(const auto& snapshot:updates) publish(snapshot);
            }
        };
        out<<"SELECTED "<<describeSelection(config)<<" endpoints="<<sensorName(config.from)
            <<" -> "<<sensorName(config.to)<<'\n';
        out<<(historical?"Historical replay (5-minute observations, virtual playback, no sleep).":
             "Manual readings (user-supplied, not verified live traffic).")<<'\n';
        out<<"Labels are heuristic; ETA uses upstream sensor speeds and waypoint distances, not measured trip times.\n"
            <<"Observation status: M measured, I imputed, U unknown, X missing.\n";
        if(!options.noninteractive && !automatic) controls(out,config.source);
        requireOutput(out);
        while(!limitReached()) {
            if(automatic) {
                if(app.state()==SessionState::Ended) {stop="end-of-data";break;}
                step(1);
                continue;
            }
            if(!options.noninteractive) {
                out<<(historical?"command> ":"timestamp> ")<<flush;
                requireOutput(out);
            }
            string line;
            if(!cleanRead(in,line)) {stop="eof";break;}
            line=dp::trim(line);
            if(line=="quit") {stop="quit";break;}
            if(line=="help") {controls(out,config.source);requireOutput(out);continue;}
            if(line=="reset") {
                app.reset();paused=false;
                out<<"CLI_RESET frames=0 models_ready="<<(app.modelsReady()?"true":"false")<<'\n';
                requireOutput(out);continue;
            }
            if(historical) {
                if(line=="pause") {app.pause();paused=true;out<<"CLI_PAUSED\n";}
                else if(line=="resume") {app.resume();paused=false;out<<"CLI_RESUMED\n";}
                else {
                    istringstream cmd(line);
                    string action,value,extra;cmd>>action;
                    const bool hasValue=static_cast<bool>(cmd>>value);
                    if((action!="step" && action!="elapsed") || (cmd>>extra) ||
                       (action=="elapsed" && !hasValue)) {
                        err<<"COMMAND_ERROR expected step [N] or elapsed MS\n";requireOutput(err);continue;
                    }
                    long long n=1;
                    try {
                        if(hasValue) n=nonnegativeInteger(value);
                        if(action=="step" && n==0) throw invalid_argument("step count must be positive");
                    } catch(const invalid_argument& e) {err<<"COMMAND_ERROR "<<e.what()<<'\n';requireOutput(err);continue;}
                    if(paused) out<<"CLI_PAUSED no frames advanced\n";
                    else if(app.state()==SessionState::Ended) out<<"CLI_END historical dataset exhausted; reset or quit\n";
                    else {
                        if(action=="step") step(n);
                        else for(const auto& snapshot:app.advanceElapsed(n)) publish(snapshot);
                        if(app.state()==SessionState::Ended) out<<"CLI_END historical dataset exhausted; reset or quit\n";
                    }
                }
            } else {
                if(!options.noninteractive) {out<<"readings> "<<flush;requireOutput(out);}
                string readings;
                if(!cleanRead(in,readings)) {err<<"INPUT_ERROR incomplete manual frame; no frame accepted\n";return 2;}
                auto update=app.submitText(line,readings);
                if(!update.accepted)
                    err<<"CLI_REJECT unchanged_frames="<<app.framesAccepted()<<" reason="<<update.reason<<'\n';
                else publish(*update.snapshot);
            }
            requireOutput(out);
            if(!err) throw runtime_error("error stream failed");
        }
        if(stop.empty()) stop=app.state()==SessionState::Ended?"end-of-data":"frame-limit";
        out<<"CLI_COMPLETE frames="<<published<<" session_frames="<<app.framesAccepted()
            <<" ended="<<(app.state()==SessionState::Ended?"true":"false")<<" reason="<<stop<<'\n';
        requireOutput(out);
        return 0;
    } catch(const invalid_argument& e) {err<<"CLI_ERROR "<<e.what()<<'\n';return 2;}
      catch(const exception& e) {err<<"CLI_ERROR "<<e.what()<<'\n';return 1;}
}

int runContinuousCli(const vector<string>& args,istream& in,ostream& out,ostream& err) {
    ContinuousCliOptions options;
    try {
        if(args==vector<string>{"--help"} || args==vector<string>{"-h"}) {
            printContinuousHelp(out);requireOutput(out);return 0;
        }
        options=parseContinuousOptions(args);
    } catch(const invalid_argument& e) {err<<"SELECTION_ERROR "<<e.what()<<'\n';return 2;}
      catch(const exception& e) {err<<"CLI_ERROR "<<e.what()<<'\n';return 1;}
    try {
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        const SessionModels models(series);
        const auto roads=routing::loadSensorDistances("data/sensor_distances.csv");
        ApplicationSession app(models.forecaster(),series,roads,options.application);
        return runContinuousSession(app,options,in,out,err);
    } catch(const exception& e) {err<<"SETUP_ERROR "<<e.what()<<'\n';return 1;}
}

} // namespace baseline
