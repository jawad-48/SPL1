#pragma once

#include "math_utils.h"
#include <cstdint>

namespace baseline {

// One hidden layer and one scalar regression output.
struct NeuralConfig {
    int inputSize = 6;
    int hiddenSize = 8;
    std::uint32_t seed = 42;
};

struct NeuralParameters {
    Matrix W1;  // hiddenSize x inputSize
    Vector b1;  // hiddenSize
    Matrix W2;  // 1 x hiddenSize
    Vector b2;  // 1
};

// ReLU acts element by element and rejects non-finite values.
double relu(double value);
Vector relu(const Vector& values);

struct ForwardResult {
    Vector z1;             // hidden weighted sums before activation
    Vector a1;             // hidden activations after ReLU
    double prediction = 0; // linear output in standardized target units
};

// Full MSE (not the half-MSE used by Linear Regression).
double squaredError(double prediction, double target);
double meanSquaredError(const Vector& predictions, const Vector& targets);
double reluDerivative(double preactivation);

struct NeuralGradients {
    Matrix dW1;
    Vector db1;
    Matrix dW2;
    Vector db2;
};

struct LossGradients {
    double loss = 0;
    NeuralGradients gradients;
};

// Parameters, forward computation and gradients. No parameter updates yet.
class NeuralNetwork {
public:
    explicit NeuralNetwork(const NeuralConfig& config = NeuralConfig());
    void initialize(const NeuralConfig& config);
    const NeuralConfig& config() const { return config_; }
    const NeuralParameters& parameters() const { return parameters_; }
    std::size_t parameterCount() const;

    // Replace all parameters after validating their shapes and finite values.
    void setParameters(NeuralParameters parameters);

    // Input is already standardized. Does not fit a scaler or change weights.
    ForwardResult forward(const Vector& standardizedInput) const;

    // Compute full MSE and gradients from current parameters; no mutation.
    LossGradients lossAndGradients(const Vector& standardizedInput,
                                  double standardizedTarget) const;

    // Mean loss and mean gradients across a nonempty standardized batch.
    LossGradients batchLossAndGradients(const Matrix& standardizedInputs,
                                       const Vector& standardizedTargets) const;

    // Optional raw-unit inference using an externally fitted training scaler.
    // This does not imply the network is trained or the prediction is a valid speed.
    double predictRaw(const Vector& rawInput, const Standardizer& scaler) const;

private:
    NeuralConfig config_;
    NeuralParameters parameters_;
};

}  // namespace baseline
