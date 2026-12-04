#include "congestion.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

using namespace std;

namespace baseline {

void validateCongestionPolicy(const CongestionPolicy& p) {
    if(!isfinite(p.moderateAtMph) || !isfinite(p.freeFlowAtMph) ||
       p.moderateAtMph<=0 || p.freeFlowAtMph<=p.moderateAtMph)
        throw invalid_argument("congestion thresholds must be finite, positive and strictly increasing");
}

const char* congestionLabel(CongestionLevel level) {
    switch(level) {
        case CongestionLevel::Heavy: return "heavy";
        case CongestionLevel::Moderate: return "moderate";
        case CongestionLevel::FreeFlow: return "free-flowing";
        case CongestionLevel::Unavailable: return "unavailable";
    }
    throw invalid_argument("unknown congestion level");
}

SensorCongestion classifyForecast(const WindowForecast& f,const CongestionPolicy& p) {
    validateCongestionPolicy(p);
    SensorCongestion result{f,CongestionLevel::Unavailable,""};
    if(!f.available) result.reason=f.reason.empty()?"forecast unavailable":f.reason;
    else if(!isfinite(f.speedMph) || f.speedMph<=0)
        result.reason="forecast speed must be finite and positive for classification";
    else if(f.speedMph<p.moderateAtMph) result.level=CongestionLevel::Heavy;
    else if(f.speedMph<p.freeFlowAtMph) result.level=CongestionLevel::Moderate;
    else result.level=CongestionLevel::FreeFlow;
    return result;
}

CongestionSnapshot classifySnapshot(const PredictionSnapshot& p,const CongestionPolicy& policy) {
    validateCongestionPolicy(policy);
    // Reuse the existing metadata and canonical ID validation. Do not use
    // the adapter's routing-specific availability or speed-floor policy.
    const auto canonical=routing::adaptPredictionSnapshot(p);
    CongestionSnapshot result{p.source,p.method,p.horizonSteps,p.originTime,p.targetTime,
        p.framesAccepted,p.source==ObservationSource::Historical?optional<size_t>(p.step.frame.row):nullopt,{}};
    for(const auto& s:canonical.sensors) {
        auto it=find_if(p.predictions.begin(),p.predictions.end(),
                        [&](const WindowForecast& f){return f.sensorId==s.sensorId;});
        result.sensors.push_back(classifyForecast(*it,policy));
    }
    return result;
}

optional<CongestionSnapshot> classifyLatest(const PredictionSession& session,const CongestionPolicy& policy) {
    validateCongestionPolicy(policy);
    if(!session.latest()) return nullopt;
    return classifySnapshot(*session.latest(),policy);
}

static bool sameSpeed(double a,double b) { return a==b || (isnan(a)&&isnan(b)); }

static vector<LegCongestion> labelLegs(const routing::RouteResult& route,
                                      const CongestionSnapshot& traffic) {
    if(!route.reachable && !route.legs.empty()) throw invalid_argument("unreachable route contains legs");
    vector<LegCongestion> out;
    for(const auto& leg:route.legs) {
        auto it=find_if(traffic.sensors.begin(),traffic.sensors.end(),
                        [&](const SensorCongestion& s){return s.forecast.sensorId==leg.from;});
        if(it==traffic.sensors.end() || it->level==CongestionLevel::Unavailable ||
           !sameSpeed(it->forecast.speedMph,leg.speedMph))
            throw invalid_argument("route leg does not match upstream forecast");
        out.push_back({leg,it->level});
    }
    return out;
}

ClassifiedRouteSnapshot classifyRouteSnapshot(const PredictionSnapshot& p,
    const routing::DynamicRouteSnapshot& route,const CongestionPolicy& policy) {
    auto traffic=classifySnapshot(p,policy);
    if(route.source!=traffic.source || route.method!=traffic.method ||
       route.horizonSteps!=traffic.horizonSteps || route.originTime!=traffic.originTime ||
       route.targetTime!=traffic.targetTime || route.framesAccepted!=traffic.framesAccepted ||
       route.historicalRow!=traffic.historicalRow ||
       route.routingForecast.originTime!=traffic.originTime ||
       route.routingForecast.targetTime!=traffic.targetTime ||
       route.routingForecast.horizonSteps!=traffic.horizonSteps ||
       route.routingForecast.originRow!=traffic.historicalRow.value_or(routing::NO_HISTORICAL_ROW) ||
       route.routingForecast.sensors.size()!=traffic.sensors.size())
        throw invalid_argument("route and forecast snapshots do not match");
    for(size_t i=0;i<traffic.sensors.size();++i) {
        const auto& f=traffic.sensors[i].forecast;
        const auto& r=route.routingForecast.sensors[i];
        if(r.sensorId!=f.sensorId || !sameSpeed(r.speedMph,f.speedMph) ||
           (r.available && !f.available))
            throw invalid_argument("route sensor differs from source forecast");
    }
    for(const auto* r:{&route.best,&route.alternative})
        if(r->originTime!=traffic.originTime || r->targetTime!=traffic.targetTime ||
           r->horizonSteps!=traffic.horizonSteps || r->originRow!=route.routingForecast.originRow)
            throw invalid_argument("route result metadata does not match forecast");
    auto best=labelLegs(route.best,traffic);
    auto alternative=labelLegs(route.alternative,traffic);
    return {move(traffic),route,move(best),move(alternative)};
}

} // namespace baseline
