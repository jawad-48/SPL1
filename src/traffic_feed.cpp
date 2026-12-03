#include "traffic_feed.h"
#include <limits>

using namespace std;

namespace baseline {

HistoricalFeed::HistoricalFeed(const TrafficSeries& series, size_t startRow)
    : series_(series) {
    if(series.rows()==0 || series.sensors!=dp::SELECTED_SENSORS ||
       series.speeds.size()!=series.sensors.size() ||
       (!series.status.empty() && series.status.size()!=series.sensors.size()))
        throw invalid_argument("invalid feed dimensions or sensors");
    for(size_t s=0;s<series.sensors.size();++s)
        if(series.speeds[s].size()!=series.rows() ||
           (!series.status.empty() && series.status[s].size()!=series.rows()))
            throw invalid_argument("invalid feed row count");
    for(size_t r=0;r<series.rows();++r) {
        const long long t=series.times[r];
        if(t<numeric_limits<long long>::min()+5*dp::STEP_SECONDS ||
           t>numeric_limits<long long>::max()-6*dp::STEP_SECONDS ||
           (r>0 && t!=series.times[r-1]+dp::STEP_SECONDS))
            throw invalid_argument("feed requires a regular five-minute timestamp grid");
    }
    reset(startRow);
}

bool HistoricalFeed::ended() const { return row_==series_.rows(); }

optional<TrafficFrame> HistoricalFeed::current() const {
    if(ended()) return nullopt;
    TrafficFrame frame{row_,series_.times[row_],{}};
    for(size_t s=0;s<series_.sensors.size();++s) {
        const double speed=series_.speeds[s][row_];
        const bool available=isfinite(speed) && speed>0;
        auto status=series_.status.empty()?
            (available?dp::ObservationStatus::Unknown:dp::ObservationStatus::Missing):
            series_.status[s][row_];
        if((status!=dp::ObservationStatus::Measured && status!=dp::ObservationStatus::Imputed &&
            status!=dp::ObservationStatus::Unknown && status!=dp::ObservationStatus::Missing) ||
           (status==dp::ObservationStatus::Missing)==available)
            throw runtime_error("feed provenance disagrees with reading");
        frame.events.push_back({series_.sensors[s],{frame.timestamp,speed},available,status});
    }
    return frame;
}

optional<TrafficFrame> HistoricalFeed::next() {
    auto frame=current();
    if(frame) ++row_;
    return frame;
}

void HistoricalFeed::reset(size_t row) {
    if(row>=series_.rows()) throw out_of_range("invalid feed starting row");
    row_=row;
}

void HistoricalFeed::resetAt(long long timestamp) {
    auto it=lower_bound(series_.times.begin(),series_.times.end(),timestamp);
    if(it==series_.times.end() || *it!=timestamp) throw out_of_range("timestamp not in feed");
    reset(static_cast<size_t>(it-series_.times.begin()));
}

SimulationClock::SimulationClock(long long intervalMs) : intervalMs_(intervalMs) {
    if(intervalMs<=0) throw invalid_argument("playback interval must be positive");
}

void SimulationClock::reset() {
    remainderMs_=0;
    paused_=false;
}

long long SimulationClock::elapsed(long long milliseconds) {
    if(milliseconds<0) throw invalid_argument("elapsed time must be nonnegative");
    if(paused_) return 0;
    long long steps=milliseconds/intervalMs_;
    const long long remainder=milliseconds%intervalMs_;
    // Avoid overflow even for extremely large intervals.
    if(remainder>=intervalMs_-remainderMs_) {
        ++steps;
        remainderMs_=remainder-(intervalMs_-remainderMs_);
    } else remainderMs_+=remainder;
    return steps;
}

TrafficSimulation::TrafficSimulation(const TrafficSeries& series,size_t startRow)
    : feed_(series,startRow) {}

optional<SimulationStep> TrafficSimulation::step() {
    auto frame=feed_.next();
    if(!frame) return nullopt;
    for(const auto& event:frame->events) {
        const auto result=history_.insert(event.sensorId,event.observation);
        if(!result.accepted || result.usable!=event.available)
            throw logic_error("feed/rolling-window invariant violated");
    }
    auto windows=history_.getAll(frame->timestamp);
    return SimulationStep{move(*frame),move(windows)};
}

void TrafficSimulation::reset(size_t row) {
    feed_.reset(row);
    history_.resetAll();
}

void TrafficSimulation::resetAt(long long timestamp) {
    feed_.resetAt(timestamp);
    history_.resetAll();
}

vector<WindowForecast> forecastStep(const SimulationStep& step,
    const WindowForecaster& forecaster,int horizon,ForecastMethod method) {
    vector<WindowForecast> results;
    for(const auto& window:step.windows) {
        auto prediction=forecaster.predict(window.window,step.frame.timestamp,horizon,method);
        if(window.state!=WindowState::Ready && !prediction.available &&
           (horizon==3 || horizon==6))
            prediction.reason=window.reason;
        results.push_back(move(prediction));
    }
    return results;
}

} // namespace baseline
