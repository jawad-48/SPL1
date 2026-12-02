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

struct NeuralValidationOptions {
    int patience = 20; // zero disables early stopping, not checkpointing
    double minImprovement = 1e-6; // absolute standardized MSE
};

struct NeuralTrainingReport {
    bool success = false;
    int epochsCompleted = 0;
    std::size_t updates = 0;
    double initialMse = std::numeric_limits<double>::quiet_NaN();
    double finalMse = std::numeric_limits<double>::quiet_NaN();
    Vector lossHistory; // index zero = initial, then one value per completed epoch
    Vector validationHistory; // same epoch indices as lossHistory
    double initialValidationMse = std::numeric_limits<double>::quiet_NaN();
    double finalValidationMse = std::numeric_limits<double>::quiet_NaN();
    double bestValidationMse = std::numeric_limits<double>::quiet_NaN();
    int bestEpoch = -1; // epoch zero is eligible; -1 without validation
    int selectedEpoch = -1; // -1 if no model was published by this fit
    std::string termination;
    std::string failure;
};

// Owns the scaler and the trained network. Each fit starts from its config seed.
// Invalid input throws; numerical failure returns a report without replacing a
// previous successful model. Validation is never used for gradient updates.
class NeuralRegressor {
public:
    explicit NeuralRegressor(const NeuralConfig& config = NeuralConfig());
    NeuralTrainingReport fit(const Matrix& rawX, const Vector& rawY,
                             const NeuralTrainingOptions& options = NeuralTrainingOptions());
    NeuralTrainingReport fit(const Matrix& rawX, const Vector& rawY,
                             const Matrix& validationX, const Vector& validationY,
                             const NeuralTrainingOptions& options = NeuralTrainingOptions(),
                             const NeuralValidationOptions& validation = NeuralValidationOptions());
    bool isFitted() const { return fitted_; }
    double predict(const Vector& rawInput) const;
    const NeuralNetwork& network() const { return network_; }
    const Standardizer& scaler() const;

private:
    NeuralTrainingReport fitImpl(const Matrix& rawX, const Vector& rawY,
                                 const Matrix& validationX, const Vector& validationY,
                                 const NeuralTrainingOptions& options,
                                 const NeuralValidationOptions& validation, bool useValidation);
    NeuralNetwork network_;
    Standardizer scaler_;
    bool fitted_ = false;
};

// Predefined candidate list, evaluated on the same train/validation rows.
struct NeuralCandidate {
    NeuralConfig config;
    NeuralTrainingOptions training;
    NeuralValidationOptions validation;
};

struct NeuralSelectionResult {
    int selectedIndex = -1;
    std::vector<NeuralTrainingReport> reports;
    Vector fitSeconds; // elapsed wall time per candidate; not used for selection
    NeuralRegressor model; // unfitted if every candidate fails numerically
};

NeuralSelectionResult selectNeuralCandidate(const Matrix& trainX, const Vector& trainY,
                                            const Matrix& validationX, const Vector& validationY,
                                            const std::vector<NeuralCandidate>& candidates);

}  // namespace baseline
