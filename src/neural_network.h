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

// Task 12: parameters and initialization only. No training or prediction.
class NeuralNetwork {
public:
    explicit NeuralNetwork(const NeuralConfig& config = NeuralConfig());
    void initialize(const NeuralConfig& config);
    const NeuralConfig& config() const { return config_; }
    const NeuralParameters& parameters() const { return parameters_; }
    std::size_t parameterCount() const;

private:
    NeuralConfig config_;
    NeuralParameters parameters_;
};

}  // namespace baseline
