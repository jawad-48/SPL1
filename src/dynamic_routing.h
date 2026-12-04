#pragma once
#include "prediction_session.h"
#include "route_planner.h"

namespace routing {

// Sentinel used only in the legacy adapter; manual frames have no dataset row.
constexpr size_t NO_HISTORICAL_ROW = std::numeric_limits<size_t>::max();
ForecastSnapshot adaptPredictionSnapshot(const baseline::PredictionSnapshot& prediction,
                                         const RouteConfig& config = RouteConfig());

struct DynamicRouteSnapshot {
    baseline::ObservationSource source;
    baseline::ForecastMethod method;
    int horizonSteps;
    long long originTime, targetTime;
    size_t framesAccepted;
    std::optional<size_t> historicalRow;
    std::string from, to;
    ForecastSnapshot routingForecast;
    RouteResult best, alternative;
    std::optional<double> directEtaMinutes;
    std::string reason, alternativeReason;
};

struct DynamicRouteUpdate {
    bool accepted = false;
    std::string reason;
    std::optional<DynamicRouteSnapshot> snapshot;
};

class DynamicRouter {
public:
    DynamicRouter(std::vector<DistanceRecord> distances, const std::string& from,
                  const std::string& to, RouteConfig config = RouteConfig());
    DynamicRouteUpdate update(const baseline::PredictionSnapshot& prediction);
    const std::optional<DynamicRouteSnapshot>& latest() const { return latest_; }
    void reset() { latest_.reset(); }
private:
    std::vector<DistanceRecord> distances_;
    std::string from_, to_;
    RouteConfig config_;
    std::optional<DynamicRouteSnapshot> latest_;
};

} // namespace routing
