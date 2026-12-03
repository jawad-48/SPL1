#include "../src/traffic_feed.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>

using namespace std;
using namespace baseline;

static size_t checks=0;
static void check(bool condition,const string& message) {
    if(!condition) throw runtime_error(message);
    ++checks;
}

static TrafficSeries fixture() {
    TrafficSeries a;
    a.sensors=dp::SELECTED_SENSORS;
    for(int r=0;r<14;++r) a.times.push_back(100000+r*300);
    a.speeds.resize(6);
    a.status.resize(6);
    for(size_t s=0;s<6;++s) for(int r=0;r<14;++r) {
        a.speeds[s].push_back(30.0+s+r);
        a.status[s].push_back(dp::ObservationStatus::Measured);
    }
    a.speeds[1][6]=dp::NAN_VALUE;
    a.status[1][6]=dp::ObservationStatus::Missing;
    a.status[2][3]=dp::ObservationStatus::Imputed;
    return a;
}

static void unitTests() {
    auto a=fixture();
    HistoricalFeed feed(a);
    check(feed.position()==0 && !feed.ended(),"initial cursor");
    check(feed.current()->row==0 && feed.current()->row==0 && feed.position()==0,"peek not delivery");
    for(size_t r=0;r<a.rows();++r) {
        auto frame=feed.next();
        check(frame && frame->row==r && frame->timestamp==100000+static_cast<long long>(r)*300 &&
              frame->events.size()==6,"sequential delivery");
        for(size_t s=0;s<6;++s) {
            auto e=frame->events[s];
            bool missing=s==1 && r==6;
            check(e.sensorId==a.sensors[s] && e.observation.timestamp==frame->timestamp &&
                  e.available==!missing && e.status==a.status[s][r] &&
                  (missing?isnan(e.observation.speedMph):e.observation.speedMph==30+s+r),"event values");
        }
    }
    check(feed.ended() && !feed.next() && !feed.current() && feed.position()==14,"end");
    feed.resetAt(100900);
    check(feed.position()==3 && feed.next()->events[2].status==dp::ObservationStatus::Imputed,"timestamp reset/provenance");
    feed.reset(13);
    check(feed.next()->row==13 && feed.ended(),"last row");
    try {feed.reset(14); throw logic_error("bad row accepted");} catch(const out_of_range&) {}
    try {feed.resetAt(100001); throw logic_error("bad time accepted");} catch(const out_of_range&) {}
    try {HistoricalFeed invalid(a,14); throw logic_error("bad start accepted");} catch(const out_of_range&) {}
    check(feed.ended(),"failed reset unchanged");
    auto malformed=a; malformed.times[2]++;
    try {HistoricalFeed invalid(malformed); throw logic_error("bad grid accepted");} catch(const invalid_argument&) {}
    malformed=a; malformed.status[0][0]=dp::ObservationStatus::Missing;
    HistoricalFeed bad(malformed);
    try {bad.next(); throw logic_error("bad status accepted");} catch(const runtime_error&) {}
    check(bad.position()==0,"malformed frame not consumed");
    SimulationClock clock(1000);
    check(clock.intervalMs()==1000 && clock.elapsed(999)==0 && clock.elapsed(1)==1,"clock boundary");
    check(clock.elapsed(2500)==2 && clock.elapsed(499)==0 && clock.elapsed(1)==1,"remainder/catchup");
    clock.elapsed(400);
    clock.pause();
    check(clock.paused() && clock.elapsed(10000)==0,"pause ignores time");
    clock.resume();
    check(!clock.paused() && clock.elapsed(600)==1,"resume preserves partial interval");
    clock.elapsed(800); clock.pause(); clock.reset();
    check(!clock.paused() && clock.elapsed(200)==0,"reset clock");
    SimulationClock fast(20);
    check(fast.elapsed(100)==5,"accelerated interval");
    SimulationClock extreme(numeric_limits<long long>::max());
    check(extreme.elapsed(numeric_limits<long long>::max()-1)==0 && extreme.elapsed(2)==1,"overflow safe");
    try {SimulationClock invalid(0); throw logic_error("zero interval");} catch(const invalid_argument&) {}
    try {clock.elapsed(-1); throw logic_error("negative elapsed");} catch(const invalid_argument&) {}
    TrafficSimulation simulation(a);
    WindowForecaster f;
    for(size_t r=0;r<14;++r) {
        auto step=simulation.step();
        check(step && step->frame.row==r && step->windows.size()==6,"simulation step");
        for(size_t s=0;s<6;++s) {
            const bool ready=r>=5 && (s!=1 || r<6 || r>=12);
            check((step->windows[s].state==WindowState::Ready)==ready,"warmup/missing recovery");
            for(int h:{3,6}) {
                auto preds=forecastStep(*step,f,h,ForecastMethod::Persistence);
                check(preds[s].available==ready && preds[s].targetTime==step->frame.timestamp+h*300 &&
                      (ready?preds[s].speedMph==30+s+r:!preds[s].reason.empty()),"persistence and explicit unavailable");
            }
        }
    }
    check(simulation.ended() && !simulation.step(),"simulation end");
    simulation.resetAt(a.times[7]);
    auto step=simulation.step();
    check(step->frame.row==7 && step->windows[0].count==1 &&
          step->windows[0].state==WindowState::WarmingUp,"reset clears previous history");
    try {simulation.reset(99); throw logic_error("bad simulation reset");} catch(const out_of_range&) {}
    check(simulation.step()->windows[0].count==2,"failed reset preserves history");
    simulation.reset(0);
    check(simulation.step()->windows[0].count==1,"manual step after reset");
    cout<<"FEED_UNIT_CHECKS="<<checks<<'\n';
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
    const ForecastMethod methods[]={ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork};
    size_t ready=0,unavailable=0,missing=0,recoveries=0,finalPredictions=0;
    size_t frames=0,events=0,measured=0,imputed=0,unknown=0;
    size_t counts[2][2]={};
    double maxDifference=0;
    vector<bool> interrupted(6,false);
    for(size_t row=0;row<series.rows();++row) {
        const auto t=series.times[row];
        auto step=simulation.step();
        check(step && step->frame.row==row && step->frame.timestamp==t &&
              simulation.position()==row+1 && step->frame.events.size()==6,"exact sequential frame");
        ++frames;
        if(row>0) check(t-series.times[row-1]==300,"five minute grid");
        for(size_t s=0;s<6;++s) {
            const auto& event=step->frame.events[s];
            const double v=series.speeds[s][row];
            const bool valid=isfinite(v) && v>0;
            check(event.sensorId==series.sensors[s] && event.observation.timestamp==t &&
                  event.available==valid && event.status==series.status[s][row] &&
                  (valid?event.observation.speedMph==v:isnan(event.observation.speedMph)),
                  "exact source event");
            ++events;
            if(!valid) {++missing; interrupted[s]=true;}
            if(event.status==dp::ObservationStatus::Measured) ++measured;
            if(event.status==dp::ObservationStatus::Imputed) ++imputed;
            if(event.status==dp::ObservationStatus::Unknown) ++unknown;
        }
        const auto& batch=step->windows;
        vector<vector<WindowForecast>> predictions;
        if(row>=23989) for(int h:{3,6}) for(auto method:methods)
            predictions.push_back(forecastStep(*step,f,h,method));
        for(size_t s=0;s<6;++s) {
            const auto direct=directWindow(series,s,row);
            const auto& r=batch[s];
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
    check(simulation.ended() && !simulation.step() && !simulation.step(),"end without wrap");
    check(frames==34272 && events==205632 && measured+imputed+unknown+missing==events &&
          imputed>0 && unknown==0,"all events and provenance");
    check(ready==193165 && unavailable==12467 && missing==11287 && recoveries==230,"Task 21 counts");
    check(finalPredictions==30,"Task 21 final predictions");
    check(counts[0][0]==28206 && counts[0][1]==27263 &&
          counts[1][0]==28098 && counts[1][1]==27137,"all held-out windows");
    check(finalPredictions>0,"actual final-origin predictions without target");
    for(size_t i=0;i<paths.size();++i) check(readFile(paths[i])==before[i],"checkpoint bytes unchanged");
    cout<<"FEED_EQUIVALENCE frames="<<frames<<" events="<<events<<" measured="<<measured<<" imputed="<<imputed<<" unknown="<<unknown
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
        cerr<<"FEED_TEST_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
