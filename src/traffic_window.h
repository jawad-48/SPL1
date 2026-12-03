#pragma once

#include "window_forecaster.h"

namespace baseline {

enum class WindowState { Empty, WarmingUp, Ready, Unavailable };

struct InsertionResult {
    bool accepted = false; // timestamp consumed, even for a missing reading
    bool usable = false;
    std::string reason;
};

struct RollingWindowResult {
    HistoricalWindow window; // observations exposed only when ready
    WindowState state = WindowState::Empty;
    size_t count = 0; // consecutive valid readings retained
    std::optional<long long> latestTimestamp;
    std::string reason;
};

class TrafficWindow {
public:
    TrafficWindow();
    InsertionResult insert(const std::string& sensorId, const SpeedObservation& observation);
    RollingWindowResult get(const std::string& sensorId, long long origin) const;
    std::vector<RollingWindowResult> getAll(long long origin) const;
    bool reset(const std::string& sensorId);
    void resetAll();

private:
    struct SensorHistory {
        std::vector<SpeedObservation> observations;
        std::optional<long long> latestTimestamp;
        std::string interruption;
    };
    std::vector<SensorHistory> histories_;
    size_t sensorIndex(const std::string& sensorId) const;
};

} // namespace baseline
