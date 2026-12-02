#include "sample_partitions.h"
#include <utility>

using namespace std;

namespace baseline {

SamplePartitions partitionSamples(const TrafficSeries& series, size_t sensor,
                                  const FeatureConfig& config) {
    SamplePartitions out;
    out.split = chronologicalBoundaries(series.rows(),0.70,0.15);
    SampleSet set = buildSamples(series,sensor,config);
    out.candidates = set.candidates;
    out.droppedMissing = set.droppedMissing;
    out.droppedIrregular = set.droppedIrregular;

    for (Sample& sample : set.samples) {
        Part part = partOfTargetRow(sample.targetRow,out.split);
        if (part == Part::Train) {
            out.train.push_back(move(sample));
            continue;
        }
        bool validation = part == Part::Validation;
        // A validation-selected model is only available after validation ends.
        size_t earliest = (validation ? out.split.trainEnd : out.split.validationEnd) - 1;
        if (sample.originRow < earliest) {
            if (validation) ++out.validationEarly;
            else ++out.testEarly;
            continue;
        }
        if (series.status.empty() ||
            series.status[sensor][sample.targetRow] != dp::ObservationStatus::Measured) {
            if (validation) ++out.validationNonMeasured;
            else ++out.testNonMeasured;
            continue;
        }
        if (validation) out.validation.push_back(move(sample));
        else out.test.push_back(move(sample));
    }
    return out;
}

}  // namespace baseline
