#include "../src/sample_partitions.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace std;
using namespace baseline;

// Compare exact chronological row identities, not just equal totals.
static bool matchesRows(const vector<Sample>& samples, const vector<size_t>& rows,
                        size_t horizon, const TrafficSeries& series, size_t sensor) {
    if (samples.size() != rows.size()) return false;
    for (size_t i = 0; i < rows.size(); ++i) {
        const Sample& sample = samples[i];
        if (sample.targetRow != rows[i] || sample.originRow != rows[i]-horizon ||
            sample.x.size() != 6 || sample.y != series.speeds[sensor][rows[i]] ||
            sample.lastObserved != series.speeds[sensor][sample.originRow]) return false;
        for (size_t k = 0; k < 6; ++k)
            if (sample.x[k] != series.speeds[sensor][sample.originRow-k]) return false;
    }
    return true;
}

int main() {
    try {
        const TrafficSeries series=loadTrafficSeries(BaselineConfig().dataPath);
        if(series.rows()!=34272 || series.sensors!=dp::SELECTED_SENSORS || series.status.empty())
            throw runtime_error("expected the verified full 119-day six-sensor data with provenance");
        auto split=chronologicalBoundaries(series.rows(),0.70,0.15);
        cout<<"ELIGIBILITY rows="<<series.rows()<<" trainEnd="<<split.trainEnd
            <<" validationEnd="<<split.validationEnd<<"\n";
        cout<<"ELIGIBILITY_COLUMNS horizon,sensor,candidates,train,validation,test,val_early,test_early,val_nonmeasured,test_nonmeasured,missing,irregular,legacy_test,additional_measured_test_excluded\n";
        for(int horizon:{3,6}) {
            for(size_t s=0;s<series.sensors.size();++s) {
                auto p=partitionSamples(series,s,{6,horizon});
                size_t legacyTest=0, extraMeasured=0;
                // Independently count old and new test eligibility from raw rows,
                // without using buildSamples or the new partition implementation.
                vector<size_t> expectedTrain, expectedVal, expectedTest;
                size_t missing=0, irregular=0, valEarly=0, testEarly=0;
                size_t valNonMeasured=0, testNonMeasured=0;
                for(size_t t=5;t+horizon<series.rows();++t) {
                    size_t target=t+horizon;
                    bool valid=true;
                    for(size_t i=t-4;i<=target;++i)
                        if(series.times[i]-series.times[i-1]!=300) valid=false;
                    if (!valid) { ++irregular; continue; }
                    for(size_t k=0;k<6;++k) {
                        double speed=series.speeds[s][t-k];
                        if(!isfinite(speed)||speed<=0) valid=false;
                    }
                    double y=series.speeds[s][target];
                    if(!isfinite(y)||y<=0||!valid) { ++missing; continue; }
                    if(target<split.trainEnd) {expectedTrain.push_back(target); continue;}
                    bool measured=series.status[s][target]==dp::ObservationStatus::Measured;
                    if(target<split.validationEnd) {
                        if(t<split.trainEnd-1) ++valEarly;
                        else if(!measured) ++valNonMeasured;
                        else expectedVal.push_back(target);
                    } else {
                        if(measured && t>=split.trainEnd-1) ++legacyTest;
                        if(t<split.validationEnd-1) {
                            ++testEarly;
                            if(measured && t>=split.trainEnd-1) ++extraMeasured;
                        } else if(!measured) ++testNonMeasured;
                        else expectedTest.push_back(target);
                    }
                }
                if(!matchesRows(p.train,expectedTrain,horizon,series,s) ||
                   !matchesRows(p.validation,expectedVal,horizon,series,s) ||
                   !matchesRows(p.test,expectedTest,horizon,series,s) ||
                   missing!=p.droppedMissing || irregular!=p.droppedIrregular ||
                   valEarly!=p.validationEarly || testEarly!=p.testEarly ||
                   valNonMeasured!=p.validationNonMeasured || testNonMeasured!=p.testNonMeasured ||
                   legacyTest!=expectedTest.size()+extraMeasured||
                   p.candidates!=p.train.size()+p.validation.size()+p.test.size()+p.validationEarly+
                   p.testEarly+p.validationNonMeasured+p.testNonMeasured+p.droppedMissing+p.droppedIrregular)
                    throw runtime_error("eligibility accounting disagrees with independent reference");
                cout<<"ELIGIBILITY_ROW "<<horizon*5<<","<<series.sensors[s]<<","<<p.candidates<<","
                    <<p.train.size()<<","<<p.validation.size()<<","<<p.test.size()<<","
                    <<p.validationEarly<<","<<p.testEarly<<","<<p.validationNonMeasured<<","
                    <<p.testNonMeasured<<","<<p.droppedMissing<<","<<p.droppedIrregular<<","
                    <<legacyTest<<","<<extraMeasured<<"\n";
            }
        }
        cout<<"ELIGIBILITY independent row identities, values and counts agree\n";
        return 0;
    } catch(const exception& e) {
        cerr<<e.what()<<"\n";
        return 1;
    }
}
