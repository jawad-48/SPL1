#include "route_planner.h"

#include <stdexcept>

using namespace std;

namespace routing {

RouteResult planRouteFromSnapshot(const ForecastSnapshot& snapshot, const vector<DistanceRecord>& distances,
                                  const string& source, const string& destination, const RouteConfig& config) {
    const SensorForecast* from = snapshot.find(source);
    if (from == nullptr) throw invalid_argument("unknown source sensor '" + source + "'");
    if (snapshot.find(destination) == nullptr) throw invalid_argument("unknown destination sensor '" + destination + "'");
    if (!from->available) throw runtime_error("source sensor " + source + " has no forecast: " + from->reason);

    const TravelTimeGraph tt = buildTravelTimeGraph(distances, snapshot, config.minSpeedMph);
    const spl1::PathResult found = tt.graph.shortestPath(source, destination);

    RouteResult result;
    result.originRow = snapshot.originRow;
    result.originTime = snapshot.originTime;
    result.targetTime = snapshot.targetTime;
    result.horizonSteps = snapshot.horizonSteps;
    result.unavailableSensors = tt.unavailableSensors;
    result.reachable = found.reachable;
    if (!found.reachable) return result;                         // etaMinutes stays +infinity, path and legs stay empty

    result.path = found.path;
    result.etaMinutes = found.totalCost;
    for (size_t i = 0; i + 1 < found.path.size(); ++i) {
        const RouteLeg* leg = tt.findLeg(found.path[i], found.path[i + 1]);
        if (leg == nullptr) throw logic_error("internal error: path edge " + found.path[i] + " -> " + found.path[i + 1] + " has no recorded leg");
        result.legs.push_back(*leg);
    }
    return result;
}

RouteResult planAlternativeFromSnapshot(const ForecastSnapshot& snapshot,
                                        const vector<DistanceRecord>& distances,
                                        const RouteResult& best, const RouteConfig& config) {
    RouteResult alternative;
    if (!best.reachable || best.path.size() < 2) return alternative;

    // Every different simple path must omit at least one edge of the best path.
    // Try each omission and keep the cheapest reachable candidate.
    for (size_t i = 0; i + 1 < best.path.size(); ++i) {
        vector<DistanceRecord> remaining;
        for (const DistanceRecord& road : distances) {
            if (road.from == best.path[i] && road.to == best.path[i + 1]) continue;
            remaining.push_back(road);
        }

        RouteResult candidate = planRouteFromSnapshot(snapshot, remaining,
                                  best.path.front(), best.path.back(), config);
        if (candidate.reachable && candidate.etaMinutes < alternative.etaMinutes)
            alternative = candidate;
    }
    return alternative;
}

RouteResult planRoute(const baseline::TrafficSeries& series, const SpeedForecaster& forecaster, const vector<DistanceRecord>& distances,
                      size_t originRow, const string& source, const string& destination, const RouteConfig& config) {
    const ForecastSnapshot snapshot = forecaster.predictAt(series, originRow, config.minSpeedMph);
    return planRouteFromSnapshot(snapshot, distances, source, destination, config);
}

}  // namespace routing
