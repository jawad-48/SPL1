#include "neural_training.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <numeric>
#include <random>
#include <stdexcept>
#include <utility>

using namespace std;

namespace baseline {

static void validateRate(double rate) {
    if (!isfinite(rate) || rate <= 0)
        throw invalid_argument("learning rate must be finite and positive");
}

static Vector updated(const Vector& weights, const Vector& gradient, double rate) {
    if (weights.size() != gradient.size())
        throw invalid_argument("gradient length does not match parameters");
    return subtract(weights, scale(gradient, rate));
}

static Matrix updated(const Matrix& weights, const Matrix& gradient, double rate) {
    if (weights.size() != gradient.size())
        throw invalid_argument("gradient row count does not match parameters");
    Matrix result(weights.size());
    for (size_t i = 0; i < weights.size(); ++i)
        result[i] = updated(weights[i], gradient[i], rate);
    return result;
}

void applyGradient(NeuralNetwork& net, const NeuralGradients& gradient, double learningRate) {
    validateRate(learningRate);
    const NeuralParameters& old = net.parameters();
    NeuralParameters next;
    // All four arrays are computed from old parameters before committing.
    next.W1 = updated(old.W1, gradient.dW1, learningRate);
    next.b1 = updated(old.b1, gradient.db1, learningRate);
    next.W2 = updated(old.W2, gradient.dW2, learningRate);
    next.b2 = updated(old.b2, gradient.db2, learningRate);
    net.setParameters(move(next));
}

NeuralRegressor::NeuralRegressor(const NeuralConfig& config) : network_(config) {}

static double datasetMse(const NeuralNetwork& net, const Matrix& X, const Vector& y) {
    Vector predictions;
    predictions.reserve(X.size());
    for (const Vector& x : X) predictions.push_back(net.forward(x).prediction);
    return meanSquaredError(predictions, y);
}

static void trainEpoch(NeuralNetwork& net, const Matrix& X, const Vector& y,
                       const vector<size_t>& order, size_t batchSize, double rate,
                       NeuralTrainingReport& report) {
    for (size_t begin = 0; begin < order.size();) {
        size_t count = min(batchSize, order.size() - begin);
        Matrix batchX;
        Vector batchY;
        batchX.reserve(count);
        batchY.reserve(count);
        for (size_t i = begin; i < begin + count; ++i) {
            batchX.push_back(X[order[i]]);
            batchY.push_back(y[order[i]]);
        }
        // Actual batch length is used by the existing mean-gradient calculation.
        const auto result = net.batchLossAndGradients(batchX, batchY);
        applyGradient(net, result.gradients, rate);
        ++report.updates;
        begin += count;
    }
}

static void validateRows(const Matrix& X, const Vector& y, size_t width) {
    if (matrixColumns(X) != width)
        throw invalid_argument("feature width does not match network");
    validateVector(y);
    if (X.size() != y.size()) throw invalid_argument("one target per row required");
}

static void standardizeRows(const Matrix& rawX, const Vector& rawY,
                            const Standardizer& scaler, Matrix& X, Vector& y) {
    X.reserve(rawX.size());
    y.reserve(rawY.size());
    for (size_t i = 0; i < rawX.size(); ++i) {
        X.push_back(scaler.scaleFeatures(rawX[i]));
        y.push_back(scaler.scaleTarget(rawY[i]));
    }
}

// Best checkpoint and patience are separate: keep every strict improvement,
// but reset patience only for a meaningful cumulative improvement.
struct ValidationTracker {
    NeuralParameters best;
    double anchor = 0;
    int stale = 0;

    void observe(const NeuralNetwork& net, double loss, int epoch,
                 NeuralTrainingReport& report, double minImprovement) {
        if (epoch == 0 || loss < report.bestValidationMse) {
            best = net.parameters();
            report.bestValidationMse = loss;
            report.bestEpoch = epoch;
        }
        if (epoch == 0 || (loss < anchor && anchor - loss >= minImprovement)) {
            anchor = loss;
            stale = 0;
        } else {
            ++stale;
        }
    }
};

NeuralTrainingReport NeuralRegressor::fit(const Matrix& rawX, const Vector& rawY,
                                         const NeuralTrainingOptions& options) {
    return fitImpl(rawX, rawY, {}, {}, options, {}, false);
}

NeuralTrainingReport NeuralRegressor::fit(const Matrix& rawX, const Vector& rawY,
                                         const Matrix& validationX, const Vector& validationY,
                                         const NeuralTrainingOptions& options,
                                         const NeuralValidationOptions& validation) {
    return fitImpl(rawX, rawY, validationX, validationY, options, validation, true);
}

NeuralTrainingReport NeuralRegressor::fitImpl(const Matrix& rawX, const Vector& rawY,
                                             const Matrix& validationX, const Vector& validationY,
                                             const NeuralTrainingOptions& options,
                                             const NeuralValidationOptions& validation,
                                             bool useValidation) {
    validateRate(options.learningRate);
    if (options.maxEpochs <= 0 || options.batchSize <= 0)
        throw invalid_argument("epochs and batch size must be positive");
    const size_t width = network_.config().inputSize;
    validateRows(rawX, rawY, width);
    if (useValidation) {
        validateRows(validationX, validationY, width);
        if (validation.patience < 0 || !isfinite(validation.minImprovement) ||
            validation.minImprovement < 0)
            throw invalid_argument("invalid early stopping options");
    }
    size_t batchSize = min(rawX.size(), static_cast<size_t>(options.batchSize));
    size_t updatesPerEpoch = 1 + (rawX.size() - 1) / batchSize;
    if (updatesPerEpoch > numeric_limits<size_t>::max() / static_cast<size_t>(options.maxEpochs))
        throw invalid_argument("training update count would overflow");

    NeuralTrainingReport report;
    NeuralNetwork candidate(network_.config());
    Standardizer candidateScaler;
    try {
        candidateScaler.fit(rawX, rawY);
        Matrix X, VX;
        Vector y, vy;
        standardizeRows(rawX, rawY, candidateScaler, X, y);
        if (useValidation)
            standardizeRows(validationX, validationY, candidateScaler, VX, vy);

        ValidationTracker tracker;
        vector<size_t> order(X.size());
        iota(order.begin(), order.end(), size_t(0));
        mt19937 generator(options.shuffleSeed);
        report.termination = "max_epochs";

        // Index zero evaluates initialization; later indices are post-epoch.
        for (int epoch = 0;; ++epoch) {
            if (epoch > 0) {
                if (options.shuffle) shuffle(order.begin(), order.end(), generator);
                trainEpoch(candidate, X, y, order, batchSize, options.learningRate, report);
            }
            double loss = datasetMse(candidate, X, y);
            double valLoss = 0;
            if (useValidation) valLoss = datasetMse(candidate, VX, vy);

            report.lossHistory.push_back(loss);
            report.finalMse = loss;
            report.epochsCompleted = epoch;
            if (epoch == 0) report.initialMse = loss;
            if (useValidation) {
                report.validationHistory.push_back(valLoss);
                report.finalValidationMse = valLoss;
                if (epoch == 0) report.initialValidationMse = valLoss;
                tracker.observe(candidate, valLoss, epoch, report, validation.minImprovement);
                if (validation.patience > 0 && tracker.stale >= validation.patience) {
                    report.termination = "early_stopping";
                    break;
                }
            }
            if (epoch == options.maxEpochs) break;
        }

        if (useValidation) {
            candidate.setParameters(move(tracker.best));
            report.finalMse = datasetMse(candidate, X, y);
            report.finalValidationMse = datasetMse(candidate, VX, vy);
        }
        // Check raw-unit inference before publishing either fitted object.
        for (const Vector& x : X)
            candidateScaler.inverseTarget(candidate.forward(x).prediction);
        for (const Vector& x : VX)
            candidateScaler.inverseTarget(candidate.forward(x).prediction);
    } catch (const overflow_error& error) {
        report.termination = "numerical_failure";
        report.failure = error.what();
        return report;
    }

    network_ = move(candidate);
    scaler_ = move(candidateScaler);
    fitted_ = true;
    report.success = true;
    report.selectedEpoch = useValidation ? report.bestEpoch : report.epochsCompleted;
    return report;
}

NeuralSelectionResult selectNeuralCandidate(const Matrix& trainX, const Vector& trainY,
                                            const Matrix& validationX, const Vector& validationY,
                                            const vector<NeuralCandidate>& candidates) {
    if (candidates.empty() || candidates.size() > static_cast<size_t>(numeric_limits<int>::max()))
        throw invalid_argument("invalid candidate count");
    NeuralSelectionResult result;
    double best = numeric_limits<double>::infinity();
    for (size_t i = 0; i < candidates.size(); ++i) {
        const NeuralCandidate& config = candidates[i];
        NeuralRegressor model(config.config);
        const auto start = chrono::steady_clock::now();
        NeuralTrainingReport report = model.fit(trainX, trainY, validationX, validationY,
                                                config.training, config.validation);
        result.fitSeconds.push_back(chrono::duration<double>(chrono::steady_clock::now()-start).count());
        // Strict comparison retains the first candidate on an exact tie.
        if (report.success && report.finalValidationMse < best) {
            best = report.finalValidationMse;
            result.selectedIndex = static_cast<int>(i);
            result.model = move(model);
        }
        result.reports.push_back(move(report));
    }
    return result;
}

const Standardizer& NeuralRegressor::scaler() const {
    if (!fitted_) throw logic_error("neural regressor has not been fitted");
    return scaler_;
}

double NeuralRegressor::predict(const Vector& rawInput) const {
    return network_.predictRaw(rawInput, scaler());
}

}  // namespace baseline
