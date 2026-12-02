#include "neural_experiment.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <stdexcept>
#include <sstream>
#include <cmath>

using namespace std;
using namespace baseline;
namespace fs=std::filesystem;

static void emit(ostream& file,const string& type,const string& row) {
    file<<row<<'\n';
    if(!file) throw runtime_error("cannot write experiment report");
    cout<<type<<' '<<row<<endl;
}

static ostringstream line() {
    ostringstream out;
    out.imbue(locale::classic());
    out<<setprecision(17);
    return out;
}

static void reportCandidates(const string& sensor,int horizon,const NeuralSelectionResult& result,
                             ofstream& candidates,ofstream& history) {
    const auto configs=frozenCandidates();
    for(size_t i=0;i<result.reports.size();++i) {
        const auto& r=result.reports[i];
        auto row=line();
        row<<horizon*5<<','<<sensor<<','<<char('A'+i)<<','<<configs[i].config.hiddenSize
           <<','<<configs[i].training.learningRate<<','<<r.success<<','<<r.initialMse<<','
           <<r.initialValidationMse<<','<<r.finalMse<<','<<r.bestValidationMse<<','<<r.finalValidationMse
           <<','<<r.bestEpoch<<','<<r.epochsCompleted<<','<<r.updates<<','<<r.termination
           <<','<<(static_cast<int>(i)==result.selectedIndex)<<','<<r.failure;
        emit(candidates,"CANDIDATE_ROW",row.str());
        auto curve=line();
        curve<<horizon*5<<','<<sensor<<','<<char('A'+i);
        for(size_t e=0;e<r.lossHistory.size();++e)
            curve<<','<<r.lossHistory[e]<<':'<<r.validationHistory.at(e);
        emit(history,"HISTORY_ROW",curve.str());
        cout<<"FIT_SECONDS "<<horizon*5<<','<<sensor<<','<<char('A'+i)<<','
            <<setprecision(9)<<result.fitSeconds.at(i)<<endl;
    }
}

int main(int argc,char** argv) {
    try {
        if(argc>2) throw invalid_argument("usage: neural_full_training [output_directory]");
        fs::path output=argc==2?argv[1]:"build/neural_models";
        if(fs::exists(output) && !fs::is_empty(output))
            throw runtime_error("output directory must be empty; never overwrite a frozen experiment");
        // No traffic path override: actual experiments require the full prepared data.
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        if(series.rows()!=34272 || series.sensors!=dp::SELECTED_SENSORS || series.status.empty())
            throw runtime_error("run checksum-verified setup_full_data first; no sample fallback");
        fs::create_directories(output);
        ofstream candidates(output/"candidates.csv"),history(output/"history.csv"),
                 selected(output/"selected.csv"),pooledReport(output/"pooled.csv");
        if(!candidates||!history||!selected||!pooledReport) throw runtime_error("cannot create reports");
        emit(candidates,"CANDIDATE_HEADER","horizon_min,sensor,candidate,hidden,rate,success,initial_train_mse,initial_val_mse,restored_train_mse,best_val_mse,restored_val_mse,best_epoch,executed_epochs,updates,termination,selected,failure");
        emit(history,"HISTORY_HEADER","horizon_min,sensor,candidate,epoch0_train:val,epoch1_train:val,...");
        emit(selected,"SELECTED_HEADER","horizon_min,sensor,candidate,train_count,val_count,test_count,best_epoch,executed_epochs,val_mse,val_mae_mph,val_rmse_mph,nonpositive,reload_equal");
        emit(pooledReport,"POOLED_HEADER","horizon_min,val_count,val_mae_mph,val_rmse_mph,nonpositive");
        size_t fitted=0;
        bool failed=false;
        for(int horizon:{3,6}) {
            MetricAccumulator pooled;
            size_t invalid=0;
            for(size_t s=0;s<series.sensors.size();++s) {
                const string& sensor=series.sensors[s];
                auto parts=partitionSamples(series,s,{6,horizon});
                // Only these two vectors cross the training boundary.
                const size_t testCount=parts.test.size();
                parts.test.clear();
                const auto result=trainTrafficCandidates(parts.train,parts.validation,parts.split,horizon);
                reportCandidates(sensor,horizon,result,candidates,history);
                if(result.selectedIndex<0) {
                    cerr<<"NO_SELECTED_MODEL "<<horizon*5<<' '<<sensor<<endl;
                    failed=true; continue;
                }
                const auto& r=result.reports[result.selectedIndex];
                FrozenNeuralModel model;
                model.info={sensor,horizon,result.selectedIndex,r.bestEpoch,r.epochsCompleted,
                            parts.train.size(),parts.validation.size(),r.finalValidationMse,{}};
                model.network=result.model.network();
                model.scaler=result.model.scaler();
                size_t nonpositive=0;
                model.info.validationMetrics=scoreNeuralValidation(model,parts.validation,parts.split,pooled,nonpositive);
                invalid+=nonpositive;
                // Recompute scaler from training rows, independently of the fitted network.
                Matrix X; Vector y;
                for(const auto& sample:parts.train) {X.push_back(sample.x);y.push_back(sample.y);}
                Standardizer reference; reference.fit(X,y);
                if(reference.featureMean!=model.scaler.featureMean ||
                   reference.featureStd!=model.scaler.featureStd ||
                   reference.targetMean!=model.scaler.targetMean || reference.targetStd!=model.scaler.targetStd)
                    throw runtime_error("scaler differs from training-only reference");
                const string filename=sensor+"_"+to_string(horizon*5)+".nn";
                const string path=(output/filename).string();
                saveCheckpoint(path,model);
                const auto loaded=loadCheckpoint(path,sensor,horizon);
                if(serializeCheckpoint(loaded)!=serializeCheckpoint(model))
                    throw runtime_error("checkpoint parameters or metadata differ after reload");
                size_t equal=0;
                for(const auto& sample:parts.validation) {
                    if(loaded.predict(sample.x)!=result.model.predict(sample.x))
                        throw runtime_error("validation prediction changed after reload");
                    ++equal;
                }
                auto row=line();
                row<<horizon*5<<','<<sensor<<','<<char('A'+result.selectedIndex)<<','<<parts.train.size()
                   <<','<<parts.validation.size()<<','<<testCount<<','<<r.bestEpoch<<','<<r.epochsCompleted
                   <<','<<r.finalValidationMse<<','<<model.info.validationMetrics.mae<<','
                   <<model.info.validationMetrics.rmse<<','<<nonpositive<<','<<equal;
                emit(selected,"SELECTED_ROW",row.str());
                cout<<"MODEL_FILE "<<filename<<' '<<serializeCheckpoint(loaded)<<flush;
                ++fitted;
            }
            if(!failed) {
                const auto m=pooled.result();
                auto row=line();
                row<<horizon*5<<','<<m.n<<','<<m.mae<<','<<m.rmse<<','<<invalid;
                emit(pooledReport,"POOLED_ROW",row.str());
            }
        }
        if(failed || fitted!=12) throw runtime_error("incomplete neural experiment");
        cout<<"NEURAL_EXPERIMENT_COMPLETE models="<<fitted<<" neural_test_predictions=0"<<endl;
        return 0;
    } catch(const exception& e) {
        cerr<<e.what()<<endl;
        return 1;
    }
}
