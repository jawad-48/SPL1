#include "features.h"

using namespace std;

namespace baseline {

static void validateSensor(const TrafficSeries& series, size_t sensor) {
    if (sensor >= series.sensors.size() || series.speeds.size() != series.sensors.size())
        throw invalid_argument("sensor index or dimensions invalid");
    if (series.speeds[sensor].size() != series.rows())
        throw invalid_argument("speed count differs from timestamp count");
    if (!series.status.empty() && (series.status.size() != series.sensors.size() ||
        series.status[sensor].size() != series.rows()))
        throw invalid_argument("provenance dimensions invalid");
}

static bool regularGrid(const TrafficSeries& series, size_t first, size_t last) {
    for (size_t i = first + 1; i <= last; ++i)
        if (series.times[i] - series.times[i - 1] != dp::STEP_SECONDS) return false;
    return true;
}

static bool validSpeed(double v) { return isfinite(v) && v > 0; }

string extractWindow(const TrafficSeries& series, size_t sensor, size_t origin,
                     size_t lags, vector<double>& x) {
    validateSensor(series, sensor);
    if (lags == 0 || origin >= series.rows()) throw invalid_argument("invalid window");
    x.clear();
    if (origin + 1 < lags) return "fewer than " + to_string(lags) + " readings of history";
    if (!regularGrid(series, origin + 1 - lags, origin))
        return "the last " + to_string(lags) + " readings are not exactly 5 minutes apart";
    x.reserve(lags);
    for (size_t k = 0; k < lags; ++k) {
        double v = series.speeds[sensor][origin - k];
        if (!validSpeed(v)) {
            x.clear();
            return "a reading in the last " + to_string(lags) + " is missing (" +
                   dp::formatTimestamp(series.times[origin - k]) + ")";
        }
        x.push_back(v);
    }
    return "";
}

SampleSet buildSamples(const TrafficSeries& series, size_t sensorIndex, const FeatureConfig& config) {
    if (config.lags < 1 || config.horizonSteps < 1) throw invalid_argument("lags and horizon must be positive");
    validateSensor(series, sensorIndex);
    size_t lags = config.lags, horizon = config.horizonSteps, n = series.rows();
    SampleSet out;
    if (lags > n || horizon > n - lags) return out;
    out.samples.reserve(n - lags - horizon + 1);
    for (size_t t = lags - 1; t < n - horizon; ++t) {
        ++out.candidates;
        size_t target = t + horizon;
        if (!regularGrid(series, t + 1 - lags, target)) {
            ++out.droppedIrregular;
            continue;
        }
        Sample sample;
        sample.originRow = t;
        sample.targetRow = target;
        sample.y = series.speeds[sensorIndex][target];
        if (!validSpeed(sample.y) || !extractWindow(series, sensorIndex, t, lags, sample.x).empty()) {
            ++out.droppedMissing;
            continue;
        }
        sample.lastObserved = sample.x[0];
        out.samples.push_back(move(sample));
    }
    return out;
}

}  // namespace baseline
