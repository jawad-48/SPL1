#include "forecast_comparison.h"
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>

using namespace std;

namespace baseline {

void ForecastAccumulator::add(double prediction,double actual) {
    if(!isfinite(prediction)||!isfinite(actual))
        throw invalid_argument("nonfinite forecast or target");
    double next=signedError_+(prediction-actual);
    if(!isfinite(next)) throw overflow_error("bias sum overflow");
    errors_.add(prediction,actual);
    signedError_=next;
    if(prediction<=0) ++nonpositive_;
}

ForecastMetrics ForecastAccumulator::result() const {
    Metrics m=errors_.result();
    return {m,m.n?signedError_/m.n:dp::NAN_VALUE,nonpositive_};
}

void scoreRow(ModelScores& scores,const ForecastRow& row) {
    // Validate every prediction before scoring any model.
    for(double p:row.predictions)
        if(!isfinite(p)) throw invalid_argument("nonfinite comparison prediction");
    for(size_t i=0;i<scores.size();++i) scores[i].add(row.predictions[i],row.actual);
}

double improvementPercent(double reference,double model) {
    if(!isfinite(reference)||!isfinite(model)||reference<0||model<0)
        throw invalid_argument("invalid error metric");
    if(reference==0) return dp::NAN_VALUE;
    return 100*(reference-model)/reference;
}

string speedCondition(double actual) {
    if(!isfinite(actual)||actual<=0) throw invalid_argument("invalid actual speed");
    if(actual<35) return "congested";
    if(actual<55) return "moderate";
    return "free_flow";
}

string changeCondition(double last,double actual) {
    if(!isfinite(last)||!isfinite(actual)) throw invalid_argument("invalid speed change");
    if(abs(actual-last)<10) return "stable";
    return actual<last?"rapid_drop":"rapid_recovery";
}

LinearModel fitComparisonLinear(const SamplePartitions& parts) {
    Matrix X;
    Vector y;
    for(const auto& sample:parts.train) {
        if(sample.targetRow>=parts.split.trainEnd)
            throw invalid_argument("held-out target in LR training");
        X.push_back(sample.x);
        y.push_back(sample.y);
    }
    LinearModel model;
    auto result=model.fit(X,y,GdOptions());
    if(!result.converged) throw runtime_error("comparison LR did not converge");
    return model;
}

ForecastRow compareSample(const Sample& s,const TrafficSeries& series,size_t sensor,
                           const SplitBoundaries& split,int horizon,Part part,
                           const LinearModel& linear,const FrozenNeuralModel& neural) {
    if(sensor>=series.sensors.size()||neural.info.sensor!=series.sensors[sensor]||
       neural.info.horizon!=horizon||(horizon!=3&&horizon!=6)||
       split.rows!=series.rows()||split.trainEnd==0||split.validationEnd<=split.trainEnd||
       part==Part::Train||s.originRow<5||s.targetRow>=series.rows()||
       s.originRow>=s.targetRow||s.targetRow-s.originRow!=static_cast<size_t>(horizon)||
       partOfTargetRow(s.targetRow,split)!=part||
       s.originRow<(part==Part::Validation?split.trainEnd:split.validationEnd)-1||
       series.status.empty()||series.status.at(sensor).at(s.targetRow)!=dp::ObservationStatus::Measured||
       s.x.size()!=6||s.y!=series.speeds.at(sensor).at(s.targetRow)||s.lastObserved!=s.x[0])
        throw invalid_argument("incompatible or ineligible comparison row");
    ForecastRow row;
    row.originRow=s.originRow; row.targetRow=s.targetRow; row.x=s.x; row.actual=s.y;
    for(size_t k=0;k<6;++k) {
        if(s.x[k]!=series.speeds.at(sensor).at(s.originRow-k))
            throw invalid_argument("comparison feature differs from historical observation");
        if(series.status.at(sensor).at(s.originRow-k)==dp::ObservationStatus::Imputed)
            ++row.imputedInputs;
    }
    row.predictions={s.lastObserved,linear.predict(s.x),neural.predict(s.x)};
    for(double p:row.predictions)
        if(!isfinite(p)) throw overflow_error("nonfinite forecast; comparison incomplete");
    return row;
}

string predictionCsv(const ForecastRow& row,const TrafficSeries& series,
                     const string& sensor,int horizon,Part part) {
    ostringstream out;
    out.imbue(locale::classic());
    out<<setprecision(17)<<horizon*5<<','<<sensor<<','<<(part==Part::Validation?"validation":"test")
       <<','<<row.originRow<<','<<row.targetRow<<','<<dp::formatTimestamp(series.times.at(row.originRow))
       <<','<<dp::formatTimestamp(series.times.at(row.targetRow));
    for(double x:row.x) out<<','<<x;
    out<<','<<row.actual;
    for(double p:row.predictions) out<<','<<p;
    for(double p:row.predictions) out<<','<<p-row.actual;
    out<<','<<row.imputedInputs<<','<<speedCondition(row.actual)<<','<<changeCondition(row.x[0],row.actual);
    return out.str();
}

} // namespace baseline
