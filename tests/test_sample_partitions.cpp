#include "../src/sample_partitions.h"
#include "test_util.h"

#include <cmath>
#include <limits>
#include <stdexcept>

using namespace std;
using namespace baseline;
using tu::expect;
using tu::near;
using dp::ObservationStatus;

static TrafficSeries fixture() {
    TrafficSeries s;
    s.sensors={"synthetic"};
    s.speeds.resize(1);
    s.status.resize(1);
    for (int i=0;i<60;++i) {
        s.times.push_back(100000+i*300);
        s.speeds[0].push_back(20+i);
        s.status[0].push_back(ObservationStatus::Measured);
    }
    return s;
}

static bool rowsAre(const vector<Sample>& samples,size_t first,size_t last) {
    if (samples.size()!=last-first+1) return false;
    for (size_t i=0;i<samples.size();++i)
        if(samples[i].targetRow!=first+i) return false;
    return true;
}

static bool accounted(const SamplePartitions& p) {
    return p.candidates==p.train.size()+p.validation.size()+p.test.size()+
           p.droppedMissing+p.droppedIrregular+p.validationEarly+p.testEarly+
           p.validationNonMeasured+p.testNonMeasured;
}

static bool windowsMatch(const vector<Sample>& samples,const TrafficSeries& s,int horizon) {
    for(const auto& sample:samples) {
        if(sample.x.size()!=6 || sample.targetRow!=sample.originRow+horizon ||
           sample.y!=s.speeds[0][sample.targetRow] || sample.lastObserved!=sample.x[0]) return false;
        for(size_t k=0;k<6;++k)
            if(sample.x[k]!=s.speeds[0][sample.originRow-k]) return false;
    }
    return true;
}

static Standardizer trainingScaler(const SamplePartitions& p) {
    Matrix X;
    Vector y;
    for(const auto& sample:p.train) {
        X.push_back(sample.x);
        y.push_back(sample.y);
    }
    Standardizer scaler;
    scaler.fit(X,y);
    return scaler;
}

int main() {
    auto s=fixture();
    auto a=partitionSamples(s,0,{6,3});
    auto b=partitionSamples(s,0,{6,6});
    expect("60-row chronological boundaries",a.split.trainEnd==42 && a.split.validationEnd==51);
    expect("15 minute exact training targets",rowsAre(a.train,8,41));
    expect("15 minute exact validation targets",rowsAre(a.validation,44,50));
    expect("15 minute exact test targets",rowsAre(a.test,53,59));
    expect("30 minute exact training targets",rowsAre(b.train,11,41));
    expect("30 minute exact validation targets",rowsAre(b.validation,47,50));
    expect("30 minute exact test targets",rowsAre(b.test,56,59));
    expect("15 minute boundary exclusions",a.validationEarly==2 && a.testEarly==2);
    expect("30 minute boundary exclusions",b.validationEarly==5 && b.testEarly==5);
    expect("all candidate rows accounted",accounted(a) && accounted(b) &&
           a.candidates==52 && b.candidates==49);
    expect("earliest validation can use training history",a.validation.front().originRow==41 &&
           a.validation.front().x[5]==56);
    expect("earliest test can use validation history",b.test.front().originRow==50 &&
           b.test.front().x[5]==65);
    expect("six causal input values and correct targets",windowsMatch(a.train,s,3) &&
           windowsMatch(a.validation,s,3) && windowsMatch(a.test,s,3) &&
           windowsMatch(b.train,s,6) && windowsMatch(b.validation,s,6) && windowsMatch(b.test,s,6));

    // Fixed LR would accept target 51 at origin 48, before validation ends at 50.
    size_t oldTest=0;
    for(const auto& sample:buildSamples(s,0,{6,3}).samples)
        if(sample.targetRow>=51 && sample.originRow>=41) ++oldTest;
    expect("legacy fixed-model cutoff admits two unavailable selected-model origins",
           oldTest==9 && a.test.size()==7);

    auto original=trainingScaler(a);
    auto shifted=s;
    for(size_t i=42;i<shifted.rows();++i) shifted.speeds[0][i]+=1000;
    auto after=trainingScaler(partitionSamples(shifted,0,{6,3}));
    expect("future observations cannot change training statistics",original.featureMean==after.featureMean &&
           original.featureStd==after.featureStd && original.targetMean==after.targetMean &&
           original.targetStd==after.targetStd);
    expect("training statistics independently calculated",near(original.featureMean[0],41.5) &&
           near(original.targetMean,44.5)); // origins 5..38, targets 8..41

    s.status[0][20]=ObservationStatus::Imputed;
    s.status[0][45]=ObservationStatus::Imputed;
    s.status[0][54]=ObservationStatus::Unknown;
    auto provenance=partitionSamples(s,0,{6,3});
    expect("usable imputed training target retained",provenance.train.size()==34 &&
           provenance.train[12].targetRow==20 && provenance.train[12].y==40);
    expect("imputed validation target excluded",provenance.validation.size()==6 &&
           provenance.validationNonMeasured==1);
    expect("unknown test target excluded",provenance.test.size()==6 &&
           provenance.testNonMeasured==1);
    expect("imputed input still eligible",provenance.validation.back().originRow==47 &&
           provenance.validation.back().x[2]==65);
    expect("provenance and origin exclusions disjoint",accounted(provenance));
    s.status[0][51]=ObservationStatus::Imputed;
    auto priority=partitionSamples(s,0,{6,3});
    expect("early origin counted once even if target imputed",priority.testEarly==2 &&
           priority.testNonMeasured==1 && accounted(priority));

    s.speeds[0][10]=numeric_limits<double>::quiet_NaN();
    s.status[0][10]=ObservationStatus::Missing;
    for(size_t i=25;i<s.rows();++i) s.times[i]+=300;
    auto damaged=partitionSamples(s,0,{6,3});
    expect("one missing value invalidates target plus six origins",damaged.droppedMissing==7);
    expect("gap invalidates eight full windows",damaged.droppedIrregular==8);
    expect("damaged data accounted",accounted(damaged) && damaged.train.size()==19);
    s.status.clear();
    auto unknown=partitionSamples(s,0,{6,3});
    expect("absent provenance cannot score held out",unknown.validation.empty() && unknown.test.empty() &&
           unknown.validationNonMeasured==7 && unknown.testNonMeasured==7 && accounted(unknown));
    bool rejected=false;
    try { partitionSamples(s,1,{6,3}); }
    catch(const invalid_argument&) { rejected=true; }
    expect("invalid sensor rejected",rejected);
    rejected=false;
    try { partitionSamples(s,0,{6,0}); }
    catch(const invalid_argument&) { rejected=true; }
    expect("invalid horizon rejected",rejected);
    return tu::summary();
}
