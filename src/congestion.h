#pragma once
#include "dynamic_routing.h"

namespace baseline {

enum class CongestionLevel { Heavy, Moderate, FreeFlow, Unavailable };

struct CongestionPolicy {
    double moderateAtMph = 30;
    double freeFlowAtMph = 50;
};

struct SensorCongestion {
    WindowForecast forecast; // unchanged raw model result and metadata
    CongestionLevel level = CongestionLevel::Unavailable;
    std::string reason; // classification-specific reason, if unavailable
};

struct CongestionSnapshot {
    ObservationSource source;
    ForecastMethod method;
    int horizonSteps;
    long long originTime, targetTime;
    size_t framesAccepted;
    std::optional<size_t> historicalRow;
    std::vector<SensorCongestion> sensors;
};

struct LegCongestion {
    routing::RouteLeg leg;
    CongestionLevel level;
};

struct ClassifiedRouteSnapshot {
    CongestionSnapshot traffic;
    routing::DynamicRouteSnapshot route; // unchanged route and ETA results
    std::vector<LegCongestion> bestLegs, alternativeLegs;
};

void validateCongestionPolicy(const CongestionPolicy& policy);
const char* congestionLabel(CongestionLevel level);
SensorCongestion classifyForecast(const WindowForecast& forecast,
                                  const CongestionPolicy& policy = {});
CongestionSnapshot classifySnapshot(const PredictionSnapshot& prediction,
                                    const CongestionPolicy& policy = {});
std::optional<CongestionSnapshot> classifyLatest(const PredictionSession& session,
                                                  const CongestionPolicy& policy = {});
ClassifiedRouteSnapshot classifyRouteSnapshot(const PredictionSnapshot& prediction,
    const routing::DynamicRouteSnapshot& route, const CongestionPolicy& policy = {});

} // namespace baseline
