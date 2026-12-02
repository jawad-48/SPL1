#include "math_utils.h"

#include <cmath>
#include <stdexcept>

using namespace std;

namespace baseline {

static double checked(double value) {
    if (!isfinite(value)) throw overflow_error("non-finite mathematical result");
    return value;
}

void validateVector(const Vector& values) {
    if (values.empty()) throw invalid_argument("vector must not be empty");
    for (double value : values) {
        if (!isfinite(value)) throw invalid_argument("vector values must be finite");
    }
}

size_t matrixColumns(const Matrix& matrix) {
    if (matrix.empty()) throw invalid_argument("matrix must not be empty");
    const size_t columns = matrix[0].size();
    for (const Vector& row : matrix) {
        if (row.size() != columns) throw invalid_argument("matrix rows must have equal lengths");
        validateVector(row);
    }
    return columns;
}

static void validatePair(const Vector& a, const Vector& b) {
    validateVector(a);
    validateVector(b);
    if (a.size() != b.size()) throw invalid_argument("vector lengths differ");
}

Vector add(const Vector& a, const Vector& b) {
    validatePair(a, b);
    Vector result(a.size());
    for (size_t i = 0; i < a.size(); ++i) result[i] = checked(a[i] + b[i]);
    return result;
}

Vector subtract(const Vector& a, const Vector& b) {
    validatePair(a, b);
    Vector result(a.size());
    for (size_t i = 0; i < a.size(); ++i) result[i] = checked(a[i] - b[i]);
    return result;
}

Vector scale(const Vector& values, double factor) {
    validateVector(values);
    if (!isfinite(factor)) throw invalid_argument("scale factor must be finite");
    Vector result(values.size());
    for (size_t i = 0; i < values.size(); ++i) result[i] = checked(values[i] * factor);
    return result;
}

// Inner loop used after the caller has checked dimensions and inputs.
static double dotValidated(const Vector& a, const Vector& b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); ++i) sum = checked(sum + a[i] * b[i]);
    return sum;
}

double dot(const Vector& a, const Vector& b) {
    validatePair(a, b);
    return dotValidated(a, b);
}

Vector matrixVector(const Matrix& matrix, const Vector& values) {
    size_t columns = matrixColumns(matrix);
    validateVector(values);
    if (columns != values.size()) throw invalid_argument("matrix-vector dimensions differ");
    Vector result(matrix.size());
    for (size_t i = 0; i < matrix.size(); ++i) result[i] = dotValidated(matrix[i], values);
    return result;
}

Matrix multiply(const Matrix& a, const Matrix& b) {
    size_t shared = matrixColumns(a);
    size_t columns = matrixColumns(b);
    if (shared != b.size()) throw invalid_argument("matrix multiplication dimensions differ");

    Matrix result(a.size(), Vector(columns, 0));
    for (size_t i = 0; i < a.size(); ++i) {
        for (size_t j = 0; j < columns; ++j) {
            for (size_t k = 0; k < shared; ++k)
                result[i][j] = checked(result[i][j] + a[i][k] * b[k][j]);
        }
    }
    return result;
}

Matrix transpose(const Matrix& matrix) {
    size_t columns = matrixColumns(matrix);
    Matrix result(columns, Vector(matrix.size()));
    for (size_t i = 0; i < matrix.size(); ++i) {
        for (size_t j = 0; j < columns; ++j) result[j][i] = matrix[i][j];
    }
    return result;
}

Matrix outerProduct(const Vector& a, const Vector& b) {
    validateVector(a);
    validateVector(b);
    Matrix result(a.size(), Vector(b.size()));
    for (size_t i = 0; i < a.size(); ++i) {
        for (size_t j = 0; j < b.size(); ++j) result[i][j] = checked(a[i] * b[j]);
    }
    return result;
}

double mean(const Vector& values) {
    validateVector(values);
    // Preserve the baseline summation order; divide before adding to reduce overflow risk.
    bool constant = true;
    double result = 0;
    for (double value : values) {
        if (value != values[0]) constant = false;
        result += value / static_cast<double>(values.size());
    }
    if (constant) return values[0];
    return checked(result);
}

double populationVariance(const Vector& values) {
    const double average = mean(values);
    double sum = 0;
    for (double value : values) {
        double difference = value - average;
        sum = checked(sum + difference * difference);
    }
    return checked(sum / static_cast<double>(values.size()));
}

double standardDeviation(const Vector& values) {
    return sqrt(populationVariance(values));
}

// Fit once using training rows. Near-zero scales are replaced with one.
void Standardizer::fit(const Matrix& X, const Vector& y) {
    fitted = false;
    const size_t columns = matrixColumns(X);
    validateVector(y);
    if (X.size() != y.size()) throw invalid_argument("one target per training row required");

    featureMean.resize(columns);
    featureStd.resize(columns);
    Vector column(X.size());
    for (size_t j = 0; j < columns; ++j) {
        for (size_t i = 0; i < X.size(); ++i) column[i] = X[i][j];
        featureMean[j] = mean(column);
        double deviation = standardDeviation(column);
        featureStd[j] = deviation < 1e-12 ? 1.0 : deviation;
    }
    targetMean = mean(y);
    double deviation = standardDeviation(y);
    targetStd = deviation < 1e-12 ? 1.0 : deviation;
    fitted = true;
}

Standardizer Standardizer::fromStatistics(const Vector& means, const Vector& deviations,
                                          double targetAverage, double targetDeviation) {
    validatePair(means, deviations);
    for (double value : deviations)
        if (value <= 0) throw invalid_argument("feature scale must be positive");
    if (!isfinite(targetAverage) || !isfinite(targetDeviation) || targetDeviation <= 0)
        throw invalid_argument("invalid target statistics");
    Standardizer result;
    result.featureMean = means;
    result.featureStd = deviations;
    result.targetMean = targetAverage;
    result.targetStd = targetDeviation;
    result.fitted = true;
    return result;
}

static double transform(double value, double average, double deviation, bool inverse) {
    if (!isfinite(value) || !isfinite(average) || !isfinite(deviation) || deviation <= 0)
        throw invalid_argument("invalid scaling value or statistics");
    if (inverse) return checked(value * deviation + average);
    return checked((value - average) / deviation);
}

double Standardizer::scaleFeature(double value, size_t index) const {
    if (!fitted) throw logic_error("standardizer has not been fitted");
    if (index >= featureMean.size() || featureMean.size() != featureStd.size())
        throw invalid_argument("feature index or scaling dimensions invalid");
    return transform(value, featureMean[index], featureStd[index], false);
}

Vector Standardizer::scaleFeatures(const Vector& x) const {
    if (!fitted) throw logic_error("standardizer has not been fitted");
    if (x.size() != featureMean.size() || x.empty())
        throw invalid_argument("feature vector has the wrong length");
    Vector result(x.size());
    for (size_t i = 0; i < x.size(); ++i) result[i] = scaleFeature(x[i], i);
    return result;
}

double Standardizer::scaleTarget(double value) const {
    if (!fitted) throw logic_error("standardizer has not been fitted");
    return transform(value, targetMean, targetStd, false);
}

double Standardizer::inverseTarget(double value) const {
    if (!fitted) throw logic_error("standardizer has not been fitted");
    return transform(value, targetMean, targetStd, true);
}

}  // namespace baseline
