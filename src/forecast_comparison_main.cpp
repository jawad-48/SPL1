#include "forecast_comparison.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <map>
#include <sstream>
#include <stdexcept>
#include <limits>

using namespace std;
using namespace baseline;
namespace fs=std::filesystem;

const string predictionHeader="horizon_min,sensor,part,origin_row,target_row,origin_time,target_time,x0,x1,x2,x3,x4,x5,actual,persistence,linear,neural,persistence_error,linear_error,neural_error,imputed_inputs,speed_condition,change_condition";
const string metricHeader="horizon_min,part,scope,model,n,mae,rmse,bias,nonpositive,missing,failures,mae_improvement_vs_persistence_pct,rmse_improvement_vs_persistence_pct,mae_improvement_vs_linear_pct,rmse_improvement_vs_linear_pct";
const char* names[]={"persistence","linear","neural"};

static ostringstream line() {
    ostringstream out;
    out.imbue(locale::classic());
    out<<setprecision(17);
    return out;
}

static void emit(ostream& out,const string& tag,const string& value) {
    out<<value<<'\n';
    if(!out) throw runtime_error("report write failed");
    if(!tag.empty()) cout<<tag<<' '<<value<<'\n';
}

static void reportScores(ostream& out,const string& tag,int horizon,const string& part,
                         const string& scope,const ModelScores& scores) {
    const auto pe=scores[0].result().errors;
    const auto lr=scores[1].result().errors;
    for(size_t i=0;i<3;++i) {
        const auto s=scores[i].result();
        if(s.errors.n!=pe.n) throw runtime_error("unequal prediction coverage");
        auto row=line();
        row<<horizon*5<<','<<part<<','<<scope<<','<<names[i]<<','<<s.errors.n<<','
           <<s.errors.mae<<','<<s.errors.rmse<<','<<s.bias<<','<<s.nonpositive<<",0,0,";
        if(pe.n) row<<improvementPercent(pe.mae,s.errors.mae)<<','<<improvementPercent(pe.rmse,s.errors.rmse)
                   <<','<<improvementPercent(lr.mae,s.errors.mae)<<','<<improvementPercent(lr.rmse,s.errors.rmse);
        else row<<"nan,nan,nan,nan";
        emit(out,tag,row.str());
    }
}

struct Example {
    double error=0;
    string row;
};

struct ExampleSet {
    Example best,worst;
    void observe(const string& row,double error) {
        if(best.row.empty()||error<best.error) best={error,row};
        if(worst.row.empty()||error>worst.error) worst={error,row};
    }
};

static void benchmark(ostream& out,int horizon,const string& sensor,const vector<Sample>& samples,
                      const LinearModel& linear,const FrozenNeuralModel& neural,const string& path) {
    using Clock=chrono::steady_clock;
    constexpr size_t repeats=200000, loads=100;
    const size_t n=min<size_t>(samples.size(),256);
    if(!n) throw runtime_error("no benchmark inputs");
    volatile double sink=0;
    // All three loops use identical inputs, index arithmetic and accumulation.
    for(size_t model=0;model<3;++model) {
        auto start=Clock::now();
        for(size_t i=0;i<repeats;++i) {
            const auto& x=samples[i%n].x;
            double p=model==0?x[0]:model==1?linear.predict(x):neural.predict(x);
            sink=sink+p;
        }
        double ns=chrono::duration<double,nano>(Clock::now()-start).count()/repeats;
        auto row=line(); row<<horizon*5<<','<<sensor<<','<<names[model]<<','<<repeats<<','<<ns;
        emit(out,"TIMING_ROW",row.str());
    }
    auto start=Clock::now();
    for(size_t i=0;i<loads;++i) {
        auto model=loadCheckpoint(path,sensor,horizon);
        sink=sink+model.network.parameters().b2[0];
    }
    double ns=chrono::duration<double,nano>(Clock::now()-start).count()/loads;
    auto row=line(); row<<horizon*5<<','<<sensor<<",checkpoint_load,"<<loads<<','<<ns;
    emit(out,"TIMING_ROW",row.str());
    if(!isfinite(sink)) throw runtime_error("benchmark accumulator overflow");
}

static void verifyScaler(const FrozenNeuralModel& neural,const vector<Sample>& train) {
    Matrix X; Vector y;
    for(const auto& s:train) {X.push_back(s.x);y.push_back(s.y);}
    Standardizer scaler; scaler.fit(X,y);
    if(scaler.featureMean!=neural.scaler.featureMean || scaler.featureStd!=neural.scaler.featureStd ||
       scaler.targetMean!=neural.scaler.targetMean || scaler.targetStd!=neural.scaler.targetStd)
        throw runtime_error("frozen scaler not identical to shared training statistics");
}

int main(int argc,char** argv) {
    try {
        if(argc>2) throw invalid_argument("usage: forecast_comparison [empty_output_directory]");
        fs::path output=argc==2?argv[1]:"build/comparison";
        if(fs::exists(output)&&!fs::is_empty(output)) throw runtime_error("output must be empty");
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        if(series.rows()!=34272||series.sensors!=dp::SELECTED_SENSORS||series.status.empty())
            throw runtime_error("full verified dataset required; no fixture fallback");
        fs::create_directories(output);
        ofstream predictions(output/"predictions.csv"),metrics(output/"metrics.csv"),
                 conditions(output/"conditions.csv"),examples(output/"examples.csv"),
                 counts(output/"counts.csv"),timings(output/"timings.csv");
        if(!predictions||!metrics||!conditions||!examples||!counts||!timings)
            throw runtime_error("cannot open comparison reports");
        emit(predictions,"",predictionHeader);
        emit(metrics,"METRIC_HEADER",metricHeader);
        emit(conditions,"CONDITION_HEADER",metricHeader);
        emit(examples,"EXAMPLE_HEADER","example,"+predictionHeader);
        emit(counts,"COUNT_HEADER","horizon_min,sensor,train,validation,test");
        emit(timings,"TIMING_HEADER","horizon_min,sensor,operation,repetitions,ns_per_operation");
        size_t compared=0;
        for(int horizon:{3,6}) {
            ModelScores pooled[2];
            map<string,ModelScores> categories[2];
            ExampleSet extremes;
            size_t trainCount=0, valCount=0, testCount=0;
            for(size_t sensor=0;sensor<series.sensors.size();++sensor) {
                const string id=series.sensors[sensor];
                const auto parts=partitionSamples(series,sensor,{6,horizon});
                string path="models/metr_la_v1/"+id+"_"+to_string(horizon*5)+".nn";
                const auto neural=loadCheckpoint(path,id,horizon);
                const string before=serializeCheckpoint(neural);
                if(parts.train.size()!=neural.info.trainCount||
                   parts.validation.size()!=neural.info.validationCount)
                    throw runtime_error("checkpoint sample counts mismatch");
                verifyScaler(neural,parts.train);
                const auto linear=fitComparisonLinear(parts);
                auto count=line();
                count<<horizon*5<<','<<id<<','<<parts.train.size()<<','<<parts.validation.size()<<','<<parts.test.size();
                emit(counts,"COUNT_ROW",count.str());
                trainCount+=parts.train.size();valCount+=parts.validation.size();testCount+=parts.test.size();
                for(int p=0;p<2;++p) {
                    const Part part=p==0?Part::Validation:Part::Test;
                    const string name=p==0?"validation":"test";
                    const auto& samples=p==0?parts.validation:parts.test;
                    ModelScores local;
                    for(size_t i=0;i<samples.size();++i) {
                        ForecastRow row;
                        try {row=compareSample(samples[i],series,sensor,parts.split,horizon,part,linear,neural);}
                        catch(const exception& e) {
                            cerr<<"PREDICTION_FAILURE "<<horizon*5<<','<<id<<','<<name<<','
                                <<samples[i].targetRow<<','<<e.what()<<'\n';
                            throw;
                        }
                        scoreRow(local,row);scoreRow(pooled[p],row);
                        scoreRow(categories[p][speedCondition(row.actual)],row);
                        const string change=changeCondition(row.x[0],row.actual);
                        scoreRow(categories[p][change],row);
                        if(change!="stable") scoreRow(categories[p]["rapid_change"],row);
                        scoreRow(categories[p][row.imputedInputs?"imputed_input":"measured_inputs"],row);
                        const string csv=predictionCsv(row,series,id,horizon,part);
                        emit(predictions,"",csv);
                        if(p==1) {
                            extremes.observe(csv,abs(row.predictions[2]-row.actual));
                            if(sensor==0&&i<12) emit(examples,"EXAMPLE_ROW","chronological,"+csv);
                        }
                        ++compared;
                    }
                    reportScores(metrics,"METRIC_ROW",horizon,name,id,local);
                    if(p==0) {
                        auto m=local[2].result().errors;
                        if(m.n!=neural.info.validationMetrics.n||
                           m.mae!=neural.info.validationMetrics.mae||m.rmse!=neural.info.validationMetrics.rmse)
                            throw runtime_error("validation errors do not reproduce checkpoint");
                    }
                }
                benchmark(timings,horizon,id,parts.validation,linear,neural,path);
                if(serializeCheckpoint(neural)!=before) throw runtime_error("frozen parameters mutated");
            }
            if(trainCount!=(horizon==3?136164:135850)||valCount!=(horizon==3?28206:28098)||
               testCount!=(horizon==3?27263:27137)) throw runtime_error("full eligibility mismatch");
            for(int p=0;p<2;++p) {
                string part=p==0?"validation":"test";
                reportScores(metrics,"METRIC_ROW",horizon,part,"pooled",pooled[p]);
                for(const string category:{"congested","moderate","free_flow","stable","rapid_change",
                                            "rapid_drop","rapid_recovery","imputed_input","measured_inputs"})
                    reportScores(conditions,"CONDITION_ROW",horizon,part,category,categories[p][category]);
            }
            emit(examples,"EXAMPLE_ROW","best_neural,"+extremes.best.row);
            emit(examples,"EXAMPLE_ROW","worst_neural,"+extremes.worst.row);
        }
        for(ostream* file:{&predictions,&metrics,&conditions,&examples,&counts,&timings}) {
            file->flush();
            if(!*file) throw runtime_error("cannot finalize report");
        }
        if(compared!=110704) throw runtime_error("unexpected comparison total");
        cout<<"COMPARISON_COMPLETE rows="<<compared<<" predictions="<<compared*3
            <<" neural_test_predictions=54400 missing=0 failures=0\n";
        return 0;
    } catch(const exception& e) {
        cerr<<"COMPARISON_INCOMPLETE "<<e.what()<<'\n';
        return 1;
    }
}
