#include "traffic_window.h"
#include <cmath>
#include <limits>

using namespace std;

namespace baseline {

TrafficWindow::TrafficWindow() : histories_(dp::SELECTED_SENSORS.size()) {}

size_t TrafficWindow::sensorIndex(const string& sensorId) const {
    for(size_t s=0;s<dp::SELECTED_SENSORS.size();++s)
        if(dp::SELECTED_SENSORS[s]==sensorId) return s;
    return histories_.size();
}

InsertionResult TrafficWindow::insert(const string& sensorId, const SpeedObservation& observation) {
    const size_t s=sensorIndex(sensorId);
    if(s==histories_.size()) return {false,false,"unknown sensor"};
    auto& history=histories_[s];
    const long long time=observation.timestamp;
    // Keep timestamp arithmetic compatible with both Task 20 horizons.
    if(time<numeric_limits<long long>::min()+5*dp::STEP_SECONDS ||
       time>numeric_limits<long long>::max()-6*dp::STEP_SECONDS)
        return {false,false,"timestamp outside supported range"};
    if(history.latestTimestamp && time<=*history.latestTimestamp)
        return {false,false,"duplicate or out-of-order timestamp"};

    bool gap=history.latestTimestamp && time!=*history.latestTimestamp+dp::STEP_SECONDS;
    history.latestTimestamp=time;
    if(gap) {
        history.observations.clear();
        history.interruption="timestamp gap";
    }
    if(!isfinite(observation.speedMph) || observation.speedMph<=0) {
        history.observations.clear();
        history.interruption="missing or invalid speed";
        return {true,false,history.interruption};
    }
    if(history.observations.size()==6)
        history.observations.erase(history.observations.begin());
    history.observations.push_back(observation);
    if(history.observations.size()==6) history.interruption.clear();
    return {true,true,gap?"timestamp gap; restarted window":""};
}

RollingWindowResult TrafficWindow::get(const string& sensorId, long long origin) const {
    RollingWindowResult result;
    result.window.sensorId=sensorId;
    const size_t s=sensorIndex(sensorId);
    if(s==histories_.size()) {
        result.state=WindowState::Unavailable;
        result.reason="unknown sensor";
        return result;
    }
    const auto& history=histories_[s];
    result.count=history.observations.size();
    result.latestTimestamp=history.latestTimestamp;
    if(!history.latestTimestamp) {
        result.reason="no observations";
        return result;
    }
    if(*history.latestTimestamp!=origin) {
        result.state=WindowState::Unavailable;
        result.reason=*history.latestTimestamp<origin?"stale sensor":"requested origin precedes latest observation";
        return result;
    }
    if(!history.interruption.empty()) {
        result.state=WindowState::Unavailable;
        result.reason=history.interruption+"; need six consecutive valid readings";
        return result;
    }
    if(result.count<6) {
        result.state=WindowState::WarmingUp;
        result.reason="need six consecutive valid readings";
        return result;
    }
    result.state=WindowState::Ready;
    result.window.observations=history.observations;
    return result;
}

vector<RollingWindowResult> TrafficWindow::getAll(long long origin) const {
    vector<RollingWindowResult> results;
    for(const auto& id:dp::SELECTED_SENSORS) results.push_back(get(id,origin));
    return results;
}

bool TrafficWindow::reset(const string& sensorId) {
    const size_t s=sensorIndex(sensorId);
    if(s==histories_.size()) return false;
    histories_[s]=SensorHistory{};
    return true;
}

void TrafficWindow::resetAll() {
    for(auto& history:histories_) history=SensorHistory{};
}

} // namespace baseline
