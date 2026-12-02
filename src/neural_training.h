#pragma once

#include "neural_network.h"
#include <limits>
#include <string>

namespace baseline {

// Update every parameter using one gradient snapshot. Failure leaves net unchanged.
void applyGradient(NeuralNetwork& net, const NeuralGradients& gradient, double learningRate);

struct NeuralTrainingOptions {
    double learningRate = 0.02;
    int maxEpochs = 600;
    int batchSize = 64; // >= number of rows means full batch
    bool shuffle = true;
    std::uint32_t shuffleSeed = 42;
};

struct NeuralTrainingReport {
    bool success = false;
    int epochsCompleted = 0;
    std::size_t updates = 0;
    double initialMse = std::numeric_limits<double>::quiet_NaN();
    double finalMse = std::numeric_limits<double>::quiet_NaN();
    Vector lossHistory; // index zero = initial, then one value per completed epoch
    std::string termination;
    std::string failure;
};

// Owns the scaler and the trained network. Each fit starts from its config seed.
// Invalid input throws; numerical failure returns a report without replacing a
// previous successful model. No validation selection or early stopping yet.
class NeuralRegressor {
public:
    explicit NeuralRegressor(const NeuralConfig& config = NeuralConfig());
    NeuralTrainingReport fit(const Matrix& rawX, const Vector& rawY,
                             const NeuralTrainingOptions& options = NeuralTrainingOptions());
    bool isFitted() const { return fitted_; }
    double predict(const Vector& rawInput) const;
    const NeuralNetwork& network() const { return network_; }
    const Standardizer& scaler() const;

private:
    NeuralNetwork network_;
    Standardizer scaler_;
    bool fitted_ = false;
};

}  // namespace baseline
