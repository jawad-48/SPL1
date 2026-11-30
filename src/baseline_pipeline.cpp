#include "baseline_pipeline.h"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace std;

namespace baseline {

SplitBoundaries chronologicalBoundaries(size_t rows, double trainFraction, double validationFraction) {
    if (!(trainFraction > 0) || !(validationFraction > 0) || !(trainFraction + validationFraction < 1))
        throw invalid_argument("fractions must satisfy 0 < train, 0 < validation and train + validation < 1");
    SplitBoundaries b;
    b.rows = rows;
    // the tiny epsilon only protects against 0.7 + 0.15 being stored as 0.8499999...
    b.trainEnd = static_cast<size_t>(floor(static_cast<double>(rows) * trainFraction + 1e-9));
    b.validationEnd = static_cast<size_t>(floor(static_cast<double>(rows) * (trainFraction + validationFraction) + 1e-9));
    if (b.trainEnd == 0 || b.validationEnd <= b.trainEnd || b.validationEnd >= rows)
        throw invalid_argument("too few rows to make non-empty training, validation and test parts");
    return b;
}

Part partOfTargetRow(size_t targetRow, const SplitBoundaries& b) {
    if (targetRow < b.trainEnd) return Part::Train;
    if (targetRow < b.validationEnd) return Part::Validation;
    return Part::Test;
}

GdResult fitOnTargetsBefore(LinearModel& model, const SampleSet& samples, size_t trainEndRow, const GdOptions& options, size_t& trainSamples) {
    Matrix trainX;
    vector<double> trainY;
    trainX.reserve(min(trainEndRow, samples.samples.size()));
    trainY.reserve(trainX.capacity());
    for (const Sample& sample : samples.samples) {
        if (sample.targetRow >= trainEndRow) continue;
        trainX.push_back(sample.x);
        trainY.push_back(sample.y);
    }
    trainSamples = trainX.size();
    return model.fit(trainX, trainY, options);
}

static void addPrediction(Predictions& p, const Sample& s, const LinearModel& model) {
    p.targetRows.push_back(s.targetRow);
    p.actual.push_back(s.y);
    p.linear.push_back(model.predict(s.x));
    p.persistence.push_back(s.lastObserved);
}

// Preserve sensor and row ordering when pooling, so rounding is unchanged.
static void score(const Predictions& p, Metrics& linear, Metrics& persistence,
                  MetricAccumulator& pooledLinear, MetricAccumulator& pooledPersistence) {
    MetricAccumulator lr, pe;
    for (size_t i = 0; i < p.actual.size(); ++i) {
        lr.add(p.linear[i], p.actual[i]);
        pe.add(p.persistence[i], p.actual[i]);
        pooledLinear.add(p.linear[i], p.actual[i]);
        pooledPersistence.add(p.persistence[i], p.actual[i]);
    }
    linear = lr.result();
    persistence = pe.result();
}

// Score only forecasts that could have been made after training finished,
// and only against measured targets. Both models use exactly the same rows.
static void predictHeldOut(const TrafficSeries& series, size_t sensor,
                           const SampleSet& samples, const SplitBoundaries& split,
                           const LinearModel& model, SensorResult& result) {
    for (const Sample& sample : samples.samples) {
        Part part = partOfTargetRow(sample.targetRow, split);
        if (part == Part::Train) continue;

        if (sample.originRow < split.trainEnd - 1) {
            ++result.excludedEarlyOrigins;
            continue;
        }
        if (series.status.empty() ||
            series.status.at(sensor).at(sample.targetRow) != dp::ObservationStatus::Measured) {
            ++result.excludedTargets;
            continue;
        }

        if (part == Part::Validation)
            addPrediction(result.validation, sample, model);
        else
            addPrediction(result.test, sample, model);
    }
    result.validationSamples = result.validation.actual.size();
    result.testSamples = result.test.actual.size();
}

BaselineResult runBaselineOnSeries(TrafficSeries input, const BaselineConfig& config) {
    BaselineResult result;
    result.config = config;
    result.series = move(input);
    const TrafficSeries& series = result.series;
    result.split = chronologicalBoundaries(series.rows(), config.trainFraction, config.validationFraction);

    MetricAccumulator valLinear, valPersist, testLinear, testPersist;
    result.sensors.reserve(series.sensors.size());
    for (size_t s = 0; s < series.sensors.size(); ++s) {
        SensorResult r;
        r.sensorId = series.sensors[s];
        const SampleSet set = buildSamples(series, s, config.features);
        r.candidates = set.candidates;
        r.usable = set.samples.size();
        r.droppedMissing = set.droppedMissing;
        r.droppedIrregular = set.droppedIrregular;

        // 1.-2. fit on the samples whose TARGET lies in the training period (scaling and weights come from
        //       these training samples alone; the selection rule lives in fitOnTargetsBefore)
        LinearModel model;
        try {
            r.gd = fitOnTargetsBefore(model, set, result.split.trainEnd, config.gd, r.trainSamples);
        } catch (const invalid_argument& e) {
            throw runtime_error("sensor " + r.sensorId + ": cannot train, " + e.what() + dp::fmt(" (%zu training samples)", r.trainSamples));
        }
        r.olsAvailable = model.olsAvailable();
        r.trainRmseGd = model.trainRmseGradientDescent();
        r.trainRmseOls = model.trainRmseOls();
        r.coefficients = model.coefficients();
        r.intercept = model.intercept();

        // 3. Predict the held-out parts.
        predictHeldOut(series, s, set, result.split, model, r);

        // 4. score
        score(r.validation, r.linearValidation, r.persistenceValidation, valLinear, valPersist);
        score(r.test, r.linearTest, r.persistenceTest, testLinear, testPersist);
        result.sensors.push_back(move(r));
    }
    result.overallLinearValidation = valLinear.result();
    result.overallPersistenceValidation = valPersist.result();
    result.overallLinearTest = testLinear.result();
    result.overallPersistenceTest = testPersist.result();
    return result;
}

BaselineResult runBaseline(const BaselineConfig& config) {
    return runBaselineOnSeries(loadTrafficSeries(config.dataPath), config);
}

}  // namespace baseline
