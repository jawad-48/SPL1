#include "manual_traffic_input.h"
#include <cctype>

using namespace std;

namespace baseline {

string normalizeManualSensor(const string& text) {
    string id=dp::trim(text);
    if(id.size()==2 && (id[0]=='R' || id[0]=='r') && id[1]>='1' && id[1]<='6')
        return dp::SELECTED_SENSORS[id[1]-'1'];
    for(const auto& sensor:dp::SELECTED_SENSORS)
        if(id==sensor) return sensor;
    return "";
}

bool parseManualSpeed(const string& text, optional<double>& speed) {
    const string token=dp::trim(text);
    if(token=="X" || token=="x" || token=="missing") {
        speed=nullopt;
        return true;
    }
    // Decimal notation, with optional sign/exponent; no hex, NaN or infinity.
    size_t i=0;
    if(i<token.size() && (token[i]=='+' || token[i]=='-')) ++i;
    size_t digits=0;
    while(i<token.size() && isdigit(static_cast<unsigned char>(token[i]))) {++i; ++digits;}
    if(i<token.size() && token[i]=='.') {
        ++i;
        while(i<token.size() && isdigit(static_cast<unsigned char>(token[i]))) {++i; ++digits;}
    }
    if(digits==0) return false;
    if(i<token.size() && (token[i]=='e' || token[i]=='E')) {
        ++i;
        if(i<token.size() && (token[i]=='+' || token[i]=='-')) ++i;
        size_t start=i;
        while(i<token.size() && isdigit(static_cast<unsigned char>(token[i]))) ++i;
        if(i==start) return false;
    }
    if(i!=token.size()) return false;
    double value=dp::parseNumber(token);
    if(!isfinite(value) || value<=0) return false;
    speed=value;
    return true;
}

bool parseManualFrame(const string& line, vector<ManualReading>& readings,string& reason) {
    istringstream input(line);
    vector<ManualReading> parsed;
    string token;
    while(input>>token) {
        auto eq=token.find('=');
        if(eq==string::npos || eq==0 || eq+1==token.size()) {
            reason="use sensor=speed or sensor=X";
            return false;
        }
        optional<double> speed;
        if(!parseManualSpeed(token.substr(eq+1),speed)) {
            reason="invalid speed for "+token.substr(0,eq);
            return false;
        }
        parsed.push_back({token.substr(0,eq),speed});
    }
    if(parsed.size()!=dp::SELECTED_SENSORS.size()) {
        reason="exactly six sensor entries required";
        return false;
    }
    readings=move(parsed);
    reason.clear();
    return true;
}

ManualInputResult ManualTrafficInput::submit(long long timestamp,const vector<ManualReading>& readings) {
    // Keep timestamps and forecast targets within the supported civil format.
    const long long first=dp::daysFromCivil(1,1,1)*86400;
    const long long last=dp::daysFromCivil(10000,1,1)*86400-1-1800;
    if(timestamp<first || timestamp>last || timestamp%dp::STEP_SECONDS!=0)
        return {false,"timestamp must be on a five-minute grid within supported dates",nullopt};
    if(latest_ && timestamp<=*latest_)
        return {false,"duplicate or out-of-order timestamp",nullopt};
    if(latest_ && timestamp!=*latest_+dp::STEP_SECONDS)
        return {false,"timestamp gap; enter next five-minute frame or reset",nullopt};
    if(readings.size()!=dp::SELECTED_SENSORS.size())
        return {false,"exactly six sensor entries required",nullopt};

    TrafficFrame frame{frames_,timestamp,{}};
    frame.events.resize(dp::SELECTED_SENSORS.size());
    for(const auto& reading:readings) {
        string id=normalizeManualSensor(reading.sensor);
        if(id.empty()) return {false,"unknown sensor: "+reading.sensor,nullopt};
        size_t s=find(dp::SELECTED_SENSORS.begin(),dp::SELECTED_SENSORS.end(),id)-dp::SELECTED_SENSORS.begin();
        if(!frame.events[s].sensorId.empty())
            return {false,"duplicate sensor: "+id,nullopt};
        if(reading.speedMph && (!isfinite(*reading.speedMph) || *reading.speedMph<=0))
            return {false,"invalid speed for "+id,nullopt};
        frame.events[s]={id,{timestamp,reading.speedMph.value_or(dp::NAN_VALUE)},
            reading.speedMph.has_value(),reading.speedMph?dp::ObservationStatus::Unknown:dp::ObservationStatus::Missing};
    }
    // Stage all updates in a bounded copy, commit only after every insertion succeeds.
    TrafficWindow staged=history_;
    for(const auto& event:frame.events) {
        auto result=staged.insert(event.sensorId,event.observation);
        if(!result.accepted || result.usable!=event.available)
            return {false,"rolling insertion rejected: "+event.sensorId+" "+result.reason,nullopt};
    }
    auto windows=staged.getAll(timestamp);
    history_=move(staged);
    latest_=timestamp;
    ++frames_;
    return {true,"",SimulationStep{move(frame),move(windows)}};
}

ManualInputResult ManualTrafficInput::submitText(const string& timestamp,const string& line) {
    long long time;
    if(!dp::parseTimestamp(dp::trim(timestamp),time))
        return {false,"invalid timestamp; use YYYY-MM-DD HH:MM:SS",nullopt};
    vector<ManualReading> readings;
    string reason;
    if(!parseManualFrame(line,readings,reason)) return {false,reason,nullopt};
    return submit(time,readings);
}

vector<RollingWindowResult> ManualTrafficInput::windowsAt(long long origin) const {
    return history_.getAll(origin);
}

void ManualTrafficInput::reset() {
    history_.resetAll();
    latest_.reset();
    frames_=0;
}

} // namespace baseline
