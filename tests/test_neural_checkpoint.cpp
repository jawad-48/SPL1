#include "../src/neural_experiment.h"
#include "test_util.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>

using namespace std;
using namespace baseline;
using tu::expect;

static bool rejected(const string& text,const string& sensor="716328",int horizon=3) {
    try {parseCheckpoint(text,sensor,horizon);}
    catch(const invalid_argument&) {return true;}
    return false;
}

// Independent checksum calculation for deliberately malformed but checksummed payloads.
static string replaceField(string text,const string& from,const string& to) {
    text=text.substr(0,text.rfind(" checksum "));
    size_t pos=text.find(from);
    if(pos==string::npos) throw logic_error("fixture field absent");
    text.replace(pos,from.size(),to);
    uint64_t value=14695981039346656037ULL;
    for(unsigned char ch:text) value=(value^ch)*1099511628211ULL;
    return text+" checksum "+to_string(value)+"\n";
}

static TrafficSeries fixture() {
    TrafficSeries s;
    s.sensors={"716328"};
    s.speeds.resize(1);
    s.status.resize(1);
    for(int i=0;i<60;++i) {
        s.times.push_back(100000+300*i);
        s.speeds[0].push_back(30+0.2*i+(i%4));
        s.status[0].push_back(dp::ObservationStatus::Measured);
    }
    return s;
}

int main() {
    FrozenNeuralModel original;
    original.info={"716328",3,0,2,3,34,7,0.25,{7,2,3}};
    original.scaler=Standardizer::fromStatistics({1,2,3,4,5,6},{1,2,3,4,5,6},30,4);
    string text=serializeCheckpoint(original);
    auto loaded=parseCheckpoint(text,"716328",3);
    expect("all serialized fields round-trip exactly",serializeCheckpoint(loaded)==text);
    expect("exact raw prediction round-trip",loaded.predict({7,8,9,10,11,12})==original.predict({7,8,9,10,11,12}));
    expect("all parameter arrays restored",loaded.network.parameters().W1==original.network.parameters().W1 &&
           loaded.network.parameters().b1==original.network.parameters().b1 &&
           loaded.network.parameters().W2==original.network.parameters().W2 &&
           loaded.network.parameters().b2==original.network.parameters().b2);
    expect("scaler restored without fitting",loaded.scaler.isFitted() &&
           loaded.scaler.featureMean==original.scaler.featureMean &&
           loaded.scaler.featureStd==original.scaler.featureStd &&
           loaded.scaler.targetMean==30 && loaded.scaler.targetStd==4);
    const string path=(filesystem::temp_directory_path()/"spl1_neural_checkpoint_test.nn").string();
    saveCheckpoint(path,original);
    expect("file save and reload",serializeCheckpoint(loadCheckpoint(path,"716328",3))==text);
    filesystem::remove(path);
    expect("sensor mismatch",rejected(text,"716331",3));
    expect("horizon mismatch",rejected(text,"716328",6));
    expect("truncated file",rejected(text.substr(0,text.size()/2)));
    expect("trailing file bytes",rejected(text+"unexpected"));
    expect("corrupted payload checksum",rejected("X"+text.substr(1)));
    expect("wrong protocol",rejected(replaceField(text,"metr_la_v1","metr_la_v2")));
    expect("wrong dataset",rejected(replaceField(text,METR_LA_SHA256,"wrong")));
    expect("wrong cutoff",rejected(replaceField(text," 23990 "," 23991 ")));
    expect("wrong architecture",rejected(replaceField(text," 0 6 8 42 "," 0 6 9 42 ")));
    expect("nonfinite scaler",rejected(replaceField(text," means 1 "," means nan ")));
    expect("nonpositive scaler",rejected(replaceField(text," scales 1 "," scales 0 ")));
    expect("missing weight",rejected(replaceField(text," b2 0"," b2")));
    expect("nonfinite parameter",rejected(replaceField(text," b2 0"," b2 inf")));
    expect("extra parameter",rejected(replaceField(text," b2 0"," b2 0 1")));
    expect("invalid selected epoch",rejected(replaceField(text," 2 3 34 7 "," 4 3 34 7 ")));
    bool invalid=false;
    try { Standardizer::fromStatistics({1,2},{1},0,1); } catch(const invalid_argument&) {invalid=true;}
    expect("invalid scaler dimensions rejected",invalid);
    invalid=false;
    try { Standardizer::fromStatistics({1},{1},0,0); } catch(const invalid_argument&) {invalid=true;}
    expect("invalid target scale rejected",invalid);

    auto s=fixture();
    auto p=partitionSamples(s,0,{6,3});
    auto a=trainTrafficCandidates(p.train,p.validation,p.split,3);
    for(size_t i=p.split.validationEnd;i<s.rows();++i) s.speeds[0][i]+=1000;
    auto changed=partitionSamples(s,0,{6,3});
    auto b=trainTrafficCandidates(changed.train,changed.validation,changed.split,3);
    expect("all fixed candidates fitted",a.reports.size()==3 && a.selectedIndex>=0 &&
           all_of(a.reports.begin(),a.reports.end(),[](const NeuralTrainingReport& r){return r.success;}));
    bool identical=a.selectedIndex==b.selectedIndex && a.selectedIndex>=0 && a.reports.size()==b.reports.size();
    for(size_t i=0;i<a.reports.size()&&identical;++i)
        identical=a.reports[i].lossHistory==b.reports[i].lossHistory &&
                  a.reports[i].validationHistory==b.reports[i].validationHistory;
    expect("test mutation cannot affect selection or training",identical &&
           a.model.network().parameters().W1==b.model.network().parameters().W1 &&
           a.model.network().parameters().b1==b.model.network().parameters().b1 &&
           a.model.network().parameters().W2==b.model.network().parameters().W2 &&
           a.model.network().parameters().b2==b.model.network().parameters().b2);
    expect("training-only scaler mean",tu::near(a.model.scaler().featureMean[0],35.8,1e-10));
    invalid=false;
    try {auto bad=p.train;bad.push_back(p.validation[0]);trainTrafficCandidates(bad,p.validation,p.split,3);}
    catch(const invalid_argument&) {invalid=true;}
    expect("validation target cannot be used in training",invalid);
    invalid=false;
    try {auto bad=p.validation;bad.push_back(p.test[0]);trainTrafficCandidates(p.train,bad,p.split,3);}
    catch(const invalid_argument&) {invalid=true;}
    expect("test target cannot enter validation",invalid);
    return tu::summary();
}
