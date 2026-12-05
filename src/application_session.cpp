#include "application_session.h"
#include <charconv>

using namespace std;

namespace baseline {

const char* sourceName(ObservationSource source) {
    if(source==ObservationSource::Historical) return "historical";
    if(source==ObservationSource::Manual) return "manual";
    throw invalid_argument("unknown input mode");
}
const char* methodName(ForecastMethod method) {
    if(method==ForecastMethod::Persistence) return "persistence";
    if(method==ForecastMethod::LinearRegression) return "lr";
    if(method==ForecastMethod::NeuralNetwork) return "nn";
    throw invalid_argument("unknown model");
}

ApplicationConfig validateApplicationConfig(ApplicationConfig c) {
    (void)sourceName(c.source);
    (void)methodName(c.method);
    if(c.horizonSteps!=3 && c.horizonSteps!=6)
        throw invalid_argument("horizon must be 15 or 30 minutes");
    c.from=normalizeManualSensor(c.from);
    c.to=normalizeManualSensor(c.to);
    if(c.from.empty() || c.to.empty()) throw invalid_argument("unknown routing endpoint");
    if(c.startRow && c.startTime) throw invalid_argument("choose row or timestamp, not both");
    if(c.source==ObservationSource::Manual && (c.startRow || c.startTime || c.intervalMs))
        throw invalid_argument("historical options are not permitted in manual mode");
    if(c.startTime && (*c.startTime%dp::STEP_SECONDS!=0 ||
       *c.startTime<dp::daysFromCivil(1,1,1)*86400 ||
       *c.startTime>=dp::daysFromCivil(10000,1,1)*86400))
        throw invalid_argument("historical start must be on five-minute grid within supported dates");
    if(c.intervalMs && *c.intervalMs<=0) throw invalid_argument("playback interval must be positive");
    validateCongestionPolicy(c.congestion);
    if(!isfinite(c.routing.minSpeedMph) || c.routing.minSpeedMph<0)
        throw invalid_argument("routing speed floor must be finite and nonnegative");
    return c;
}

static long long parseInteger(const string& text) {
    long long value=0;
    auto r=from_chars(text.data(),text.data()+text.size(),value);
    if(r.ec!=errc() || r.ptr!=text.data()+text.size() || value<0)
        throw invalid_argument("expected nonnegative integer: "+text);
    return value;
}

ApplicationConfig parseApplicationSelection(const vector<string>& args) {
    ApplicationConfig c;
    set<string> seen;
    for(size_t i=0;i<args.size();i+=2) {
        const string& key=args[i];
        if(!seen.insert(key).second) throw invalid_argument("repeated option: "+key);
        if(i+1>=args.size() || args[i+1].rfind("--",0)==0)
            throw invalid_argument("missing value: "+key);
        const string& v=args[i+1];
        if(key=="--mode") {
            if(v=="historical") c.source=ObservationSource::Historical;
            else if(v=="manual") c.source=ObservationSource::Manual;
            else throw invalid_argument("unknown input mode: "+v);
        } else if(key=="--model") {
            if(v=="persistence") c.method=ForecastMethod::Persistence;
            else if(v=="lr") c.method=ForecastMethod::LinearRegression;
            else if(v=="nn") c.method=ForecastMethod::NeuralNetwork;
            else throw invalid_argument("unknown model: "+v);
        } else if(key=="--horizon") {
            if(v=="15") c.horizonSteps=3;
            else if(v=="30") c.horizonSteps=6;
            else throw invalid_argument("horizon must be 15 or 30 minutes");
        } else if(key=="--from") c.from=v;
        else if(key=="--to") c.to=v;
        else if(key=="--row") {
            const auto row=parseInteger(v);
            if(static_cast<unsigned long long>(row)>numeric_limits<size_t>::max())
                throw invalid_argument("row too large");
            c.startRow=static_cast<size_t>(row);
        } else if(key=="--time") {
            long long timestamp=0;
            if(!dp::parseTimestamp(v,timestamp)) throw invalid_argument("invalid historical timestamp");
            c.startTime=timestamp;
        } else if(key=="--interval-ms") c.intervalMs=parseInteger(v);
        else if(key=="--moderate-at") c.congestion.moderateAtMph=dp::parseNumber(v);
        else if(key=="--free-flow-at") c.congestion.freeFlowAtMph=dp::parseNumber(v);
        else if(key=="--speed-floor") c.routing.minSpeedMph=dp::parseNumber(v);
        else throw invalid_argument("unknown option: "+key);
    }
    for(const string key:{"--mode","--model","--horizon","--from","--to"})
        if(!seen.count(key)) throw invalid_argument("required option: "+key);
    return validateApplicationConfig(c);
}

string describeSelection(const ApplicationConfig& input) {
    const auto c=validateApplicationConfig(input);
    ostringstream out;
    out<<"mode="<<sourceName(c.source)<<" model="<<methodName(c.method)
        <<" horizon="<<c.horizonSteps*5<<" from="<<c.from<<" to="<<c.to;
    if(c.source==ObservationSource::Historical) {
        if(c.startTime) out<<" time="<<dp::formatTimestamp(*c.startTime);
        else out<<" row="<<c.startRow.value_or(0);
        out<<" interval_ms="<<c.intervalMs.value_or(1000);
    }
    out<<" moderate_at="<<c.congestion.moderateAtMph
        <<" free_flow_at="<<c.congestion.freeFlowAtMph<<" speed_floor="<<c.routing.minSpeedMph;
    return out.str();
}

ApplicationSession::ApplicationSession(const WindowForecaster& models,const TrafficSeries& series,
    vector<routing::DistanceRecord> distances,ApplicationConfig config)
    : models_(models),series_(series),distances_(move(distances)) {
    configure(move(config));
}

void ApplicationSession::configure(ApplicationConfig input) {
    auto c=validateApplicationConfig(move(input));
    size_t row=c.startRow.value_or(0);
    SessionConfig session{c.method,c.horizonSteps,c.intervalMs.value_or(1000)};
    unique_ptr<PredictionSession> next;
    if(c.source==ObservationSource::Historical) {
        // The routing snapshot requires absolute grid alignment and civil
        // timestamps, not merely the feed's relative five-minute spacing.
        const long long first=dp::daysFromCivil(1,1,1)*86400;
        const long long last=dp::daysFromCivil(10000,1,1)*86400-1-1800;
        if(!series_.times.empty() &&
           (series_.times.front()%dp::STEP_SECONDS!=0 ||
            series_.times.front()<first || series_.times.back()>last))
            throw invalid_argument("historical application data must use supported five-minute grid timestamps");
        if(c.startTime) {
            auto it=lower_bound(series_.times.begin(),series_.times.end(),*c.startTime);
            if(it==series_.times.end() || *it!=*c.startTime)
                throw out_of_range("historical timestamp not in dataset");
            row=static_cast<size_t>(it-series_.times.begin());
        }
        next=make_unique<PredictionSession>(models_,session,series_,row);
    } else next=make_unique<PredictionSession>(models_,session);
    auto router=make_unique<routing::DynamicRouter>(distances_,c.from,c.to,c.routing);
    // Commit only after both replacement components have been validated.
    config_=move(c);
    initialRow_=row;
    prediction_=move(next);
    router_=move(router);
    latest_.reset();
}

void ApplicationSession::reset() {
    if(config_.source==ObservationSource::Historical) prediction_->resetHistorical(initialRow_);
    else prediction_->resetManual();
    router_->reset();
    latest_.reset();
}

ApplicationSnapshot ApplicationSession::publish(PredictionSnapshot p) {
    auto route=router_->update(p);
    if(!route.accepted || !route.snapshot)
        throw logic_error("application routing invariant: "+route.reason);
    auto view=classifyRouteSnapshot(p,*route.snapshot,config_.congestion);
    const bool ended=p.source==ObservationSource::Historical && p.step.frame.row+1==series_.rows();
    latest_=ApplicationSnapshot{move(p),move(view),ended};
    return *latest_;
}

optional<ApplicationSnapshot> ApplicationSession::advance() {
    auto p=prediction_->advance();
    if(!p) return nullopt;
    return publish(move(*p));
}

vector<ApplicationSnapshot> ApplicationSession::advanceElapsed(long long milliseconds) {
    auto predictions=prediction_->advanceElapsed(milliseconds);
    vector<ApplicationSnapshot> updates;
    updates.reserve(predictions.size());
    for(auto& p:predictions) updates.push_back(publish(move(p)));
    return updates;
}

ApplicationUpdate ApplicationSession::submitText(const string& timestamp,const string& line) {
    auto p=prediction_->submitText(timestamp,line);
    if(!p.accepted) return {false,p.reason,nullopt};
    if(!p.snapshot) throw logic_error("accepted observation has no prediction");
    return {true,"",publish(move(*p.snapshot))};
}

} // namespace baseline
