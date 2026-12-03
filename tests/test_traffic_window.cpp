#include "../src/traffic_window.h"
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

static void unitTests() {
    TrafficWindow w;
    const auto& ids=dp::SELECTED_SENSORS;
    const long long t=100000;
    const auto& id=ids[0];
    check(w.get(id,t).state==WindowState::Empty,"initial empty");
    for(int i=0;i<5;++i) {
        auto in=w.insert(id,{t+i*300,30.0+i});
        auto r=w.get(id,t+i*300);
        check(in.accepted && in.usable && r.state==WindowState::WarmingUp &&
              r.count==static_cast<size_t>(i+1) && r.window.observations.empty(),"warmup");
    }
    for(int i=5;i<15;++i) {
        check(w.insert(id,{t+i*300,30.0+i}).usable,"valid insert");
        auto r=w.get(id,t+i*300);
        check(r.state==WindowState::Ready && r.count==6 && r.reason.empty(),"ready");
        for(int k=0;k<6;++k) {
            const auto& o=r.window.observations[k];
            check(o.timestamp==t+(i-5+k)*300 && o.speedMph==30+i-5+k,"eviction/order");
        }
        WindowForecaster f;
        for(int h:{3,6}) {
            auto p=f.predict(r.window,t+i*300,h,ForecastMethod::Persistence);
            check(p.available && p.speedMph==30+i && p.targetTime==t+(i+h)*300,"persistence integration");
        }
    }
    long long last=t+14*300;
    check(!w.insert(id,{last,99}).accepted,"duplicate rejection");
    check(!w.insert(id,{last-300,99}).accepted,"out of order rejection");
    check(!w.insert(id,{last,dp::NAN_VALUE}).accepted,"old missing does not corrupt");
    check(w.get(id,last).window.observations.back().speedMph==44,"rejected state unchanged");
    check(!w.insert("invalid",{last,40}).accepted && !w.reset("invalid"),"invalid sensor");
    check(w.get("invalid",last).state==WindowState::Unavailable,"invalid retrieval");
    check(!w.insert(id,{numeric_limits<long long>::max(),40}).accepted,"overflow range");
    check(!w.insert(id,{numeric_limits<long long>::min(),40}).accepted,"underflow range");
    check(w.get(id,last+300).state==WindowState::Unavailable &&
          w.get(id,last+300).window.observations.empty(),"stale");
    check(w.get(id,last-300).state==WindowState::Unavailable,"no future history");
    for(size_t s=1;s<ids.size();++s)
        for(int k=5;k>=0;--k) w.insert(ids[s],{last-k*300,50.0+s});
    auto all=w.getAll(last);
    check(all.size()==6,"batch count");
    for(size_t s=0;s<all.size();++s)
        check(all[s].state==WindowState::Ready && all[s].window.sensorId==ids[s],"synchronized order");
    long long next=last+601;
    auto gap=w.insert(id,{next,60});
    check(gap.accepted && gap.usable && !gap.reason.empty(),"gap accepted with restart");
    check(w.get(id,next).state==WindowState::Unavailable && w.get(id,next).count==1,"gap invalidates");
    for(int i=1;i<=5;++i) {
        w.insert(id,{next+i*300,60.0+i});
        check(w.get(id,next+i*300).state==(i==5?WindowState::Ready:WindowState::Unavailable),"gap recovery");
    }
    next+=5*300;
    for(double invalid:{dp::NAN_VALUE,numeric_limits<double>::infinity(),0.0,-1.0}) {
        next+=300;
        auto in=w.insert(id,{next,invalid});
        auto r=w.get(id,next);
        check(in.accepted && !in.usable && r.state==WindowState::Unavailable &&
              r.count==0 && r.latestTimestamp==next,"missing event consumed");
        check(!w.insert(id,{next,40}).accepted,"cannot replace missing timestamp");
        for(int i=1;i<=6;++i) {
            w.insert(id,{next+i*300,40.0+i});
            check(w.get(id,next+i*300).state==(i==6?WindowState::Ready:WindowState::Unavailable),"missing recovery");
        }
        next+=6*300;
    }
    all=w.getAll(next);
    check(all[0].state==WindowState::Ready && all[1].state==WindowState::Unavailable,"partial/stale batch");
    check(w.get(ids[1],last).state==WindowState::Ready,"independent state unchanged");
    check(w.reset(id) && w.get(id,next).state==WindowState::Empty &&
          w.get(ids[1],last).state==WindowState::Ready,"individual reset");
    w.resetAll();
    for(const auto& r:w.getAll(next))
        check(r.state==WindowState::Empty && !r.latestTimestamp && r.count==0,"complete reset");
    cout<<"ROLLING_UNIT_CHECKS="<<checks<<'\n';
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
    TrafficWindow w;
    const ForecastMethod methods[]={ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork};
    size_t ready=0,unavailable=0,missing=0,recoveries=0,finalPredictions=0;
    size_t counts[2][2]={};
    double maxDifference=0;
    vector<bool> interrupted(6,false);
    for(size_t row=0;row<series.rows();++row) {
        const auto t=series.times[row];
        for(size_t s=0;s<6;++s) {
            auto in=w.insert(series.sensors[s],{t,series.speeds[s][row]});
            check(in.accepted,"historical timestamp accepted");
            if(!in.usable) {++missing; interrupted[s]=true;}
        }
        const auto batch=w.getAll(t);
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
                for(auto method:methods) {
                    auto actual=f.predict(r.window,t,horizon,method);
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
    check(ready+unavailable==34272*6,"all sensor-origin pairs");
    check(counts[0][0]==28206 && counts[0][1]==27263 &&
          counts[1][0]==28098 && counts[1][1]==27137,"all held-out windows");
    check(finalPredictions>0,"actual final-origin predictions without target");
    for(size_t i=0;i<paths.size();++i) check(readFile(paths[i])==before[i],"checkpoint bytes unchanged");
    cout<<"ROLLING_EQUIVALENCE timestamps="<<series.rows()<<" sensor_origins="<<ready+unavailable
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
        cerr<<"ROLLING_TEST_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
