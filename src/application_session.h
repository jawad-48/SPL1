#pragma once
#include "congestion.h"
#include <memory>

namespace baseline {

struct ApplicationConfig {
    ObservationSource source = ObservationSource::Historical;
    ForecastMethod method = ForecastMethod::Persistence;
    int horizonSteps = 3;
    std::string from = "R2", to = "R6";
    std::optional<size_t> startRow;
    std::optional<long long> startTime, intervalMs;
    CongestionPolicy congestion;
    routing::RouteConfig routing;
};

const char* sourceName(ObservationSource source);
const char* methodName(ForecastMethod method);
ApplicationConfig validateApplicationConfig(ApplicationConfig config);
ApplicationConfig parseApplicationSelection(const std::vector<std::string>& args);
std::string describeSelection(const ApplicationConfig& config);

struct ApplicationSnapshot {
    PredictionSnapshot prediction;
    ClassifiedRouteSnapshot classified;
    bool historicalEnded = false;
};

struct ApplicationUpdate {
    bool accepted = false;
    std::string reason;
    std::optional<ApplicationSnapshot> snapshot;
};

// Borrow immutable models and series from the caller; own the static distances.
class ApplicationSession {
public:
    ApplicationSession(const WindowForecaster& models, const TrafficSeries& series,
                       std::vector<routing::DistanceRecord> distances, ApplicationConfig config);
    ApplicationSession(WindowForecaster&&, const TrafficSeries&, std::vector<routing::DistanceRecord>, ApplicationConfig) = delete;
    ApplicationSession(const WindowForecaster&, TrafficSeries&&, std::vector<routing::DistanceRecord>, ApplicationConfig) = delete;

    const ApplicationConfig& config() const { return config_; }
    const std::optional<ApplicationSnapshot>& latest() const { return latest_; }
    SessionState state() const { return prediction_->state(); }
    bool modelsReady() const { return models_.prepared(); }
    size_t framesAccepted() const { return prediction_->framesAccepted(); }
    void configure(ApplicationConfig config);
    void reset();
    void pause() { prediction_->pause(); }
    void resume() { prediction_->resume(); }
    std::optional<ApplicationSnapshot> advance();
    std::vector<ApplicationSnapshot> advanceElapsed(long long milliseconds);
    ApplicationUpdate submitText(const std::string& timestamp, const std::string& line);
private:
    const WindowForecaster& models_;
    const TrafficSeries& series_;
    std::vector<routing::DistanceRecord> distances_;
    ApplicationConfig config_;
    size_t initialRow_ = 0;
    std::unique_ptr<PredictionSession> prediction_;
    std::unique_ptr<routing::DynamicRouter> router_;
    std::optional<ApplicationSnapshot> latest_;
    ApplicationSnapshot publish(PredictionSnapshot prediction);
};

} // namespace baseline
