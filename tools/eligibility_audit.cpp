#include "../src/sample_partitions.h"

#include <iostream>
#include <stdexcept>

using namespace std;
using namespace baseline;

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
                size_t expectedTrain=0, expectedVal=0, expectedTest=0;
                for(size_t t=5;t+horizon<series.rows();++t) {
                    size_t target=t+horizon;
                    bool valid=true;
                    for(size_t i=t-4;i<=target;++i)
                        if(series.times[i]-series.times[i-1]!=300) valid=false;
                    for(size_t k=0;k<6;++k) {
                        double speed=series.speeds[s][t-k];
                        if(!isfinite(speed)||speed<=0) valid=false;
                    }
                    double y=series.speeds[s][target];
                    if(!isfinite(y)||y<=0||!valid) continue;
                    if(target<split.trainEnd) {++expectedTrain; continue;}
                    if(series.status[s][target]!=dp::ObservationStatus::Measured) continue;
                    if(target<split.validationEnd) {
                        if(t>=split.trainEnd-1) ++expectedVal;
                    } else {
                        if(t>=split.trainEnd-1) ++legacyTest;
                        if(t>=split.validationEnd-1) ++expectedTest;
                        else if(t>=split.trainEnd-1) ++extraMeasured;
                    }
                }
                if(expectedTrain!=p.train.size()||expectedVal!=p.validation.size()||
                   expectedTest!=p.test.size()||legacyTest!=expectedTest+extraMeasured||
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
        cout<<"ELIGIBILITY independent counts agree\n";
        return 0;
    } catch(const exception& e) {
        cerr<<e.what()<<"\n";
        return 1;
    }
}
