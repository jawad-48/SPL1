#include "prediction_session.h"

using namespace std;

namespace baseline {

SessionModels::SessionModels(const TrafficSeries& fullSeries) {
    forecaster_.prepare(fullSeries);
}

static void validateConfig(const WindowForecaster& f, const SessionConfig& config) {
    if(config.horizonSteps!=3 && config.horizonSteps!=6)
        throw invalid_argument("session horizon must be 3 or 6 steps");
    if(config.method!=ForecastMethod::Persistence &&
       config.method!=ForecastMethod::LinearRegression &&
       config.method!=ForecastMethod::NeuralNetwork)
        throw invalid_argument("unknown forecast method");
    if(config.method!=ForecastMethod::Persistence && !f.prepared())
        throw invalid_argument("learned session requires prepared models");
}

PredictionSession::PredictionSession(const WindowForecaster& f, SessionConfig config)
    : forecaster_(f),config_(config),source_(ObservationSource::Manual),clock_(config.intervalMs) {
    validateConfig(f,config);
}

PredictionSession::PredictionSession(const WindowForecaster& f,SessionConfig config,
                                     const TrafficSeries& series,size_t startRow)
    : forecaster_(f),config_(config),source_(ObservationSource::Historical),
      historical_(in_place,series,startRow),clock_(config.intervalMs) {
    validateConfig(f,config);
}

SessionState PredictionSession::state() const {
    if(historical_ && historical_->ended()) return SessionState::Ended;
    if(!latest_) return SessionState::Empty;
    for(const auto& p:latest_->predictions)
        if(p.available) return SessionState::Active;
    return frames_<6?SessionState::WarmingUp:SessionState::Unavailable;
}

PredictionSnapshot PredictionSession::publish(SimulationStep step) {
    const long long origin=step.frame.timestamp;
    auto predictions=forecastStep(step,forecaster_,config_.horizonSteps,config_.method);
    latest_=PredictionSnapshot{source_,config_.method,config_.horizonSteps,
        origin,origin+config_.horizonSteps*dp::STEP_SECONDS,++frames_,
        move(step),move(predictions)};
    return *latest_;
}

void PredictionSession::requireHistorical() const {
    if(!historical_) throw logic_error("operation requires historical session");
}

optional<PredictionSnapshot> PredictionSession::advance() {
    requireHistorical();
    auto step=historical_->step();
    if(!step) return nullopt;
    return publish(move(*step));
}

vector<PredictionSnapshot> PredictionSession::advanceElapsed(long long milliseconds) {
    requireHistorical();
    long long due=clock_.elapsed(milliseconds);
    vector<PredictionSnapshot> updates;
    while(due>0 && !historical_->ended()) {
        updates.push_back(move(*advance()));
        --due;
    }
    return updates;
}

void PredictionSession::pause() { requireHistorical(); clock_.pause(); }
void PredictionSession::resume() { requireHistorical(); clock_.resume(); }

SessionUpdate PredictionSession::submitText(const string& timestamp,const string& line) {
    if(source_!=ObservationSource::Manual)
        return {false,"operation requires manual session",nullopt};
    auto result=manual_.submitText(timestamp,line);
    if(!result.accepted) return {false,result.reason,nullopt};
    return {true,"",publish(move(*result.step))};
}

void PredictionSession::clearSession() {
    frames_=0;
    latest_.reset();
    clock_.reset();
}

void PredictionSession::resetManual() {
    if(source_!=ObservationSource::Manual) throw logic_error("operation requires manual session");
    manual_.reset();
    clearSession();
}

void PredictionSession::resetHistorical(size_t row) {
    requireHistorical();
    historical_->reset(row);
    clearSession();
}

void PredictionSession::resetHistoricalAt(long long timestamp) {
    requireHistorical();
    historical_->resetAt(timestamp);
    clearSession();
}

} // namespace baseline
