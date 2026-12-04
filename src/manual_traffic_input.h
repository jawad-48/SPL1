#pragma once
#include "traffic_feed.h"

namespace baseline {

struct ManualReading {
    std::string sensor;
    std::optional<double> speedMph; // nullopt is explicitly missing
};

struct ManualInputResult {
    bool accepted = false;
    std::string reason;
    std::optional<SimulationStep> step;
};

// Text helpers do not mutate any session.
std::string normalizeManualSensor(const std::string& text);
bool parseManualSpeed(const std::string& text, std::optional<double>& speed);
bool parseManualFrame(const std::string& line, std::vector<ManualReading>& readings,
                      std::string& reason);

class ManualTrafficInput {
public:
    ManualInputResult submit(long long timestamp, const std::vector<ManualReading>& readings);
    ManualInputResult submitText(const std::string& timestamp, const std::string& line);
    std::vector<RollingWindowResult> windowsAt(long long origin) const;
    std::optional<long long> latestTimestamp() const { return latest_; }
    size_t framesAccepted() const { return frames_; }
    void reset();

private:
    TrafficWindow history_;
    std::optional<long long> latest_;
    size_t frames_ = 0;
};

} // namespace baseline
