#include "../src/window_forecaster.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace std;
using namespace baseline;

static void check(bool condition,const string& message) {
    if(!condition) throw runtime_error(message);
}

static HistoricalWindow example(const string& id,long long origin) {
    HistoricalWindow window{id,{}};
    for(int i=0;i<6;++i) window.observations.push_back({origin-(5-i)*300,30.0+i*2});
    return window;
}

// A full-shaped synthetic series is only for testing rejection, not training.
static TrafficSeries fullShape() {
    TrafficSeries s;
    s.sensors=dp::SELECTED_SENSORS;
    const long long start=dp::daysFromCivil(2012,3,1)*86400;
    for(size_t i=0;i<34272;++i) s.times.push_back(start+static_cast<long long>(i)*300);
    s.speeds.assign(6,vector<double>(34272,40.0));
    s.status.assign(6,vector<dp::ObservationStatus>(34272,dp::ObservationStatus::Measured));
    return s;
}

static void expectInvalidFullSeries(WindowForecaster& f,const TrafficSeries& s,const string& label) {
    try {
        f.prepare(s);
    } catch(const invalid_argument&) {
        return;
    } catch(const exception& e) {
        throw runtime_error(label+" reached model preparation instead of rejecting invalid dataset: "+e.what());
    }
    throw runtime_error(label+" accepted");
}

static void fullSeriesRejectionTests() {
    WindowForecaster f;
    auto s=fullShape();
    for(auto& t:s.times) t+=300;
    expectInvalidFullSeries(f,s,"shifted full timeline");
    s=fullShape(); ++s.times[100];
    expectInvalidFullSeries(f,s,"irregular full timeline");
    s=fullShape(); s.status[0][0]=dp::ObservationStatus::Unknown;
    expectInvalidFullSeries(f,s,"unknown full-data provenance");
    s=fullShape(); s.status[0][0]=dp::ObservationStatus::Missing;
    expectInvalidFullSeries(f,s,"inconsistent full-data provenance");
    s=fullShape(); s.speeds[0].pop_back();
    expectInvalidFullSeries(f,s,"malformed full-data dimensions");
    check(!f.prepared(),"invalid data did not prepare models");
    cout<<"CORE_DATA_REJECTION cases=5 prepared=false\n";
}

static void unitTests() {
    fullSeriesRejectionTests();
    WindowForecaster f;
    const long long t=100000;
    const auto good=example(dp::SELECTED_SENSORS[0],t);
    const auto p=ForecastMethod::Persistence;
    const auto lr=ForecastMethod::LinearRegression;
    const auto nn=ForecastMethod::NeuralNetwork;
    auto forecast=f.predict(good,t,3,p);
    check(forecast.available && forecast.speedMph==40 && forecast.targetTime==t+900 &&
          forecast.originTime==t && forecast.sensorId==good.sensorId && forecast.method==p &&
          forecast.horizonSteps==3 && forecast.reason.empty(),"persistence");
    check(f.predict(good,t,6,p).targetTime==t+1800,"30 minute target");
    check(f.predict(good,t,3,p).speedMph==40,"determinism");
    check(!f.predict(good,t,3,lr).available && !f.predict(good,t,3,nn).available,"not prepared/no fallback");
    auto bad=good; bad.observations.pop_back();
    check(!f.predict(bad,t,3,p).available,"short window");
    bad=good; bad.observations.push_back({t+300,42});
    check(!f.predict(bad,t,3,p).available,"long window");
    bad=good; reverse(bad.observations.begin(),bad.observations.end());
    check(!f.predict(bad,t,3,p).available,"reversed window");
    bad=good; bad.observations[1].timestamp=bad.observations[0].timestamp;
    check(!f.predict(bad,t,3,p).available,"duplicate timestamp");
    bad=good; ++bad.observations[1].timestamp;
    check(!f.predict(bad,t,3,p).available,"irregular timestamp");
    check(!f.predict(good,t+300,3,p).available,"origin mismatch");
    bad=good; bad.sensorId="invalid";
    check(!f.predict(bad,t,3,p).available,"unknown sensor");
    check(!f.predict(good,t,4,p).available,"invalid horizon");
    check(!f.predict(good,t,3,static_cast<ForecastMethod>(99)).available,"invalid method");
    bad=good; bad.observations[3].speedMph=dp::NAN_VALUE;
    check(!f.predict(bad,t,3,p).available,"missing observation");
    bad=good; bad.observations[3].speedMph=numeric_limits<double>::infinity();
    check(!f.predict(bad,t,3,p).available,"infinite observation");
    bad=good; bad.observations[3].speedMph=0;
    check(!f.predict(bad,t,3,p).available,"nonpositive input follows cleaning policy");
    vector<HistoricalWindow> windows;
    for(const auto& id:dp::SELECTED_SENSORS) windows.push_back(example(id,t));
    windows[2].observations[3].speedMph=dp::NAN_VALUE;
    windows[4].observations.back().speedMph=55;
    auto results=f.predictAll(windows,t,3,p);
    check(results.size()==6 && !results[2].available && results[4].available &&
          results[4].speedMph==55 && results[0].speedMph==40,"partial unavailability");
    windows.pop_back(); windows.push_back(windows[0]);
    results=f.predictAll(windows,t,3,p);
    check(!results[0].available && !results[5].available && results[1].available,"duplicate and absent sensor");
    cout<<"WINDOW_UNIT_TESTS_PASSED\n";
}

static string readFile(const string& path) {
    ifstream in(path,ios::binary);
    if(!in) throw runtime_error("cannot read "+path);
    return string(istreambuf_iterator<char>(in),istreambuf_iterator<char>());
}

static void fullTests() {
    const auto series=loadTrafficSeries(BaselineConfig().dataPath);
    check(series.rows()==34272 && series.sensors==dp::SELECTED_SENSORS,"full dataset");
    vector<string> paths, before;
    for(int h:{3,6}) for(const auto& id:series.sensors) {
        paths.push_back("models/metr_la_v1/"+id+"_"+to_string(h*5)+".nn");
        before.push_back(readFile(paths.back()));
    }
    WindowForecaster f; f.prepare(series);
    check(f.prepared(),"preparation");
    auto shifted=series;
    for(auto& t:shifted.times) t+=300;
    expectInvalidFullSeries(f,shifted,"shifted actual METR-LA");
    check(f.prepared(),"failed preparation preserves existing models");
    cout<<"CORE_FULL_TIMELINE_REJECTED=true prepared_preserved=true\n";
    size_t rows=0;
    double maxDifference=0;
    const ForecastMethod methods[]={ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork};
    for(int h:{3,6}) for(size_t s=0;s<series.sensors.size();++s) {
        const auto parts=partitionSamples(series,s,{6,h});
        const auto linear=fitComparisonLinear(parts);
        const auto neural=loadCheckpoint("models/metr_la_v1/"+series.sensors[s]+"_"+to_string(h*5)+".nn",series.sensors[s],h);
        for(auto part:{Part::Validation,Part::Test}) {
            const auto& samples=part==Part::Validation?parts.validation:parts.test;
            for(const auto& sample:samples) {
                HistoricalWindow window{series.sensors[s],{}};
                for(size_t k=sample.originRow-5;k<=sample.originRow;++k)
                    window.observations.push_back({series.times[k],series.speeds[s][k]});
                const auto ref=compareSample(sample,series,s,parts.split,h,part,linear,neural);
                for(size_t i=0;i<3;++i) {
                    const auto result=f.predict(window,series.times[sample.originRow],h,methods[i]);
                    check(result.available && result.reason.empty(),"valid full-dataset forecast");
                    check(result.targetTime==series.times[sample.targetRow],"target timestamp");
                    const double difference=abs(result.speedMph-ref.predictions[i]);
                    maxDifference=max(maxDifference,difference);
                    check(difference==0,"prediction differs from Task 19");
                    check(f.predict(window,result.originTime,h,methods[i]).speedMph==result.speedMph,"repeat");
                }
                ++rows;
            }
        }
    }
    check(rows==110704,"all held-out inputs");
    for(size_t i=0;i<paths.size();++i) check(readFile(paths[i])==before[i],"checkpoint file changed");
    // No future target exists at the final recorded timestamp.
    for(int h:{3,6}) {
        vector<HistoricalWindow> windows;
        for(size_t s=0;s<series.sensors.size();++s) {
            HistoricalWindow window{series.sensors[s],{}};
            for(size_t k=series.rows()-6;k<series.rows();++k)
                window.observations.push_back({series.times[k],series.speeds[s][k]});
            windows.push_back(window);
        }
        // Guarantee finite inputs while preserving actual timestamp semantics.
        for(auto& window:windows) for(auto& o:window.observations) o.speedMph=45;
        windows[1].observations[0].speedMph=dp::NAN_VALUE;
        for(auto method:methods) {
            auto results=f.predictAll(windows,series.times.back(),h,method);
            check(results.size()==6 && !results[1].available,"unavailable sensor/no fallback");
            for(size_t s=0;s<6;++s) if(s!=1)
                check(results[s].available && results[s].targetTime==series.times.back()+h*300 &&
                      results[s].speedMph==f.predict(windows[s],series.times.back(),h,method).speedMph,
                      "independent batch prediction without future target");
        }
    }
    cout<<"WINDOW_EQUIVALENCE rows="<<rows<<" predictions="<<rows*3
        <<" max_abs_difference="<<maxDifference<<" checkpoints_unchanged=12\n";
}

int main(int argc,char** argv) {
    try {
        if(argc==1) unitTests();
        else if(argc==2 && string(argv[1])=="--full") {
            if(!filesystem::exists(BaselineConfig().dataPath)) {
                cout<<"Full data absent; full inference test skipped, no fixture fallback\n";
                return 77;
            }
            fullTests();
        } else throw invalid_argument("unexpected argument");
        return 0;
    } catch(const exception& e) {
        cerr<<"WINDOW_TEST_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
