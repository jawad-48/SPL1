#pragma once

#include "forecast_comparison.h"
#include <optional>

namespace baseline {

enum class ForecastMethod { Persistence, LinearRegression, NeuralNetwork };

// Oldest first; the extracted feature vector is newest first.
struct SpeedObservation {
    long long timestamp = 0;
    double speedMph = dp::NAN_VALUE;
};
struct HistoricalWindow {
    std::string sensorId;
    std::vector<SpeedObservation> observations;
};
struct WindowForecast {
    std::string sensorId;
    long long originTime = 0, targetTime = 0;
    int horizonSteps = 0;
    ForecastMethod method = ForecastMethod::Persistence;
    double speedMph = dp::NAN_VALUE;
    bool available = false;
    std::string reason;
};

class WindowForecaster {
public:
    // Prepare all twelve sensor/horizon pairs once, using the frozen protocol.
    // A failed preparation leaves the previous state unchanged.
    void prepare(const TrafficSeries& series,
                 const std::string& checkpointDirectory = "models/metr_la_v1");
    bool prepared() const { return !models_.empty(); }
    WindowForecast predict(const HistoricalWindow& window, long long origin,
                           int horizonSteps, ForecastMethod method) const;
    std::vector<WindowForecast> predictAll(const std::vector<HistoricalWindow>& windows,
                            long long origin, int horizonSteps, ForecastMethod method) const;
private:
    struct Models {
        std::string sensorId;
        int horizonSteps;
        LinearModel linear;
        FrozenNeuralModel neural;
    };
    std::vector<Models> models_;
    long long earliestOrigin_ = 0;
};

} // namespace baseline
