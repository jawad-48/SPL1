#pragma once

#include "baseline_pipeline.h"

namespace baseline {

// New comparison protocol; the original fixed-LR experiment remains unchanged.
// All three models must use these same eligible samples and target row IDs.
struct SamplePartitions {
    SplitBoundaries split;
    std::vector<Sample> train, validation, test;
    size_t candidates = 0, droppedMissing = 0, droppedIrregular = 0;
    size_t validationEarly = 0, testEarly = 0;
    size_t validationNonMeasured = 0, testNonMeasured = 0;
};

// Training keeps usable filled targets. Held-out targets must be measured.
// Exclusions are disjoint: grid/missing first, then origin, then provenance.
SamplePartitions partitionSamples(const TrafficSeries& series, size_t sensor,
                                  const FeatureConfig& config = FeatureConfig());

}  // namespace baseline
