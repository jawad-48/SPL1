#include "metrics.h"

#include <cmath>
#include <limits>
#include <stdexcept>

using namespace std;

namespace baseline {

void MetricAccumulator::add(double predicted, double actual) {
    if (!isfinite(predicted) || !isfinite(actual))
        throw invalid_argument("metric inputs must be finite");
    double error = predicted - actual;
    double nextAbs = sumAbs + fabs(error);
    double nextSq = sumSq + error * error;
    if (!isfinite(nextAbs) || !isfinite(nextSq))
        throw overflow_error("metric error sums overflow");
    sumAbs = nextAbs;
    sumSq = nextSq;
    ++count;
}

Metrics MetricAccumulator::result() const {
    Metrics m;
    m.n = count;
    if (count == 0) {
        m.mae = m.rmse = numeric_limits<double>::quiet_NaN();
        return m;
    }
    m.mae = sumAbs / static_cast<double>(count);
    m.rmse = sqrt(sumSq / static_cast<double>(count));
    return m;
}

Metrics computeMetrics(const vector<double>& predicted, const vector<double>& actual) {
    if (predicted.size() != actual.size())
        throw invalid_argument("predicted and actual must have the same length");
    MetricAccumulator acc;
    for (size_t i = 0; i < actual.size(); ++i) acc.add(predicted[i], actual[i]);
    return acc.result();
}

}  // namespace baseline
