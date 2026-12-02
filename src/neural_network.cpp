#include "neural_network.h"

#include <cmath>
#include <random>
#include <stdexcept>
#include <utility>

using namespace std;

namespace baseline {

static Matrix randomWeights(int rows, int columns, double limit, mt19937& generator) {
    uniform_real_distribution<double> distribution(-limit, limit);
    Matrix weights(rows, Vector(columns));
    for (int i = 0; i < rows; ++i) {
        for (int j = 0; j < columns; ++j)
            weights[i][j] = distribution(generator);
    }
    return weights;
}

NeuralNetwork::NeuralNetwork(const NeuralConfig& config) {
    initialize(config);
}

void NeuralNetwork::initialize(const NeuralConfig& config) {
    // Keep this small forecasting model within a documented allocation bound.
    if (config.inputSize < 1 || config.inputSize > 1024 ||
        config.hiddenSize < 1 || config.hiddenSize > 1024)
        throw invalid_argument("input and hidden dimensions must be between 1 and 1024");

    mt19937 generator(config.seed);
    NeuralParameters next;

    // Uniform distribution on [-a,a] has variance a*a/3.
    // He uniform: variance 2/fanIn for the future ReLU hidden layer.
    const double hiddenLimit = sqrt(6.0 / config.inputSize);
    next.W1 = randomWeights(config.hiddenSize, config.inputSize, hiddenLimit, generator);
    next.b1.assign(config.hiddenSize, 0.0);

    // Glorot uniform: variance 2/(fanIn+fanOut) for the linear output.
    const double outputLimit = sqrt(6.0 / (config.hiddenSize + 1));
    next.W2 = randomWeights(1, config.hiddenSize, outputLimit, generator);
    next.b2.assign(1, 0.0);

    // Commit only after the new parameter arrays have been constructed.
    config_ = config;
    parameters_ = move(next);
}

size_t NeuralNetwork::parameterCount() const {
    size_t count = parameters_.b1.size() + parameters_.b2.size();
    for (const Vector& row : parameters_.W1) count += row.size();
    for (const Vector& row : parameters_.W2) count += row.size();
    return count;
}


double relu(double value) {
    if (!isfinite(value)) throw invalid_argument("ReLU input must be finite");
    return value > 0 ? value : 0.0;
}

Vector relu(const Vector& values) {
    validateVector(values);
    Vector result(values.size());
    for (size_t i = 0; i < values.size(); ++i)
        result[i] = relu(values[i]);
    return result;
}

void NeuralNetwork::setParameters(NeuralParameters parameters) {
    const size_t inputs = config_.inputSize;
    const size_t hidden = config_.hiddenSize;

    // Check every array before replacing the existing parameters.
    if (matrixColumns(parameters.W1) != inputs || parameters.W1.size() != hidden ||
        matrixColumns(parameters.W2) != hidden || parameters.W2.size() != 1 ||
        parameters.b1.size() != hidden || parameters.b2.size() != 1)
        throw invalid_argument("neural parameter dimensions do not match architecture");

    validateVector(parameters.b1);
    validateVector(parameters.b2);
    parameters_ = move(parameters);
}

ForwardResult NeuralNetwork::forward(const Vector& standardizedInput) const {
    if (standardizedInput.size() != static_cast<size_t>(config_.inputSize))
        throw invalid_argument("neural input has the wrong length");

    ForwardResult result;

    // Hidden layer: z1 = W1*x + b1, followed by a1 = ReLU(z1).
    result.z1 = add(matrixVector(parameters_.W1, standardizedInput), parameters_.b1);
    result.a1 = relu(result.z1);

    // Output layer is linear: no ReLU and no clipping.
    Vector output = add(matrixVector(parameters_.W2, result.a1), parameters_.b2);
    result.prediction = output[0];
    return result;
}

double NeuralNetwork::predictRaw(const Vector& rawInput, const Standardizer& scaler) const {
    Vector standardizedInput = scaler.scaleFeatures(rawInput);
    return scaler.inverseTarget(forward(standardizedInput).prediction);
}

}  // namespace baseline
