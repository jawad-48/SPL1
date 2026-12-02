#include "neural_network.h"

#include <cmath>
#include <stdexcept>

using namespace std;

namespace baseline {

static double checked(double value) {
    if (!isfinite(value)) throw overflow_error("non-finite loss or gradient");
    return value;
}

static double residual(double prediction, double target) {
    if (!isfinite(prediction) || !isfinite(target))
        throw invalid_argument("prediction and target must be finite");
    return checked(prediction - target);
}

double squaredError(double prediction, double target) {
    double error = residual(prediction, target);
    return checked(error * error);
}

double meanSquaredError(const Vector& predictions, const Vector& targets) {
    validateVector(predictions);
    validateVector(targets);
    if (predictions.size() != targets.size())
        throw invalid_argument("prediction and target counts differ");

    double loss = 0;
    const double n = static_cast<double>(targets.size());
    for (size_t i = 0; i < targets.size(); ++i)
        loss = checked(loss + squaredError(predictions[i], targets[i]) / n);
    return loss;
}

double reluDerivative(double preactivation) {
    if (!isfinite(preactivation))
        throw invalid_argument("ReLU derivative input must be finite");
    // ReLU has no derivative at zero; choose subgradient zero.
    return preactivation > 0 ? 1.0 : 0.0;
}

LossGradients NeuralNetwork::lossAndGradients(const Vector& x, double y) const {
    // Compute a fresh forward pass using exactly the current weights.
    const ForwardResult pass = forward(x);
    LossGradients result;
    result.loss = squaredError(pass.prediction, y);
    double delta2 = checked(2.0 * residual(pass.prediction, y));

    NeuralGradients& g = result.gradients;
    // Linear output: dL/dW2 = delta2 * a1^T, dL/db2 = delta2.
    g.db2 = {delta2};
    g.dW2 = outerProduct(g.db2, pass.a1);

    // Chain rule through W2 and ReLU. Inactive neurons contribute zero.
    g.db1.resize(pass.z1.size());
    for (size_t j = 0; j < pass.z1.size(); ++j) {
        if (reluDerivative(pass.z1[j]) == 0) {
            g.db1[j] = 0;
        } else {
            g.db1[j] = checked(parameters_.W2[0][j] * delta2);
        }
    }
    g.dW1 = outerProduct(g.db1, x);
    return result;
}

static void accumulateMean(Vector& total, const Vector& sample, double n) {
    for (size_t i = 0; i < total.size(); ++i)
        total[i] = checked(total[i] + sample[i] / n);
}

static void accumulateMean(Matrix& total, const Matrix& sample, double n) {
    for (size_t i = 0; i < total.size(); ++i)
        accumulateMean(total[i], sample[i], n);
}

LossGradients NeuralNetwork::batchLossAndGradients(const Matrix& X, const Vector& y) const {
    if (matrixColumns(X) != static_cast<size_t>(config_.inputSize))
        throw invalid_argument("batch input has the wrong width");
    validateVector(y);
    if (X.size() != y.size()) throw invalid_argument("one target per batch row required");

    LossGradients result;
    NeuralGradients& g = result.gradients;
    g.dW1 = Matrix(config_.hiddenSize, Vector(config_.inputSize, 0));
    g.db1 = Vector(config_.hiddenSize, 0);
    g.dW2 = Matrix(1, Vector(config_.hiddenSize, 0));
    g.db2 = Vector(1, 0);

    const double n = static_cast<double>(y.size());
    for (size_t i = 0; i < X.size(); ++i) {
        const LossGradients sample = lossAndGradients(X[i], y[i]);
        // Divide before accumulating to reduce avoidable sum overflow.
        result.loss = checked(result.loss + sample.loss / n);
        accumulateMean(g.dW1, sample.gradients.dW1, n);
        accumulateMean(g.db1, sample.gradients.db1, n);
        accumulateMean(g.dW2, sample.gradients.dW2, n);
        accumulateMean(g.db2, sample.gradients.db2, n);
    }
    return result;
}

}  // namespace baseline
