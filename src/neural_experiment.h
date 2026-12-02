#pragma once

#include "neural_checkpoint.h"
#include "sample_partitions.h"

namespace baseline {

// Deliberately does not accept a test partition or any test targets.
NeuralSelectionResult trainTrafficCandidates(const std::vector<Sample>& train,
                                               const std::vector<Sample>& validation,
                                               const SplitBoundaries& split,
                                               int horizon);
Metrics scoreNeuralValidation(const FrozenNeuralModel& model,
                              const std::vector<Sample>& validation,
                              const SplitBoundaries& split,
                              MetricAccumulator& pooled, size_t& nonpositive);

} // namespace baseline
