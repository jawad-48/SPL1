#pragma once

#include <cstddef>
#include <vector>

namespace baseline {

using Vector = std::vector<double>;
using Matrix = std::vector<Vector>;

// All inputs must be nonempty, finite and dimensionally compatible.
// Invalid inputs throw invalid_argument; nonfinite arithmetic throws overflow_error.
void validateVector(const Vector& values);
std::size_t matrixColumns(const Matrix& matrix);
Vector add(const Vector& a, const Vector& b);
Vector subtract(const Vector& a, const Vector& b);
Vector scale(const Vector& values, double factor);
double dot(const Vector& a, const Vector& b);
Vector matrixVector(const Matrix& matrix, const Vector& values);
Matrix multiply(const Matrix& a, const Matrix& b);
Matrix transpose(const Matrix& matrix);
Matrix outerProduct(const Vector& a, const Vector& b);
double mean(const Vector& values);
double populationVariance(const Vector& values);
double standardDeviation(const Vector& values);

// Shared training-only z-score scaler for both forecasting models.
struct Standardizer {
    Vector featureMean, featureStd;
    double targetMean = 0, targetStd = 1;

    void fit(const Matrix& X, const Vector& y);
    // Restore previously fitted statistics without observing any new rows.
    static Standardizer fromStatistics(const Vector& means, const Vector& deviations,
                                       double targetMean, double targetStd);
    Vector scaleFeatures(const Vector& x) const;
    double scaleFeature(double value, std::size_t index) const;
    double scaleTarget(double value) const;
    double inverseTarget(double value) const;
    bool isFitted() const { return fitted; }

private:
    bool fitted = false;
};

}  // namespace baseline
