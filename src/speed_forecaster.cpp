#include "speed_forecaster.h"

#include <cmath>
#include <stdexcept>
#include <utility>

using namespace std;

namespace routing {

const SensorForecast* ForecastSnapshot::find(const string& sensorId) const {
    for (const SensorForecast& sensor : sensors) {
        if (sensor.sensorId == sensorId) return &sensor;
    }
    return nullptr;
}

// A copy of the first `rows` rows of the series. Training is done on this copy, so a training step cannot reach a
// later row even by mistake.
static baseline::TrafficSeries firstRows(const baseline::TrafficSeries& series, size_t rows) {
    baseline::TrafficSeries cut;
    cut.source = series.source;
    cut.sensors = series.sensors;
    cut.ignoredColumns = series.ignoredColumns;
    cut.times.assign(series.times.begin(), series.times.begin() + static_cast<ptrdiff_t>(rows));
    cut.speeds.resize(series.speeds.size());
    for (size_t s = 0; s < series.speeds.size(); ++s)
        cut.speeds[s].assign(series.speeds[s].begin(), series.speeds[s].begin() + static_cast<ptrdiff_t>(rows));
    if (!series.status.empty()) {
        cut.status.resize(series.status.size());
        for (size_t s = 0; s < series.status.size(); ++s)
            cut.status[s].assign(series.status[s].begin(), series.status[s].begin() + static_cast<ptrdiff_t>(rows));
    }
    return cut;
}

SpeedForecaster SpeedForecaster::train(const baseline::TrafficSeries& series, const baseline::BaselineConfig& config) {
    const baseline::SplitBoundaries split = baseline::chronologicalBoundaries(series.rows(), config.trainFraction, config.validationFraction);
    return trainBefore(series, config, split.trainEnd);
}

SpeedForecaster SpeedForecaster::trainBefore(const baseline::TrafficSeries& series, const baseline::BaselineConfig& config, size_t trainEndRow) {
    if (trainEndRow < 1 || trainEndRow > series.rows())
        throw invalid_argument(dp::fmt("trainEndRow must be between 1 and the number of rows (%zu), got %zu", series.rows(), trainEndRow));
    if (series.sensors != dp::SELECTED_SENSORS)
        throw invalid_argument("the series must contain exactly the six selected sensors, in the approved order");

    const baseline::TrafficSeries visible = firstRows(series, trainEndRow);     // nothing at or after trainEndRow exists below this line
    SpeedForecaster f;
    f.features_ = config.features;
    f.trainEndRow_ = trainEndRow;
    f.sensors_ = series.sensors;
    f.models_.reserve(visible.sensors.size());
    f.trainSamples_.reserve(visible.sensors.size());
    baseline::GdOptions options = config.gd;
    options.checkOls = false;
    for (size_t s = 0; s < visible.sensors.size(); ++s) {
        const baseline::SampleSet set = baseline::buildSamples(visible, s, config.features);
        baseline::LinearModel model;
        size_t used = 0;
        try {
            baseline::fitOnTargetsBefore(model, set, trainEndRow, options, used);
        } catch (const invalid_argument& e) {
            throw runtime_error("sensor " + visible.sensors[s] + ": cannot train, " + e.what() + dp::fmt(" (%zu training samples)", used));
        }
        f.models_.push_back(move(model));
        f.trainSamples_.push_back(used);
    }
    return f;
}

ForecastSnapshot SpeedForecaster::predictAt(const baseline::TrafficSeries& series, size_t originRow, double minSpeedMph) const {
    if (series.sensors != sensors_)
        throw invalid_argument("the series must contain exactly the six selected sensors, in the approved order");
    if (originRow >= series.rows())
        throw invalid_argument(dp::fmt("origin row %zu is outside the series (%zu rows)", originRow, series.rows()));
    if (originRow < earliestOriginRow())
        throw invalid_argument(dp::fmt("origin row %zu is before row %zu: the models were trained on rows 0..%zu, so a forecast from an earlier "
                                            "origin would use data from its future", originRow, earliestOriginRow(), trainEndRow_ - 1));
    if (!(minSpeedMph >= 0.0) || !isfinite(minSpeedMph))
        throw invalid_argument("minSpeedMph must be finite and >= 0");

    const size_t lags = static_cast<size_t>(features_.lags);
    ForecastSnapshot snapshot;
    snapshot.originRow = originRow;
    snapshot.originTime = series.times[originRow];
    snapshot.horizonSteps = features_.horizonSteps;
    snapshot.targetTime = snapshot.originTime + static_cast<long long>(features_.horizonSteps) * dp::STEP_SECONDS;

    for (size_t s = 0; s < sensors_.size(); ++s) {
        SensorForecast f;
        f.sensorId = sensors_[s];

        vector<double> x;
        f.reason = baseline::extractWindow(series, s, originRow, lags, x);
        // Missing history makes only this sensor unavailable.
        if (!f.reason.empty()) {
            snapshot.sensors.push_back(f);
            continue;
        }

        const double prediction = models_[s].predict(x);
        if (!isfinite(prediction) || prediction <= 0 || prediction < minSpeedMph) {
            string reason = " (must be finite and positive)";
            if (minSpeedMph > 0 && isfinite(prediction) && prediction > 0)
                reason = dp::fmt(" (below the %.6g mph floor)", minSpeedMph);
            throw runtime_error("sensor " + f.sensorId + ": rejected predicted speed " +
                                dp::fmt("%.6g", prediction) + " mph at origin " +
                                dp::formatTimestamp(snapshot.originTime) + reason);
        }
        f.available = true;
        f.speedMph = prediction;
        snapshot.sensors.push_back(f);
    }
    return snapshot;
}

}  // namespace routing
