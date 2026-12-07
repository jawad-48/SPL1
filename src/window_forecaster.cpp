#include "window_forecaster.h"
#include <limits>

using namespace std;

namespace baseline {

// Structural compatibility with the frozen METR-LA experiment, not a
// cryptographic verification of the processed files. setup_full_data
// verifies the raw HDF5 checksum and independently validates preprocessing.
static void validateFullSeries(const TrafficSeries& series) {
    const size_t rows=34272, sensors=dp::SELECTED_SENSORS.size();
    if(series.rows()!=rows || series.sensors!=dp::SELECTED_SENSORS ||
       series.speeds.size()!=sensors || series.status.size()!=sensors)
        throw invalid_argument("full METR-LA series with provenance required");
    const long long start=dp::daysFromCivil(2012,3,1)*86400;
    for(size_t r=0;r<rows;++r)
        if(series.times[r]!=start+static_cast<long long>(r)*dp::STEP_SECONDS)
            throw invalid_argument("full METR-LA timeline must match the original 119-day five-minute grid");
    for(size_t s=0;s<sensors;++s) {
        if(series.speeds[s].size()!=rows || series.status[s].size()!=rows)
            throw invalid_argument("full METR-LA sensor dimensions invalid");
        for(size_t r=0;r<rows;++r) {
            const auto status=series.status[s][r];
            const double speed=series.speeds[s][r];
            if(status==dp::ObservationStatus::Missing && isnan(speed)) continue;
            if((status==dp::ObservationStatus::Measured || status==dp::ObservationStatus::Imputed) &&
               isfinite(speed) && speed>0) continue;
            throw invalid_argument("full METR-LA provenance must be measured, imputed or missing and agree with the speed");
        }
    }
}

void WindowForecaster::prepare(const TrafficSeries& series, const string& directory) {
    validateFullSeries(series);
    vector<Models> models;
    for(int horizon:{3,6}) {
        for(size_t s=0;s<series.sensors.size();++s) {
            const string& id=series.sensors[s];
            auto parts=partitionSamples(series,s,{6,horizon});
            auto neural=loadCheckpoint(directory+"/"+id+"_"+to_string(horizon*5)+".nn",id,horizon);
            if(parts.split.trainEnd!=23990 || parts.split.validationEnd!=29131 ||
               neural.info.trainCount!=parts.train.size() ||
               neural.info.validationCount!=parts.validation.size())
                throw runtime_error("checkpoint partition mismatch: "+id);
            Matrix X; Vector y;
            for(const auto& sample:parts.train) {
                X.push_back(sample.x);
                y.push_back(sample.y);
            }
            Standardizer scaler;
            scaler.fit(X,y);
            if(scaler.featureMean!=neural.scaler.featureMean ||
               scaler.featureStd!=neural.scaler.featureStd ||
               scaler.targetMean!=neural.scaler.targetMean ||
               scaler.targetStd!=neural.scaler.targetStd)
                throw runtime_error("checkpoint scaler mismatch: "+id);
            models.push_back({id,horizon,fitComparisonLinear(parts),move(neural)});
        }
    }
    models_=move(models);
    earliestOrigin_=series.times.at(23989);
}

WindowForecast WindowForecaster::predict(const HistoricalWindow& window, long long origin,
                                          int horizon, ForecastMethod method) const {
    WindowForecast result;
    result.sensorId=window.sensorId;
    result.originTime=origin;
    result.horizonSteps=horizon;
    result.method=method;
    if(horizon!=3 && horizon!=6) {
        result.reason="unsupported horizon";
        return result;
    }
    if(origin>numeric_limits<long long>::max()-horizon*dp::STEP_SECONDS ||
       origin<numeric_limits<long long>::min()+5*dp::STEP_SECONDS) {
        result.reason="timestamp outside supported range";
        return result;
    }
    result.targetTime=origin+horizon*dp::STEP_SECONDS;
    if(method!=ForecastMethod::Persistence && method!=ForecastMethod::LinearRegression &&
       method!=ForecastMethod::NeuralNetwork) {
        result.reason="unsupported method";
        return result;
    }
    if(find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),window.sensorId)==dp::SELECTED_SENSORS.end()) {
        result.reason="unknown sensor";
        return result;
    }
    if(window.observations.size()!=6) {
        result.reason="exactly six observations required";
        return result;
    }
    TrafficSeries history;
    history.sensors={window.sensorId};
    history.speeds.resize(1);
    for(size_t i=0;i<6;++i) {
        const auto& observation=window.observations[i];
        if(observation.timestamp!=origin-static_cast<long long>(5-i)*dp::STEP_SECONDS) {
            result.reason="window must be oldest first, five minutes apart, ending at origin";
            return result;
        }
        history.times.push_back(observation.timestamp);
        history.speeds[0].push_back(observation.speedMph);
    }
    Vector x;
    result.reason=extractWindow(history,0,5,6,x);
    if(!result.reason.empty()) return result;
    try {
        double speed=dp::NAN_VALUE;
        if(method==ForecastMethod::Persistence) speed=x[0];
        else {
            if(!prepared()) {
                result.reason="models not prepared";
                return result;
            }
            if(origin<earliestOrigin_) {
                result.reason="origin before training cutoff";
                return result;
            }
            for(const auto& model:models_) {
                if(model.sensorId!=window.sensorId || model.horizonSteps!=horizon) continue;
                speed=method==ForecastMethod::LinearRegression?
                    model.linear.predict(x):model.neural.predict(x);
                break;
            }
        }
        if(!isfinite(speed)) {
            result.reason="model prediction unavailable or non-finite";
            return result;
        }
        result.speedMph=speed;
        result.available=true;
    } catch(const exception& e) {
        result.reason=e.what();
    }
    return result;
}

vector<WindowForecast> WindowForecaster::predictAll(const vector<HistoricalWindow>& windows,
                             long long origin,int horizon,ForecastMethod method) const {
    vector<WindowForecast> results;
    for(const string& id:dp::SELECTED_SENSORS) {
        const HistoricalWindow* found=nullptr;
        size_t count=0;
        for(const auto& window:windows) {
            if(window.sensorId==id) { found=&window; ++count; }
        }
        auto result=predict(count==1?*found:HistoricalWindow{id,{}},origin,horizon,method);
        if(count==0) result.reason="sensor window missing";
        if(count>1) result.reason="duplicate sensor window";
        results.push_back(move(result));
    }
    // Unknown IDs are reported separately, never silently accepted.
    for(const auto& window:windows)
        if(find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),window.sensorId)==dp::SELECTED_SENSORS.end())
            results.push_back(predict(window,origin,horizon,method));
    return results;
}

} // namespace baseline
