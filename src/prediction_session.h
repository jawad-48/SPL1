#pragma once
#include "manual_traffic_input.h"

namespace baseline {

enum class ObservationSource { Historical, Manual };
enum class SessionState { Empty, WarmingUp, Active, Unavailable, Ended };

struct SessionConfig {
    ForecastMethod method = ForecastMethod::Persistence;
    int horizonSteps = 3;
    long long intervalMs = 1000;
};

struct PredictionSnapshot {
    ObservationSource source = ObservationSource::Historical;
    ForecastMethod method = ForecastMethod::Persistence;
    int horizonSteps = 3;
    long long originTime = 0, targetTime = 0;
    size_t framesAccepted = 0;
    SimulationStep step;
    std::vector<WindowForecast> predictions;
};

struct SessionUpdate {
    bool accepted = false;
    std::string reason;
    std::optional<PredictionSnapshot> snapshot;
};

// Owns prepared models. No public operation can refit them.
class SessionModels {
public:
    explicit SessionModels(const TrafficSeries& fullSeries);
    const WindowForecaster& forecaster() const & { return forecaster_; }
    const WindowForecaster& forecaster() const && = delete;
private:
    WindowForecaster forecaster_;
};

class PredictionSession {
public:
    // The forecaster and (historical only) immutable series must outlive this session.
    // An unprepared forecaster is allowed only for persistence (isolated tests).
    PredictionSession(const WindowForecaster& forecaster, SessionConfig config);
    PredictionSession(const WindowForecaster& forecaster, SessionConfig config,
                      const TrafficSeries& series, size_t startRow = 0);
    PredictionSession(WindowForecaster&&, SessionConfig) = delete;
    PredictionSession(WindowForecaster&&, SessionConfig, const TrafficSeries&, size_t = 0) = delete;
    PredictionSession(const WindowForecaster&, SessionConfig, TrafficSeries&&, size_t = 0) = delete;

    ObservationSource source() const { return source_; }
    SessionConfig config() const { return config_; }
    bool modelsReady() const { return forecaster_.prepared(); }
    SessionState state() const;
    size_t framesAccepted() const { return frames_; }
    const std::optional<PredictionSnapshot>& latest() const { return latest_; }
    std::optional<PredictionSnapshot> advance();
    std::vector<PredictionSnapshot> advanceElapsed(long long milliseconds);
    void pause();
    void resume();
    bool paused() const { return clock_.paused(); }
    SessionUpdate submitText(const std::string& timestamp, const std::string& line);
    void resetManual();
    void resetHistorical(size_t row);
    void resetHistoricalAt(long long timestamp);

private:
    const WindowForecaster& forecaster_;
    SessionConfig config_;
    ObservationSource source_;
    std::optional<TrafficSimulation> historical_;
    ManualTrafficInput manual_;
    SimulationClock clock_;
    size_t frames_ = 0;
    std::optional<PredictionSnapshot> latest_;
    PredictionSnapshot publish(SimulationStep step);
    void clearSession();
    void requireHistorical() const;
};

} // namespace baseline
