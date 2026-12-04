#include "../src/prediction_session.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>

using namespace std;
using namespace baseline;

static size_t checks=0;
static void check(bool condition,const string& message) {
    if(!condition) throw runtime_error(message);
    ++checks;
}

static TrafficSeries fixture() {
    TrafficSeries series;
    series.sensors=dp::SELECTED_SENSORS;
    series.speeds.resize(6);
    series.status.resize(6);
    long long first=0;
    check(dp::parseTimestamp("2026-12-04 10:00:00",first),"valid fixture start time");
    for(int r=0;r<14;++r) {
        series.times.push_back(first+r*300);
        for(int s=0;s<6;++s) {
            bool missing=s==3 && r==6;
            series.speeds[s].push_back(missing?dp::NAN_VALUE:30.0+s+r);
            series.status[s].push_back(missing?dp::ObservationStatus::Missing:dp::ObservationStatus::Measured);
        }
    }
    return series;
}

static string textFrame(const TrafficSeries& series,size_t row) {
    ostringstream line;
    line<<setprecision(numeric_limits<double>::max_digits10);
    for(size_t s=0;s<6;++s) {
        if(s) line<<' ';
        line<<series.sensors[s]<<'=';
        double v=series.speeds[s][row];
        if(isfinite(v) && v>0) line<<v;
        else line<<"X";
    }
    return line.str();
}

static void comparePredictions(const PredictionSnapshot& a,const PredictionSnapshot& b) {
    check(a.method==b.method && a.horizonSteps==b.horizonSteps &&
          a.originTime==b.originTime && a.targetTime==b.targetTime &&
          a.framesAccepted==b.framesAccepted && a.predictions.size()==6 &&
          b.predictions.size()==6,"snapshot metadata");
    for(size_t s=0;s<6;++s) {
        const auto& x=a.predictions[s];
        const auto& y=b.predictions[s];
        check(x.sensorId==y.sensorId && x.originTime==y.originTime &&
              x.targetTime==y.targetTime && x.method==y.method &&
              x.horizonSteps==y.horizonSteps && x.available==y.available &&
              x.reason==y.reason && (x.available?x.speedMph==y.speedMph:
              isnan(x.speedMph)&&isnan(y.speedMph)),"source-independent forecast");
    }
}

static void unitTests() {
    const auto series=fixture();
    WindowForecaster f;
    try {PredictionSession bad(f,{ForecastMethod::Persistence,2,1000}); throw logic_error("bad horizon");}
    catch(const invalid_argument&) {}
    try {PredictionSession bad(f,{static_cast<ForecastMethod>(99),3,1000}); throw logic_error("bad method");}
    catch(const invalid_argument&) {}
    try {PredictionSession bad(f,{ForecastMethod::Persistence,3,0}); throw logic_error("bad clock");}
    catch(const invalid_argument&) {}
    try {PredictionSession bad(f,{ForecastMethod::NeuralNetwork,3,1000}); throw logic_error("unprepared");}
    catch(const invalid_argument&) {}
    try {SessionModels bad(series); throw logic_error("fixture learned preparation");}
    catch(const invalid_argument&) {}
    for(int h:{3,6}) {
        SessionConfig config{ForecastMethod::Persistence,h,100};
        PredictionSession hist(f,config,series),manual(f,config);
        check(hist.state()==SessionState::Empty && manual.state()==SessionState::Empty &&
              !hist.latest() && !manual.modelsReady(),"empty");
        check(!hist.submitText("2026-12-04 10:00:00",textFrame(series,0)).accepted,"wrong source");
        try {manual.advance(); throw runtime_error("wrong source accepted");} catch(const logic_error&) {}
        for(size_t r=0;r<series.rows();++r) {
            auto a=hist.advance();
            auto b=manual.submitText(dp::formatTimestamp(series.times[r]),textFrame(series,r));
            check(a && b.accepted && b.snapshot && a->framesAccepted==r+1 &&
                  a->source==ObservationSource::Historical && b.snapshot->source==ObservationSource::Manual,"frame published");
            comparePredictions(*a,*b.snapshot);
            check(a->originTime==series.times[r] && a->targetTime==series.times[r]+h*300,"timestamps");
            if(r<5) check(hist.state()==SessionState::WarmingUp,"warmup");
            else if(r+1<series.rows()) check(hist.state()==SessionState::Active,"active");
            for(size_t s=0;s<6;++s) {
                bool ready=r>=5 && (s!=3 || r<6 || r>=12);
                check(a->predictions[s].available==ready,"readiness");
                if(ready) {
                    check(a->predictions[s].speedMph==30+s+r,"persistence");
                    check(a->step.windows[s].window.observations.front().speedMph==30+s+r-5,"eviction");
                }
            }
            auto rejected=manual.submitText(dp::formatTimestamp(series.times[r]),textFrame(series,r));
            check(!rejected.accepted && !rejected.snapshot && manual.framesAccepted()==r+1,"duplicate rejected");
            comparePredictions(*manual.latest(),*b.snapshot);
            if(r>0) {
                auto old=manual.submitText(dp::formatTimestamp(series.times[r-1]),textFrame(series,r-1));
                check(!old.accepted && !old.snapshot,"old frame rejected");
                comparePredictions(*manual.latest(),*b.snapshot);
            }
        }
        check(hist.state()==SessionState::Ended && !hist.advance() && hist.advanceElapsed(9999).empty(),"end");
        auto last=*hist.latest();
        try {hist.resetHistorical(99); throw logic_error("bad reset");} catch(const out_of_range&) {}
        comparePredictions(*hist.latest(),last);
        hist.resetHistoricalAt(series.times[2]);
        check(hist.state()==SessionState::Empty && hist.framesAccepted()==0 && !hist.latest(),"historical reset");
        check(hist.advanceElapsed(99).empty(),"clock remainder");
        auto first=hist.advanceElapsed(201);
        check(first.size()==3 && first[0].originTime==series.times[2] &&
              first[2].originTime==series.times[4] && hist.framesAccepted()==3,"every elapsed snapshot");
        hist.pause();
        check(hist.advanceElapsed(999).empty() && hist.framesAccepted()==3,"pause");
        hist.resume();
        check(hist.advanceElapsed(100).size()==1,"resume");
        manual.resetManual();
        check(manual.state()==SessionState::Empty && !manual.latest() && manual.framesAccepted()==0,"manual reset");
        for(size_t r=0;r<6;++r) {
            auto a=manual.submitText(dp::formatTimestamp(series.times[r]),"R1=X R2=X R3=X R4=X R5=X R6=X");
            check(a.accepted,"all missing accepted");
        }
        check(manual.state()==SessionState::Unavailable,"all unavailable state");
        auto prior=*manual.latest();
        auto invalid=manual.submitText(dp::formatTimestamp(series.times[6]),"R1=1 R2=2 R3=3 R4=4 R5=5 R6=bad");
        check(!invalid.accepted && manual.framesAccepted()==6,"malformed atomic");
        comparePredictions(*manual.latest(),prior);
    }
    cout<<"SESSION_UNIT_CHECKS="<<checks<<'\n';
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
    vector<vector<vector<int>>> eligible(2,vector<vector<int>>(6,vector<int>(series.rows(),0)));
    for(size_t h=0;h<2;++h) for(size_t s=0;s<6;++s) {
        auto parts=partitionSamples(series,s,{6,h==0?3:6});
        for(const auto& sample:parts.validation) eligible[h][s][sample.originRow]=1;
        for(const auto& sample:parts.test) eligible[h][s][sample.originRow]=2;
    }
    const SessionModels models(series);
    const auto& f=models.forecaster();
    check(f.prepared(),"prepared once");
    const ForecastMethod methods[]={ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork};
    vector<unique_ptr<PredictionSession>> historical,manual;
    for(int h:{3,6}) for(auto method:methods) {
        SessionConfig config{method,h,1000};
        historical.push_back(make_unique<PredictionSession>(f,config,series));
        manual.push_back(make_unique<PredictionSession>(f,config));
    }
    size_t ready=0,notReady=0,missing=0,recoveries=0,finalPredictions=0,frames=0,events=0;
    size_t measured=0,imputed=0,unknown=0,sourceComparisons=0;
    size_t counts[2][2]={};
    double maxDifference=0;
    vector<bool> interrupted(6,false);
    for(size_t row=0;row<series.rows();++row) {
        const auto t=series.times[row];
        const auto line=textFrame(series,row);
        vector<PredictionSnapshot> snapshots;
        for(size_t k=0;k<6;++k) {
            auto a=historical[k]->advance();
            auto b=manual[k]->submitText(dp::formatTimestamp(t),line);
            check(a && b.accepted && b.snapshot && a->framesAccepted==row+1 &&
                  a->originTime==t && a->targetTime==t+a->horizonSteps*300,"continuous publication");
            check(a->source==ObservationSource::Historical && b.snapshot->source==ObservationSource::Manual,"source");
            comparePredictions(*a,*b.snapshot);
            sourceComparisons+=6;
            for(size_t s=0;s<6;++s) {
                const auto& x=a->step.windows[s];
                const auto& y=b.snapshot->step.windows[s];
                check(x.state==y.state && x.count==y.count && x.latestTimestamp==y.latestTimestamp &&
                      x.window.sensorId==y.window.sensorId && x.window.observations.size()==y.window.observations.size(),"source window state");
                for(size_t i=0;i<x.window.observations.size();++i)
                    check(x.window.observations[i].timestamp==y.window.observations[i].timestamp &&
                          x.window.observations[i].speedMph==y.window.observations[i].speedMph,"source window values");
                const auto& e=b.snapshot->step.frame.events[s];
                check(e.sensorId==series.sensors[s] && e.observation.timestamp==t &&
                      e.available==a->step.frame.events[s].available &&
                      (e.available?e.status==dp::ObservationStatus::Unknown && e.observation.speedMph==series.speeds[s][row]:
                       e.status==dp::ObservationStatus::Missing && isnan(e.observation.speedMph)),"manual provenance");
            }
            snapshots.push_back(move(*a));
        }
        ++frames;
        for(size_t s=0;s<6;++s) {
            const auto& event=snapshots[0].step.frame.events[s];
            double v=series.speeds[s][row];
            bool valid=isfinite(v)&&v>0;
            check(event.sensorId==series.sensors[s] && event.observation.timestamp==t &&
                  event.status==series.status[s][row] && event.available==valid &&
                  (valid?event.observation.speedMph==v:isnan(event.observation.speedMph)),"historical event");
            ++events;
            if(event.status==dp::ObservationStatus::Measured) ++measured;
            if(event.status==dp::ObservationStatus::Imputed) ++imputed;
            if(event.status==dp::ObservationStatus::Unknown) ++unknown;
            if(!valid) {++missing; interrupted[s]=true;}
            const auto direct=directWindow(series,s,row);
            const bool expected=direct.observations.size()==6;
            const auto& w=snapshots[0].step.windows[s];
            check((w.state==WindowState::Ready)==expected && w.latestTimestamp==t,"direct readiness");
            if(expected) {
                ++ready;
                check(w.window.observations.size()==6,"direct window size");
                if(interrupted[s]) {++recoveries; interrupted[s]=false;}
                for(size_t i=0;i<6;++i)
                    check(w.window.observations[i].timestamp==direct.observations[i].timestamp &&
                          w.window.observations[i].speedMph==direct.observations[i].speedMph,"direct window");
            } else {++notReady; check(w.window.observations.empty(),"unavailable history");}
            for(size_t h=0;h<2;++h) {
                int part=eligible[h][s][row], horizon=h==0?3:6;
                for(size_t m=0;m<3;++m) {
                    const auto& p=snapshots[h*3+m].predictions[s];
                    auto ref=f.predict(direct,t,horizon,methods[m]);
                    check(p.available==ref.available && p.originTime==t && p.targetTime==t+horizon*300 &&
                          p.sensorId==series.sensors[s],"direct forecast metadata/cutoff");
                    if(p.available) check(p.speedMph==ref.speedMph,"direct prediction");
                    if(part || (row+1==series.rows() && expected)) {
                        check(p.available && ref.available,"eligible forecast");
                        maxDifference=max(maxDifference,abs(p.speedMph-ref.speedMph));
                        if(row+1==series.rows()) ++finalPredictions;
                    }
                }
                if(part) ++counts[h][part-1];
            }
        }
    }
    for(size_t k=0;k<6;++k) {
        check(historical[k]->state()==SessionState::Ended && !historical[k]->advance() &&
              historical[k]->framesAccepted()==34272 && manual[k]->framesAccepted()==34272,"complete sessions");
        // Both resets reuse the same immutable prepared model owner.
        historical[k]->resetHistorical(series.rows()-6);
        manual[k]->resetManual();
        for(size_t r=series.rows()-6;r<series.rows();++r) {
            auto a=historical[k]->advance();
            auto b=manual[k]->submitText(dp::formatTimestamp(series.times[r]),textFrame(series,r));
            check(a && b.accepted && b.snapshot,"reset replay");
            comparePredictions(*a,*b.snapshot);
        }
        check(historical[k]->modelsReady() && manual[k]->modelsReady() && f.prepared(),"models survive reset");
    }
    check(frames==34272 && events==205632 && measured==192068 && imputed==2277 && unknown==0,"all source events");
    check(ready==193165 && notReady==12467 && missing==11287 && recoveries==230,"readiness counts");
    check(counts[0][0]==28206 && counts[0][1]==27263 && counts[1][0]==28098 && counts[1][1]==27137,"heldout counts");
    check(finalPredictions==30 && maxDifference==0,"final/heldout equivalence");
    check(sourceComparisons==34272*36,"all configuration comparisons");
    for(size_t i=0;i<paths.size();++i) check(readFile(paths[i])==before[i],"checkpoint bytes unchanged");
    cout<<"SESSION_EQUIVALENCE frames="<<frames<<" events="<<events<<" ready="<<ready<<" not_ready="<<notReady
        <<" missing_events="<<missing<<" recoveries="<<recoveries<<" heldout_windows="<<counts[0][0]+counts[0][1]+counts[1][0]+counts[1][1]
        <<" predictions="<<(counts[0][0]+counts[0][1]+counts[1][0]+counts[1][1])*3
        <<" source_comparisons="<<sourceComparisons<<" max_abs_difference="<<maxDifference
        <<" final_origin_predictions="<<finalPredictions<<" checkpoints_unchanged=12\n";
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
        cerr<<"SESSION_TEST_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
