#pragma once

#include "neural_training.h"
#include "metrics.h"
#include <iosfwd>

namespace baseline {

inline constexpr const char* NEURAL_PROTOCOL = "metr_la_v1";
inline constexpr const char* METR_LA_SHA256 =
    "64784b76d6fb8ec9bff4b6decafb354da2bb37840468fdccee5044e511277c05";

std::vector<NeuralCandidate> frozenCandidates();

struct NeuralModelInfo {
    std::string sensor;
    int horizon = 0; // steps of five minutes
    int candidate = -1;
    int bestEpoch = -1, executedEpochs = 0;
    size_t trainCount = 0, validationCount = 0;
    double validationMse = 0;
    Metrics validationMetrics;
};

// Immutable-by-convention inference checkpoint, independent of fitting.
// Uses the same Standardizer and NeuralNetwork as the trainer.
struct FrozenNeuralModel {
    NeuralModelInfo info;
    NeuralNetwork network;
    Standardizer scaler;
    double predict(const Vector& x) const;
};

std::string serializeCheckpoint(const FrozenNeuralModel& model);
FrozenNeuralModel parseCheckpoint(const std::string& text,
                                  const std::string& sensor, int horizon);
void saveCheckpoint(const std::string& path, const FrozenNeuralModel& model);
FrozenNeuralModel loadCheckpoint(const std::string& path,
                                 const std::string& sensor, int horizon);

} // namespace baseline
