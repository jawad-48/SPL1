#pragma once

#include "neural_checkpoint.h"
#include "sample_partitions.h"
#include <array>

namespace baseline {

// One record for all three models, so row identity cannot diverge.
struct ForecastRow {
    size_t originRow = 0, targetRow = 0;
    Vector x;
    double actual = 0;
    std::array<double,3> predictions{}; // persistence, LR, NN
    size_t imputedInputs = 0;
};

struct ForecastMetrics {
    Metrics errors;
    double bias = 0;
    size_t nonpositive = 0;
};

class ForecastAccumulator {
public:
    void add(double prediction, double actual);
    ForecastMetrics result() const;
private:
    MetricAccumulator errors_;
    double signedError_ = 0;
    size_t nonpositive_ = 0;
};

using ModelScores = std::array<ForecastAccumulator,3>;
void scoreRow(ModelScores& scores,const ForecastRow& row);
double improvementPercent(double reference,double model);
std::string speedCondition(double actual);
std::string changeCondition(double last,double actual);

// Only shared eligible train samples, with the original LR options.
LinearModel fitComparisonLinear(const SamplePartitions& parts);
ForecastRow compareSample(const Sample& sample,const TrafficSeries& series,size_t sensor,
                          const SplitBoundaries& split,int horizon,Part part,
                          const LinearModel& linear,const FrozenNeuralModel& neural);
std::string predictionCsv(const ForecastRow& row,const TrafficSeries& series,
                          const std::string& sensor,int horizon,Part part);

} // namespace baseline
