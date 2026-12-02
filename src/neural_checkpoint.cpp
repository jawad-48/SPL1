#include "neural_checkpoint.h"
#include "data_utils.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>

using namespace std;

namespace baseline {

vector<NeuralCandidate> frozenCandidates() {
    NeuralTrainingOptions training{0.02,80,128,true,42};
    NeuralValidationOptions validation{10,1e-6};
    NeuralCandidate a{{6,8,42},training,validation};
    NeuralCandidate b=a, c=a;
    b.training.learningRate=0.005;
    c.config.hiddenSize=16;
    return {a,b,c};
}

static void checkInfo(const NeuralModelInfo& info) {
    if (find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),info.sensor)==dp::SELECTED_SENSORS.end() ||
        (info.horizon!=3 && info.horizon!=6) || info.candidate<0 || info.candidate>=3 ||
        info.bestEpoch<0 || info.bestEpoch>info.executedEpochs ||
        info.executedEpochs<1 || info.executedEpochs>80 ||
        info.trainCount==0 || info.trainCount>23990 || info.validationCount==0 ||
        info.validationCount>5141 || info.validationMetrics.n!=info.validationCount ||
        !isfinite(info.validationMse) || info.validationMse<0 ||
        !isfinite(info.validationMetrics.mae) || info.validationMetrics.mae<0 ||
        !isfinite(info.validationMetrics.rmse) || info.validationMetrics.rmse<0 ||
        info.validationMetrics.mae>info.validationMetrics.rmse+1e-9)
        throw invalid_argument("invalid frozen model metadata");
}

static void checkModel(const FrozenNeuralModel& model) {
    checkInfo(model.info);
    const auto expected=frozenCandidates()[model.info.candidate].config;
    const auto actual=model.network.config();
    if(actual.inputSize!=expected.inputSize || actual.hiddenSize!=expected.hiddenSize ||
       actual.seed!=expected.seed || !model.scaler.isFitted() ||
       model.scaler.featureMean.size()!=6 || model.scaler.featureStd.size()!=6)
        throw invalid_argument("incompatible model configuration or scaler");
    Standardizer::fromStatistics(model.scaler.featureMean,model.scaler.featureStd,
                                  model.scaler.targetMean,model.scaler.targetStd);
}

// FNV-1a detects accidental payload corruption, not malicious tampering.
static uint64_t checksum(const string& payload) {
    uint64_t hash=14695981039346656037ULL;
    for(unsigned char ch:payload) {
        hash ^= ch;
        hash *= 1099511628211ULL;
    }
    return hash;
}

static void writeVector(ostream& out,const Vector& values) {
    for(double value:values) out << ' ' << value;
}

string serializeCheckpoint(const FrozenNeuralModel& model) {
    checkModel(model);
    const auto& info=model.info;
    const auto candidate=frozenCandidates()[info.candidate];
    const auto& p=model.network.parameters();
    const auto& s=model.scaler;
    ostringstream out;
    out.imbue(locale::classic());
    out<<setprecision(numeric_limits<double>::max_digits10);
    out<<"SPL1_NN_1 "<<NEURAL_PROTOCOL<<' '<<METR_LA_SHA256
       <<" 34272 23990 29131 "<<info.sensor<<' '<<info.horizon<<' '<<info.candidate
       <<' '<<candidate.config.inputSize<<' '<<candidate.config.hiddenSize<<' '<<candidate.config.seed
       <<' '<<candidate.training.learningRate<<' '<<candidate.training.maxEpochs
       <<' '<<candidate.training.batchSize<<' '<<candidate.training.shuffle<<' '<<candidate.training.shuffleSeed
       <<' '<<candidate.validation.patience<<' '<<candidate.validation.minImprovement
       <<' '<<info.bestEpoch<<' '<<info.executedEpochs<<' '<<info.trainCount<<' '<<info.validationCount
       <<' '<<info.validationMse<<' '<<info.validationMetrics.mae<<' '<<info.validationMetrics.rmse
       <<" means";
    writeVector(out,s.featureMean);
    out<<" scales"; writeVector(out,s.featureStd);
    out<<" target "<<s.targetMean<<' '<<s.targetStd<<" W1";
    for(const auto& row:p.W1) writeVector(out,row);
    out<<" b1"; writeVector(out,p.b1);
    out<<" W2"; writeVector(out,p.W2[0]);
    out<<" b2"; writeVector(out,p.b2);
    string payload=out.str();
    return payload+" checksum "+to_string(checksum(payload))+"\n";
}

static void word(istream& in,const string& expected) {
    string value;
    if(!(in>>value) || value!=expected) throw invalid_argument("unexpected checkpoint token: "+expected);
}

static Vector readVector(istream& in,size_t n) {
    Vector result(n);
    for(double& value:result)
        if(!(in>>value)||!isfinite(value)) throw invalid_argument("invalid checkpoint number");
    return result;
}

FrozenNeuralModel parseCheckpoint(const string& text,const string& sensor,int horizon) {
    if(text.size()>32768) throw invalid_argument("checkpoint too large");
    const size_t pos=text.rfind(" checksum ");
    if(pos==string::npos) throw invalid_argument("missing checkpoint checksum");
    string payload=text.substr(0,pos);
    if(text.substr(pos+10)!=to_string(checksum(payload))+"\n")
        throw invalid_argument("checkpoint checksum mismatch");
    istringstream in(payload);
    in.imbue(locale::classic());
    word(in,"SPL1_NN_1");
    word(in,NEURAL_PROTOCOL);
    word(in,METR_LA_SHA256);
    word(in,"34272"); word(in,"23990"); word(in,"29131");
    NeuralModelInfo info;
    NeuralCandidate stored;
    if(!(in>>info.sensor>>info.horizon>>info.candidate
         >>stored.config.inputSize>>stored.config.hiddenSize>>stored.config.seed
         >>stored.training.learningRate>>stored.training.maxEpochs>>stored.training.batchSize
         >>stored.training.shuffle>>stored.training.shuffleSeed
         >>stored.validation.patience>>stored.validation.minImprovement
         >>info.bestEpoch>>info.executedEpochs>>info.trainCount>>info.validationCount
         >>info.validationMse>>info.validationMetrics.mae>>info.validationMetrics.rmse))
        throw invalid_argument("invalid checkpoint header");
    info.validationMetrics.n=info.validationCount;
    checkInfo(info);
    if(info.sensor!=sensor || info.horizon!=horizon)
        throw invalid_argument("checkpoint sensor or horizon mismatch");
    const auto expected=frozenCandidates()[info.candidate];
    if(stored.config.inputSize!=expected.config.inputSize ||
       stored.config.hiddenSize!=expected.config.hiddenSize || stored.config.seed!=expected.config.seed ||
       stored.training.learningRate!=expected.training.learningRate ||
       stored.training.maxEpochs!=expected.training.maxEpochs ||
       stored.training.batchSize!=expected.training.batchSize ||
       stored.training.shuffle!=expected.training.shuffle ||
       stored.training.shuffleSeed!=expected.training.shuffleSeed ||
       stored.validation.patience!=expected.validation.patience ||
       stored.validation.minImprovement!=expected.validation.minImprovement)
        throw invalid_argument("checkpoint differs from frozen configuration");
    word(in,"means"); Vector means=readVector(in,6);
    word(in,"scales"); Vector scales=readVector(in,6);
    word(in,"target"); Vector target=readVector(in,2);
    Standardizer scaler=Standardizer::fromStatistics(means,scales,target[0],target[1]);
    NeuralParameters p;
    word(in,"W1");
    for(int j=0;j<stored.config.hiddenSize;++j) p.W1.push_back(readVector(in,6));
    word(in,"b1"); p.b1=readVector(in,stored.config.hiddenSize);
    word(in,"W2"); p.W2={readVector(in,stored.config.hiddenSize)};
    word(in,"b2"); p.b2=readVector(in,1);
    string extra;
    if(in>>extra) throw invalid_argument("trailing checkpoint fields");
    NeuralNetwork network(stored.config);
    network.setParameters(p);
    FrozenNeuralModel model{info,network,scaler};
    checkModel(model);
    return model;
}

void saveCheckpoint(const string& path,const FrozenNeuralModel& model) {
    string content=serializeCheckpoint(model);
    ofstream out(path,ios::binary);
    if(!(out<<content)) throw runtime_error("cannot write checkpoint: "+path);
    out.close();
    if(!out) throw runtime_error("cannot finish checkpoint: "+path);
}

FrozenNeuralModel loadCheckpoint(const string& path,const string& sensor,int horizon) {
    ifstream in(path,ios::binary);
    if(!in) throw runtime_error("cannot open checkpoint: "+path);
    string text;
    char ch;
    while(in.get(ch)) {
        text+=ch;
        if(text.size()>32768) throw invalid_argument("checkpoint too large");
    }
    if(in.bad()) throw runtime_error("cannot read checkpoint: "+path);
    return parseCheckpoint(text,sensor,horizon);
}

double FrozenNeuralModel::predict(const Vector& x) const {
    return network.predictRaw(x,scaler);
}

} // namespace baseline
