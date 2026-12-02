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

}  // namespace baseline
