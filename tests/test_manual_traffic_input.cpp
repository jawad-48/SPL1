#include "../src/manual_traffic_input.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>

using namespace std;
using namespace baseline;

static size_t checks=0;
static void check(bool condition,const string& message) {
    if(!condition) throw runtime_error(message);
    ++checks;
}

static vector<ManualReading> readings(int row) {
    vector<ManualReading> r;
    for(int s=0;s<6;++s) r.push_back({"R"+to_string(s+1),30.0+s+row});
    return r;
}

static void unitTests() {
    for(int s=0;s<6;++s) {
        check(normalizeManualSensor("r"+to_string(s+1))==dp::SELECTED_SENSORS[s],"label");
        check(normalizeManualSensor(dp::SELECTED_SENSORS[s])==dp::SELECTED_SENSORS[s],"canonical");
    }
    check(normalizeManualSensor("R7").empty() && normalizeManualSensor("R01").empty(),"unknown label");
    optional<double> speed;
    for(const string text:{"1"," .5 ","+40.25","1e2","3.E-1"})
        check(parseManualSpeed(text,speed) && speed && *speed>0,"valid decimal");
    for(const string text:{"X","x","missing"})
        check(parseManualSpeed(text,speed) && !speed,"explicit missing");
    for(const string text:{"","NaN","inf","-inf","0","-3","4mph","1e","1e999","1e-999","0x1p2","1.2.3","+"})
        check(!parseManualSpeed(text,speed),"reject invalid speed");
    ManualTrafficInput session;
    const string good="R6=35 R5=34 R4=33 R3=32 716331=31 r1=30";
    for(const string t:{"2026-02-29 10:00:00","2026-12-04 10:00:01","2026-12-04 10:01:00","2026-12-04 25:00:00","2026-12-04T10:00:00","0000-01-01 00:00:00"})
        check(!session.submitText(t,good).accepted,"invalid time");
    check(session.framesAccepted()==0 && !session.latestTimestamp(),"initial state");
    long long t;
    check(dp::parseTimestamp("2026-12-04 10:00:00",t),"valid time");
    for(const auto& r:session.windowsAt(t)) check(r.state==WindowState::Empty,"empty");
    auto result=session.submitText("2026-12-04 10:00:00",good);
    check(result.accepted && result.step->frame.events[0].sensorId==dp::SELECTED_SENSORS[0] &&
          result.step->frame.events[0].observation.speedMph==30 &&
          result.step->frame.events[0].status==dp::ObservationStatus::Unknown,"normalize and order");
    auto bad=readings(1); bad[5].sensor="716328";
    check(!session.submit(t+300,bad).accepted,"duplicate aliases");
    bad=readings(1); bad[5].sensor="unknown";
    check(!session.submit(t+300,bad).accepted,"unknown sensor");
    bad=readings(1); bad.pop_back();
    check(!session.submit(t+300,bad).accepted,"incomplete frame");
    for(double v:{dp::NAN_VALUE,numeric_limits<double>::infinity(),0.0,-1.0}) {
        bad=readings(1); bad[5].speedMph=v;
        check(!session.submit(t+300,bad).accepted,"invalid typed speed");
    }
    check(!session.submitText("2026-12-04 10:05:00","R1=31 R2=32 R3=33 R4=34 R5=35 R6=36mph").accepted,"malformed last token");
    check(!session.submit(t,readings(1)).accepted && !session.submit(t-300,readings(1)).accepted,"duplicate/out of order");
    check(!session.submit(t+600,readings(1)).accepted,"gap");
    check(session.framesAccepted()==1 && session.latestTimestamp()==t,"rejections atomic cursor");
    for(const auto& r:session.windowsAt(t)) check(r.count==1 && r.state==WindowState::WarmingUp,"rejections atomic history");
    WindowForecaster f;
    for(int row=1;row<14;++row) {
        auto frame=readings(row);
        if(row==6) frame[3].speedMph=nullopt;
        auto in=session.submit(t+row*300,frame);
        check(in.accepted && in.step->frame.row==static_cast<size_t>(row),"accepted sequential");
        if(row==6) check(!in.step->frame.events[3].available && in.step->frame.events[3].status==dp::ObservationStatus::Missing,"missing provenance");
        for(size_t s=0;s<6;++s) {
            bool ready=row>=5 && (s!=3 || row<6 || row>=12);
            const auto& w=in.step->windows[s];
            check((w.state==WindowState::Ready)==ready,"readiness/recovery");
            if(ready) check(w.count==6 && w.window.observations.front().speedMph==30+s+row-5 &&
                            w.window.observations.back().speedMph==30+s+row,"eviction");
        }
        for(int h:{3,6}) {
            const auto preds=forecastStep(*in.step,f,h,ForecastMethod::Persistence);
            for(size_t s=0;s<6;++s) {
                bool ready=row>=5 && (s!=3 || row<6 || row>=12);
                check(preds[s].available==ready && preds[s].targetTime==t+(row+h)*300 &&
                      (ready?preds[s].speedMph==30+s+row:!preds[s].reason.empty()),"persistence");
            }
            for(auto m:{ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork})
                for(const auto& p:forecastStep(*in.step,f,h,m)) check(!p.available,"unprepared no fallback");
        }
    }
    for(const auto& r:session.windowsAt(t+14*300)) check(r.state==WindowState::Unavailable,"stale");
    for(const auto& r:session.windowsAt(t+12*300)) check(r.state==WindowState::Unavailable,"future");
    session.reset();
    check(!session.latestTimestamp() && session.framesAccepted()==0,"reset");
    check(session.submit(t,readings(0)).step->windows[0].count==1,"restart warmup");
    cout<<"MANUAL_UNIT_CHECKS="<<checks<<'\n';
}

static string readFile(const string& path) {
    ifstream in(path,ios::binary);
    if(!in) throw runtime_error("cannot read "+path);
    return string(istreambuf_iterator<char>(in),istreambuf_iterator<char>());
}

// Independent direct history oracle. No target or future row is accessed.
static HistoricalWindow directWindow(const TrafficSeries& series,size_t s,size_t row) {
    HistoricalWindow result{series.sensors[s],{}};
    if(row<5) return result;
    for(size_t k=row-5;k<=row;++k) {
        double v=series.speeds[s][k];
        if(!isfinite(v)||v<=0 || series.times[k]!=series.times[row]-static_cast<long long>(row-k)*300) {
            result.observations.clear();
            return result;
        }
        result.observations.push_back({series.times[k],v});
    }
    return result;
}

static void fullTests() {
    const auto series=loadTrafficSeries(BaselineConfig().dataPath);
    check(series.rows()==34272 && series.sensors==dp::SELECTED_SENSORS && !series.status.empty(),"full data");
    vector<string> paths,before;
    for(int h:{3,6}) for(const auto& id:series.sensors) {
        paths.push_back("models/metr_la_v1/"+id+"_"+to_string(h*5)+".nn");
        before.push_back(readFile(paths.back()));
    }
    // Eligibility flags are used only by the evaluator, never by the manager or inference.
    vector<vector<vector<int>>> eligible(2,vector<vector<int>>(6,vector<int>(series.rows(),0)));
    for(size_t h=0;h<2;++h) for(size_t s=0;s<6;++s) {
        auto parts=partitionSamples(series,s,{6,h==0?3:6});
        for(const auto& sample:parts.validation) eligible[h][s][sample.originRow]=1;
        for(const auto& sample:parts.test) eligible[h][s][sample.originRow]=2;
    }
    WindowForecaster f; f.prepare(series);
    TrafficSimulation simulation(series);
    ManualTrafficInput manual;
    const ForecastMethod methods[]={ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork};
    size_t ready=0,unavailable=0,missing=0,recoveries=0,finalPredictions=0;
    size_t frames=0,events=0,measured=0,imputed=0,unknown=0;
    size_t counts[2][2]={};
    double maxDifference=0;
    vector<bool> interrupted(6,false);
    for(size_t row=0;row<series.rows();++row) {
        const auto t=series.times[row];
        auto historical=simulation.step();
        check(historical && historical->frame.row==row,"historical reference frame");
        // Round-trip each source double through the public text parser without losing precision.
        ostringstream line;
        line<<setprecision(numeric_limits<double>::max_digits10);
        for(size_t s=0;s<6;++s) {
            if(s) line<<' ';
            line<<series.sensors[s]<<'=';
            const double v=series.speeds[s][row];
            if(isfinite(v) && v>0) line<<v;
            else line<<"X";
        }
        auto input=manual.submitText(dp::formatTimestamp(t),line.str());
        check(input.accepted && input.step.has_value(),"manual accepted source frame");
        auto step=move(input.step);
        check(step && step->frame.row==row && step->frame.timestamp==t &&
              manual.framesAccepted()==row+1 && step->frame.events.size()==6,"exact sequential frame");
        ++frames;
        if(row>0) check(t-series.times[row-1]==300,"five minute grid");
        for(size_t s=0;s<6;++s) {
            const auto& event=step->frame.events[s];
            const double v=series.speeds[s][row];
            const bool valid=isfinite(v) && v>0;
            check(event.sensorId==series.sensors[s] && event.observation.timestamp==t &&
                  event.available==valid && event.status==(valid?dp::ObservationStatus::Unknown:dp::ObservationStatus::Missing) &&
                  (valid?event.observation.speedMph==v:isnan(event.observation.speedMph)),
                  "exact source event");
            ++events;
            if(!valid) {++missing; interrupted[s]=true;}
            if(series.status[s][row]==dp::ObservationStatus::Measured) ++measured;
            if(series.status[s][row]==dp::ObservationStatus::Imputed) ++imputed;
            if(event.status==dp::ObservationStatus::Unknown) ++unknown;
        }
        const auto& batch=step->windows;
        vector<vector<WindowForecast>> predictions;
        if(row>=23989) for(int h:{3,6}) for(auto method:methods)
            predictions.push_back(forecastStep(*step,f,h,method));
        for(size_t s=0;s<6;++s) {
            const auto direct=directWindow(series,s,row);
            const auto& r=batch[s];
            const auto& other=historical->windows[s];
            check(r.state==other.state && r.count==other.count && r.latestTimestamp==other.latestTimestamp,"manual/historical state equivalence");
            const bool expected=direct.observations.size()==6;
            check(r.window.sensorId==series.sensors[s] && r.latestTimestamp==t &&
                  (r.state==WindowState::Ready)==expected && r.count<=6,"historical readiness");
            if(expected) {
                ++ready;
                if(interrupted[s]) {++recoveries; interrupted[s]=false;}
                check(r.window.observations.size()==6,"ready size");
                for(size_t k=0;k<6;++k)
                    check(r.window.observations[k].timestamp==direct.observations[k].timestamp &&
                          r.window.observations[k].speedMph==direct.observations[k].speedMph,"exact direct history");
            } else {
                ++unavailable;
                check(r.window.observations.empty(),"no unusable history exposed");
            }
            for(size_t h=0;h<2;++h) {
                const int part=eligible[h][s][row], horizon=h==0?3:6;
                if(!part && !(row+1==series.rows() && expected)) continue;
                check(expected,"eligible window ready");
                for(size_t m=0;m<3;++m) {
                    auto method=methods[m];
                    auto actual=predictions[h*3+m][s];
                    auto ref=f.predict(direct,t,horizon,method);
                    check(actual.available && ref.available && actual.targetTime==t+horizon*300 &&
                          actual.targetTime==ref.targetTime && actual.sensorId==ref.sensorId,"forecast metadata");
                    double difference=abs(actual.speedMph-ref.speedMph);
                    maxDifference=max(maxDifference,difference);
                    check(difference==0,"rolling prediction differs");
                    if(row+1==series.rows()) ++finalPredictions;
                }
                if(part) ++counts[h][part-1];
            }
        }
    }
    check(simulation.ended() && !simulation.step() && manual.framesAccepted()==34272,"complete replay");
    check(frames==34272 && events==205632 && measured+imputed+missing==events &&
          imputed==2277 && measured==192068 && unknown==measured+imputed,"all events and provenance");
    check(ready==193165 && unavailable==12467 && missing==11287 && recoveries==230,"Task 21 counts");
    check(finalPredictions==30,"Task 21 final predictions");
    check(counts[0][0]==28206 && counts[0][1]==27263 &&
          counts[1][0]==28098 && counts[1][1]==27137,"all held-out windows");
    check(finalPredictions>0,"actual final-origin predictions without target");
    for(size_t i=0;i<paths.size();++i) check(readFile(paths[i])==before[i],"checkpoint bytes unchanged");
    cout<<"MANUAL_EQUIVALENCE frames="<<frames<<" events="<<events<<" source_measured="<<measured<<" source_imputed="<<imputed<<" manual_unknown="<<unknown
        <<" ready="<<ready<<" not_ready="<<unavailable<<" missing_events="<<missing
        <<" recoveries="<<recoveries<<" heldout_windows="<<counts[0][0]+counts[0][1]+counts[1][0]+counts[1][1]
        <<" predictions="<<(counts[0][0]+counts[0][1]+counts[1][0]+counts[1][1])*3
        <<" max_abs_difference="<<maxDifference<<" final_origin_predictions="<<finalPredictions
        <<" checkpoints_unchanged=12\n";
}

int main(int argc,char** argv) {
    try {
        if(argc==1) unitTests();
        else if(argc==2 && string(argv[1])=="--full") {
            if(!filesystem::exists(BaselineConfig().dataPath)) {
                cout<<"Full data absent; no fixture fallback\n";
                return 77;
            }
            fullTests();
        } else throw invalid_argument("unexpected argument");
        return 0;
    } catch(const exception& e) {
        cerr<<"MANUAL_TEST_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
