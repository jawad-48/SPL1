#include "dynamic_routing.h"
#include <cmath>
#include <set>

using namespace std;
using namespace baseline;

namespace routing {

static void validateConfig(const RouteConfig& config) {
    if(!isfinite(config.minSpeedMph) || config.minSpeedMph<0)
        throw invalid_argument("routing speed floor must be finite and nonnegative");
}

ForecastSnapshot adaptPredictionSnapshot(const PredictionSnapshot& p,const RouteConfig& config) {
    validateConfig(config);
    if(p.source!=ObservationSource::Historical && p.source!=ObservationSource::Manual)
        throw invalid_argument("unknown observation source");
    if(p.method!=ForecastMethod::Persistence && p.method!=ForecastMethod::LinearRegression &&
       p.method!=ForecastMethod::NeuralNetwork)
        throw invalid_argument("unknown forecast method");
    if(p.horizonSteps!=3 && p.horizonSteps!=6) throw invalid_argument("unsupported horizon");
    if(p.originTime>numeric_limits<long long>::max()-p.horizonSteps*dp::STEP_SECONDS ||
       p.originTime<numeric_limits<long long>::min()+5*dp::STEP_SECONDS ||
       p.originTime%dp::STEP_SECONDS!=0 ||
       p.targetTime!=p.originTime+p.horizonSteps*dp::STEP_SECONDS ||
       p.step.frame.timestamp!=p.originTime || p.framesAccepted==0)
        throw invalid_argument("inconsistent snapshot time or sequence");
    if(p.source==ObservationSource::Manual && p.step.frame.row!=p.framesAccepted-1)
        throw invalid_argument("inconsistent manual sequence");
    if(p.source==ObservationSource::Historical &&
       (p.step.frame.row==NO_HISTORICAL_ROW || p.step.frame.row<p.framesAccepted-1))
        throw invalid_argument("inconsistent historical row");
    if(p.predictions.size()!=dp::SELECTED_SENSORS.size())
        throw invalid_argument("six sensor predictions required");

    ForecastSnapshot out;
    out.originRow=p.source==ObservationSource::Historical?p.step.frame.row:NO_HISTORICAL_ROW;
    out.originTime=p.originTime; out.targetTime=p.targetTime; out.horizonSteps=p.horizonSteps;
    out.sensors.resize(dp::SELECTED_SENSORS.size());
    for(const auto& f:p.predictions) {
        auto it=find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),f.sensorId);
        if(it==dp::SELECTED_SENSORS.end()) throw invalid_argument("unknown sensor prediction");
        auto& s=out.sensors[it-dp::SELECTED_SENSORS.begin()];
        if(!s.sensorId.empty()) throw invalid_argument("duplicate sensor prediction");
        if(f.method!=p.method || f.horizonSteps!=p.horizonSteps ||
           f.originTime!=p.originTime || f.targetTime!=p.targetTime)
            throw invalid_argument("inconsistent sensor forecast metadata");
        s={f.sensorId,f.available,f.speedMph,f.reason};
        if(!s.available) {
            if(s.reason.empty()) s.reason="forecast unavailable";
        } else if(!isfinite(s.speedMph) || s.speedMph<=0) {
            s.available=false; s.reason="forecast speed unsuitable for routing (must be finite and positive)";
        } else if(s.speedMph<config.minSpeedMph) {
            s.available=false; s.reason="forecast speed below routing floor";
        }
    }
    return out;
}

DynamicRouter::DynamicRouter(vector<DistanceRecord> distances,const string& from,
                             const string& to,RouteConfig config)
    : distances_(move(distances)),from_(normalizeManualSensor(from)),
      to_(normalizeManualSensor(to)),config_(config) {
    validateConfig(config_);
    if(from_.empty() || to_.empty()) throw invalid_argument("unknown routing endpoint");
    if(distances_.empty()) throw invalid_argument("empty distance table");
    set<pair<string,string>> seen;
    for(const auto& d:distances_) {
        if(find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),d.from)==dp::SELECTED_SENSORS.end() ||
           find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),d.to)==dp::SELECTED_SENSORS.end() ||
           d.from==d.to || !isfinite(d.distanceM) || d.distanceM<=0 ||
           !seen.insert({d.from,d.to}).second)
            throw invalid_argument("invalid directed distance record");
    }
}

static RouteResult unavailableResult(const ForecastSnapshot& f) {
    RouteResult r;
    r.originRow=f.originRow; r.originTime=f.originTime;
    r.targetTime=f.targetTime; r.horizonSteps=f.horizonSteps;
    for(const auto& s:f.sensors) if(!s.available)
        r.unavailableSensors.push_back({s.sensorId,s.reason});
    return r;
}

DynamicRouteUpdate DynamicRouter::update(const PredictionSnapshot& p) {
    try {
        auto f=adaptPredictionSnapshot(p,config_);
        if(latest_) {
            const auto& old=*latest_;
            if(p.source!=old.source || p.method!=old.method || p.horizonSteps!=old.horizonSteps ||
               p.framesAccepted<=old.framesAccepted || p.originTime<=old.originTime ||
               (old.historicalRow && p.step.frame.row<=*old.historicalRow))
                return {false,"stale or incompatible session snapshot; reset before changing sessions",nullopt};
        }
        // Check representability for every outgoing weight before planning.
        // An extreme speed that cannot price a leg disables that sensor, not the other sensors.
        for(auto& s:f.sensors) if(s.available) {
            for(const auto& d:distances_) if(d.from==s.sensorId) {
                try { (void)travelTimeMinutes(d.distanceM,s.speedMph,config_.minSpeedMph); }
                catch(const invalid_argument&) {
                    s.available=false; s.reason="forecast cannot produce finite positive travel times";
                    break;
                }
            }
        }
        DynamicRouteSnapshot result{p.source,p.method,p.horizonSteps,p.originTime,p.targetTime,
            p.framesAccepted,p.source==ObservationSource::Historical?optional<size_t>(p.step.frame.row):nullopt,
            from_,to_,move(f),{},{},nullopt,"",""};
        const auto& adapted=result.routingForecast;
        result.best=unavailableResult(adapted);
        result.alternative=result.best;
        const auto* start=adapted.find(from_);
        if(!start->available) result.reason="source unavailable: "+start->reason;
        else {
            for(const auto& d:distances_) if(d.from==from_ && d.to==to_)
                result.directEtaMinutes=travelTimeMinutes(d.distanceM,start->speedMph,config_.minSpeedMph);
            if(from_==to_) result.directEtaMinutes=0.0;
            result.best=planRouteFromSnapshot(adapted,distances_,from_,to_,config_);
            if(!result.best.reachable) result.reason="no reachable waypoint route";
            else {
                auto alt=planAlternativeFromSnapshot(adapted,distances_,result.best,config_);
                if(alt.reachable) result.alternative=move(alt);
            }
        }
        if(!result.alternative.reachable) result.alternativeReason="no distinct reachable waypoint alternative";
        latest_=move(result);
        return {true,"",latest_};
    } catch(const invalid_argument& e) {
        return {false,e.what(),nullopt};
    }
}

} // namespace routing
