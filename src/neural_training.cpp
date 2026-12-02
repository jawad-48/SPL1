#include "neural_training.h"

#include <algorithm>
#include <cmath>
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

static double trainingMse(const NeuralNetwork& net, const Matrix& X, const Vector& y) {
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

NeuralTrainingReport NeuralRegressor::fit(const Matrix& rawX, const Vector& rawY,
                                          const NeuralTrainingOptions& options) {
    validateRate(options.learningRate);
    if (options.maxEpochs <= 0 || options.batchSize <= 0)
        throw invalid_argument("epochs and batch size must be positive");
    if (matrixColumns(rawX) != static_cast<size_t>(network_.config().inputSize))
        throw invalid_argument("training feature width does not match network");
    validateVector(rawY);
    if (rawX.size() != rawY.size()) throw invalid_argument("one target per training row required");
    size_t batchSize = min(rawX.size(), static_cast<size_t>(options.batchSize));
    size_t updatesPerEpoch = 1 + (rawX.size() - 1) / batchSize;
    if (updatesPerEpoch > numeric_limits<size_t>::max() / static_cast<size_t>(options.maxEpochs))
        throw invalid_argument("training update count would overflow");

    NeuralTrainingReport report;
    // Train local objects; a failed fit never publishes a partial model or scaler.
    NeuralNetwork candidate(network_.config());
    Standardizer candidateScaler;
    try {
        candidateScaler.fit(rawX, rawY);
        Matrix X;
        Vector y;
        X.reserve(rawX.size());
        y.reserve(rawY.size());
        for (size_t i = 0; i < rawX.size(); ++i) {
            X.push_back(candidateScaler.scaleFeatures(rawX[i]));
            y.push_back(candidateScaler.scaleTarget(rawY[i]));
        }
        report.initialMse = trainingMse(candidate, X, y);
        report.finalMse = report.initialMse;
        report.lossHistory.push_back(report.initialMse);

        vector<size_t> order(X.size());
        iota(order.begin(), order.end(), size_t(0));
        mt19937 generator(options.shuffleSeed);
        for (int epoch = 0; epoch < options.maxEpochs; ++epoch) {
            if (options.shuffle) shuffle(order.begin(), order.end(), generator);
            trainEpoch(candidate, X, y, order, batchSize, options.learningRate, report);
            // Measure all samples with the SAME post-epoch parameter state.
            double loss = trainingMse(candidate, X, y);
            report.lossHistory.push_back(loss);
            report.finalMse = loss;
            ++report.epochsCompleted;
        }
        // Verify inverse scaling is finite on the training rows before publishing.
        for (const Vector& x : X)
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
    report.termination = "max_epochs";
    return report;
}

const Standardizer& NeuralRegressor::scaler() const {
    if (!fitted_) throw logic_error("neural regressor has not been fitted");
    return scaler_;
}

double NeuralRegressor::predict(const Vector& rawInput) const {
    return network_.predictRaw(rawInput, scaler());
}

}  // namespace baseline
