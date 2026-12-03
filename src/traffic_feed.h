#pragma once

#include "traffic_window.h"

namespace baseline {

struct SensorEvent {
    std::string sensorId;
    SpeedObservation observation;
    bool available = false;
    dp::ObservationStatus status = dp::ObservationStatus::Unknown;
};

struct TrafficFrame {
    size_t row = 0;
    long long timestamp = 0;
    std::vector<SensorEvent> events;
};

class HistoricalFeed {
public:
    // Borrow an immutable series; it must outlive this cursor.
    explicit HistoricalFeed(const TrafficSeries& series, size_t startRow = 0);
    HistoricalFeed(TrafficSeries&&, size_t = 0) = delete;
    bool ended() const;
    size_t position() const { return row_; } // next undelivered row
    std::optional<TrafficFrame> current() const; // peek, does not deliver
    std::optional<TrafficFrame> next(); // deliver once and advance
    void reset(size_t row);
    void resetAt(long long timestamp);

private:
    const TrafficSeries& series_;
    size_t row_ = 0;
};

// Elapsed wall-clock milliseconds are supplied by the caller, never read here.
class SimulationClock {
public:
    explicit SimulationClock(long long intervalMs = 1000);
    long long intervalMs() const { return intervalMs_; }
    bool paused() const { return paused_; }
    void pause() { paused_ = true; }
    void resume() { paused_ = false; }
    void reset();
    long long elapsed(long long milliseconds); // number of steps due

private:
    long long intervalMs_;
    long long remainderMs_ = 0;
    bool paused_ = false;
};

struct SimulationStep {
    TrafficFrame frame;
    std::vector<RollingWindowResult> windows;
};

class TrafficSimulation {
public:
    explicit TrafficSimulation(const TrafficSeries& series, size_t startRow = 0);
    TrafficSimulation(TrafficSeries&&, size_t = 0) = delete;
    std::optional<SimulationStep> step();
    void reset(size_t row);
    void resetAt(long long timestamp);
    bool ended() const { return feed_.ended(); }
    size_t position() const { return feed_.position(); }

private:
    HistoricalFeed feed_;
    TrafficWindow history_;
};

std::vector<WindowForecast> forecastStep(const SimulationStep& step,
    const WindowForecaster& forecaster, int horizon, ForecastMethod method);

} // namespace baseline
