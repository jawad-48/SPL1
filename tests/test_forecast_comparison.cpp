#include "../src/forecast_comparison.h"
#include "test_util.h"
#include <limits>
#include <cmath>
#include <stdexcept>

using namespace std;
using namespace baseline;
using tu::expect;
using tu::near;

int main() {
    ForecastAccumulator a;
    a.add(2,4);a.add(7,4);a.add(-1,2);
    auto m=a.result();
    expect("independent MAE",m.errors.n==3 && near(m.errors.mae,8.0/3));
    expect("independent pooled RMSE",near(m.errors.rmse,sqrt(22.0/3)));
    expect("signed prediction bias",near(m.bias,-2.0/3));
    expect("nonpositive prediction counted without clipping",m.nonpositive==1);
    expect("relative improvement",near(improvementPercent(4,3),25));
    expect("relative deterioration",near(improvementPercent(4,5),-25));
    expect("zero denominator undefined",isnan(improvementPercent(0,1)));
    expect("speed category boundaries",speedCondition(34.99)=="congested"&&speedCondition(35)=="moderate"&&speedCondition(55)=="free_flow");
    expect("change category boundaries",changeCondition(50,40)=="rapid_drop"&&changeCondition(50,60)=="rapid_recovery"&&changeCondition(50,59.99)=="stable");

    TrafficSeries series;
    series.sensors={"716328"};series.speeds.resize(1);series.status.resize(1);
    for(int i=0;i<60;++i) {
        series.times.push_back(100000+i*300);
        series.speeds[0].push_back(30+0.2*i+(i%4));
        series.status[0].push_back(dp::ObservationStatus::Measured);
    }
    series.status[0][49]=dp::ObservationStatus::Imputed;
    auto parts=partitionSamples(series,0,{6,3});
    auto linear=fitComparisonLinear(parts);
    const auto neural=loadCheckpoint("models/metr_la_v1/716328_15.nn","716328",3);
    const string before=serializeCheckpoint(neural);
    const auto& s=parts.test.front();
    auto row=compareSample(s,series,0,parts.split,3,Part::Test,linear,neural);
    expect("identical shared row identity",row.originRow==50 && row.targetRow==53 &&
           row.actual==series.speeds[0][53] && row.x==s.x);
    expect("all three prediction methods match independent calls",row.predictions[0]==s.x[0] &&
           row.predictions[1]==linear.predict(s.x)&&row.predictions[2]==neural.predict(s.x));
    expect("imputed history provenance",row.imputedInputs==1);
    ModelScores scores;
    for(const auto& sample:parts.test) scoreRow(scores,compareSample(sample,series,0,parts.split,3,Part::Test,linear,neural));
    expect("equal coverage for all models",scores[0].result().errors.n==7&&scores[1].result().errors.n==7&&scores[2].result().errors.n==7);
    expect("prediction output reproducible",predictionCsv(row,series,"716328",3,Part::Test)==
           predictionCsv(compareSample(s,series,0,parts.split,3,Part::Test,linear,neural),series,"716328",3,Part::Test));
    expect("frozen parameters unchanged",serializeCheckpoint(neural)==before);
    bool bad=false;
    try {compareSample(s,series,0,parts.split,3,Part::Validation,linear,neural);}
    catch(const invalid_argument&) {bad=true;}
    expect("test rows cannot be validation rows",bad);
    bad=false;
    try {compareSample(s,series,0,parts.split,6,Part::Test,linear,neural);}
    catch(const invalid_argument&) {bad=true;}
    expect("wrong horizon rejected",bad);
    bad=false;
    auto wrong=series;wrong.sensors[0]="716331";
    try {compareSample(s,wrong,0,parts.split,3,Part::Test,linear,neural);}
    catch(const invalid_argument&) {bad=true;}
    expect("wrong sensor rejected",bad);
    bad=false;
    auto early=s;early.originRow=48;early.targetRow=51;
    try {compareSample(early,series,0,parts.split,3,Part::Test,linear,neural);}
    catch(const invalid_argument&) {bad=true;}
    expect("premature forecast origin rejected",bad);
    bad=false;
    auto unknown=series;unknown.status[0][s.targetRow]=dp::ObservationStatus::Unknown;
    try {compareSample(s,unknown,0,parts.split,3,Part::Test,linear,neural);}
    catch(const invalid_argument&) {bad=true;}
    expect("unknown target rejected",bad);
    bad=false;
    auto invalid=row;invalid.predictions[2]=numeric_limits<double>::infinity();
    try {scoreRow(scores,invalid);}catch(const invalid_argument&) {bad=true;}
    expect("nonfinite prediction fails without partial scoring",bad&&scores[0].result().errors.n==7);
    bad=false;
    auto leaked=parts;leaked.train.push_back(s);
    try {fitComparisonLinear(leaked);}catch(const invalid_argument&) {bad=true;}
    expect("test cannot enter LR training",bad);
    return tu::summary();
}
