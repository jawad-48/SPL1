#include "../src/neural_network.h"
#include "test_util.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace std;
using namespace baseline;
using tu::expect;
using tu::near;

template<class Exception, class Operation>
static bool rejects(Operation operation) {
    try { operation(); }
    catch (const Exception&) { return true; }
    return false;
}

static bool same(const NeuralParameters& a, const NeuralParameters& b) {
    return a.W1 == b.W1 && a.b1 == b.b1 && a.W2 == b.W2 && a.b2 == b.b2;
}

static bool sameGradient(const NeuralGradients& a, const NeuralGradients& b) {
    return a.dW1 == b.dW1 && a.db1 == b.db1 && a.dW2 == b.dW2 && a.db2 == b.db2;
}

// Visit each scalar in the same documented order: W1, b1, W2, b2.
static Vector flatten(const NeuralGradients& g) {
    Vector values;
    for (const Vector& row : g.dW1) for (double value : row) values.push_back(value);
    for (double value : g.db1) values.push_back(value);
    for (const Vector& row : g.dW2) for (double value : row) values.push_back(value);
    for (double value : g.db2) values.push_back(value);
    return values;
}

static double& parameterAt(NeuralParameters& p, size_t index) {
    for (Vector& row : p.W1) {
        if (index < row.size()) return row[index];
        index -= row.size();
    }
    if (index < p.b1.size()) return p.b1[index];
    index -= p.b1.size();
    for (Vector& row : p.W2) {
        if (index < row.size()) return row[index];
        index -= row.size();
    }
    return p.b2.at(index);
}

// Independent loss evaluation: no call to the production loss or gradient.
static double referenceLoss(const NeuralParameters& p, const Matrix& X, const Vector& y) {
    double total = 0;
    for (size_t i = 0; i < X.size(); ++i) {
        double prediction = p.b2[0];
        for (size_t j = 0; j < p.W1.size(); ++j) {
            double z = p.b1[j];
            for (size_t k = 0; k < X[i].size(); ++k) z += p.W1[j][k] * X[i][k];
            if (z > 0) prediction += p.W2[0][j] * z;
        }
        double error = prediction - y[i];
        total += error * error;
    }
    return total / X.size();
}

struct CheckResult {
    size_t count = 0;
    double maxError = 0;
    double maxScaledError = 0; // error / max(1, |analytical|, |numerical|)
    bool awayFromKinks = true;
    bool passed = true;
};

static CheckResult gradientCheck(const NeuralNetwork& net, const Matrix& X, const Vector& y,
                                 bool batch) {
    const double epsilon = 1e-6;
    const double tolerance = 1e-6;
    const NeuralParameters original = net.parameters();
    const LossGradients analytical = batch ? net.batchLossAndGradients(X,y)
                                           : net.lossAndGradients(X[0],y[0]);
    const Vector gradients = flatten(analytical.gradients);
    CheckResult result;
    result.passed = gradients.size() == net.parameterCount() &&
                    near(analytical.loss, referenceLoss(original,X,y), 1e-10);
    if (!result.passed) return result;

    // A single parameter perturbation shifts each hidden sum by at most
    // epsilon * max(1, |x_k|). Require a much larger distance from zero.
    for (const Vector& x : X) {
        double maxInput = 1;
        for (double v : x) maxInput = max(maxInput,abs(v));
        for (double z : net.forward(x).z1)
            if (abs(z) <= 10 * epsilon * maxInput) result.awayFromKinks = false;
    }
    for (size_t i = 0; i < gradients.size(); ++i) {
        NeuralParameters plus = original, minus = original;
        parameterAt(plus,i) += epsilon;
        parameterAt(minus,i) -= epsilon;
        double numerical = (referenceLoss(plus,X,y) - referenceLoss(minus,X,y)) / (2 * epsilon);
        double error = abs(numerical - gradients[i]);
        if (!isfinite(error) || error > tolerance) result.passed = false;
        result.maxError = max(result.maxError,error);
        double magnitude = max(1.0,max(abs(numerical),abs(gradients[i])));
        result.maxScaledError = max(result.maxScaledError,error/magnitude);
        ++result.count;
    }
    result.passed = result.passed && result.awayFromKinks && same(original,net.parameters());
    return result;
}

static void report(const char* name, const CheckResult& result) {
    cout << scientific << setprecision(12) << "GRADIENT_CHECK " << name
         << " count=" << result.count << " max_abs_error=" << result.maxError
         << " max_scaled_error=" << result.maxScaledError
         << " epsilon=1e-6 tolerance=1e-6 away_from_kinks=" << result.awayFromKinks << "\n";
}

int main() {
    const double nan = numeric_limits<double>::quiet_NaN();
    const double inf = numeric_limits<double>::infinity();
    const double huge = numeric_limits<double>::max();
    expect("single squared error", squaredError(-3,1) == 16);
    expect("mean squared error", meanSquaredError({-3,-1},{1,1}) == 10);
    expect("perfect MSE", meanSquaredError({1,2},{1,2}) == 0);
    expect("empty loss batch rejected", rejects<invalid_argument>([]{ meanSquaredError({},{}); }));
    expect("loss size mismatch rejected", rejects<invalid_argument>([]{ meanSquaredError({1},{1,2}); }));
    expect("NaN prediction rejected", rejects<invalid_argument>([&]{ squaredError(nan,1); }));
    expect("infinite target rejected", rejects<invalid_argument>([&]{ squaredError(1,inf); }));
    expect("residual overflow rejected", rejects<overflow_error>([&]{ squaredError(huge,-huge); }));
    expect("squared error overflow rejected", rejects<overflow_error>([&]{ squaredError(huge,0); }));
    expect("negative ReLU derivative", reluDerivative(-1) == 0);
    expect("zero ReLU subgradient", reluDerivative(0) == 0);
    expect("positive ReLU derivative", reluDerivative(2) == 1);
    expect("nonfinite ReLU derivative rejected", rejects<invalid_argument>([&]{ reluDerivative(nan); }) &&
           rejects<invalid_argument>([&]{ reluDerivative(inf); }));

    NeuralNetwork net({2,3,42});
    const NeuralParameters known = {{{1,2},{-1,1},{1,-1}}, {1,0,-3}, {{-2,4,3}}, {-1}};
    net.setParameters(known);
    const LossGradients one = net.lossAndGradients({2,-1},1);
    expect("hand loss 16", one.loss == 16);
    expect("hand output weights", one.gradients.dW2 == Matrix{{-8,0,0}});
    expect("hand output bias", one.gradients.db2 == Vector{-8});
    expect("hand hidden weights", one.gradients.dW1 == Matrix{{32,-16},{0,0},{0,0}});
    expect("hand hidden bias including zero kink", one.gradients.db1 == Vector{16,0,0});
    const auto perfect = net.lossAndGradients({2,-1},-3);
    expect("perfect prediction all gradients zero", perfect.loss == 0 &&
           flatten(perfect.gradients) == Vector(net.parameterCount(),0));
    const auto batch = net.batchLossAndGradients({{2,-1},{0,-1}},{1,1});
    expect("batch loss average", batch.loss == 10);
    expect("batch hidden gradient average", batch.gradients.dW1 == Matrix{{16,-8},{0,0},{0,0}} &&
           batch.gradients.db1 == Vector{8,0,0});
    expect("batch output gradient average", batch.gradients.dW2 == Matrix{{-4,0,0}} &&
           batch.gradients.db2 == Vector{-6});
    const auto singleBatch = net.batchLossAndGradients({{2,-1}},{1});
    expect("one-row batch identical to single sample", singleBatch.loss == one.loss &&
           sameGradient(singleBatch.gradients,one.gradients));
    expect("batch duplication leaves average unchanged",
           sameGradient(net.batchLossAndGradients({{2,-1},{0,-1},{2,-1},{0,-1}},{1,1,1,1}).gradients,
                        batch.gradients));
    expect("gradients preserve parameters", same(net.parameters(),known));
    expect("wrong input width rejected", rejects<invalid_argument>([&]{ net.lossAndGradients({1},1); }));
    expect("nonfinite input rejected", rejects<invalid_argument>([&]{ net.lossAndGradients({nan,1},1); }));
    expect("nonfinite target rejected", rejects<invalid_argument>([&]{ net.lossAndGradients({1,1},inf); }));
    expect("empty batch rejected", rejects<invalid_argument>([&]{ net.batchLossAndGradients({},{}); }));
    expect("ragged batch rejected", rejects<invalid_argument>([&]{ net.batchLossAndGradients({{1,2},{1}},{1,2}); }));
    expect("batch width rejected", rejects<invalid_argument>([&]{ net.batchLossAndGradients({{1}},{1}); }));
    expect("batch target count rejected", rejects<invalid_argument>([&]{ net.batchLossAndGradients({{1,2}},{1,2}); }));
    expect("batch NaN target rejected", rejects<invalid_argument>([&]{ net.batchLossAndGradients({{1,2}},{nan}); }));
    expect("failed gradient leaves parameters unchanged", same(net.parameters(),known));

    NeuralNetwork extreme({1,1,0});
    extreme.setParameters({{{0}}, {1}, {{huge}}, {-huge}});
    expect("hidden delta overflow rejected", rejects<overflow_error>([&]{ extreme.lossAndGradients({1},-1); }));
    extreme.setParameters({{{0}}, {1}, {{1}}, {-1}});
    expect("hidden weight gradient overflow rejected", rejects<overflow_error>([&]{ extreme.lossAndGradients({huge},-1); }));
    extreme.setParameters({{{0}}, {huge}, {{0}}, {0}});
    expect("output weight gradient overflow rejected", rejects<overflow_error>([&]{ extreme.lossAndGradients({1},-1); }));
    extreme.setParameters({{{0}}, {-1}, {{huge}}, {0}});
    expect("inactive neuron skips irrelevant overflowing delta", extreme.lossAndGradients({1},-1).gradients.db1 == Vector{0});
    extreme.setParameters({{{0}}, {0}, {{0}}, {0}});
    double bigTarget = sqrt(huge/2);
    expect("mean loss avoids sum overflow", isfinite(meanSquaredError({0,0,0},{bigTarget,bigTarget,bigTarget})));

    // Shift the hand example away from zero for finite differences.
    NeuralParameters smooth = known;
    smooth.b1[2] = -2.5;
    net.setParameters(smooth);
    const auto small = gradientCheck(net,{{2,-1}},{1},false);
    report("small_single",small);
    expect("all 13 small-network gradients agree", small.passed && small.count == 13);
    NeuralNetwork standard;
    const auto normal = gradientCheck(standard,{{0.4,-0.8,1.2,0.3,-0.5,0.9}},{0.7},false);
    report("default_single",normal);
    expect("all 65 default gradients agree", normal.passed && normal.count == 65);
    const auto averaged = gradientCheck(standard,
        {{0.4,-0.8,1.2,0.3,-0.5,0.9},{-0.7,0.2,0.6,-1.1,0.5,0.4},{0.9,0.1,-0.4,0.8,-0.3,-0.2}},
        {0.7,-0.4,1.1},true);
    report("default_batch",averaged);
    expect("all 65 default batch gradients agree", averaged.passed && averaged.count == 65);

    // Additional deterministic configurations; keep the original 143 checks.
    NeuralNetwork smallValues({2,2,7});
    auto p = smallValues.parameters();
    p.b1 = {0.5,-0.5};
    smallValues.setParameters(p);
    const auto tiny = gradientCheck(smallValues,{{1e-8,-2e-8},{-3e-8,4e-8}},
                                    {1e-8,-1e-8},true);
    report("tiny_batch",tiny);
    expect("all 9 tiny-input gradients agree",tiny.passed && tiny.count==9);

    NeuralNetwork moderate({3,4,17});
    p = moderate.parameters();
    // Fixed mixed activation states well away from zero, moderate finite inputs.
    p.b1 = {30,-30,30,-30};
    // Reduce output scale so absolute finite-difference tolerance remains meaningful.
    for (double& w : p.W2[0]) w *= 0.01;
    moderate.setParameters(p);
    const auto med = gradientCheck(moderate,{{8,-5,3},{-6,7,-4},{4,2,-8},{-3,-4,6}},
                                   {0.2,-0.1,0.4,0.0},true);
    report("moderate_batch",med);
    expect("all 21 moderate-input gradients agree",med.passed && med.count==21);

    Standardizer scaler;
    Matrix raw={{1,7,2},{2,7,4},{3,7,6}};
    Vector rawTargets={5,5,5};
    scaler.fit(raw,rawTargets);
    Matrix scaled;
    Vector targets;
    for (size_t i=0;i<raw.size();++i) {
        scaled.push_back(scaler.scaleFeatures(raw[i]));
        targets.push_back(scaler.scaleTarget(rawTargets[i]));
    }
    NeuralNetwork constant({3,5,123});
    p=constant.parameters();
    p.b1={5,-5,5,-5,5};
    constant.setParameters(p);
    const auto constCheck=gradientCheck(constant,scaled,targets,true);
    report("constant_feature_target",constCheck);
    expect("all 26 constant-feature gradients agree",constCheck.passed && constCheck.count==26);
    const auto cg=constant.batchLossAndGradients(scaled,targets).gradients;
    bool zeroColumn=true;
    for (const auto& row:cg.dW1) if(row[1]!=0) zeroColumn=false;
    expect("constant standardized feature has zero incoming gradient",zeroColumn);

    NeuralNetwork narrow({1,1,999});
    p=narrow.parameters();
    p.b1={-3};
    narrow.setParameters(p);
    const auto inactiveCheck=gradientCheck(narrow,{{0.2},{0.4},{-0.1},{0.3},{0.5}},
                                            {1,2,3,4,5},true);
    report("inactive_batch",inactiveCheck);
    expect("all 4 inactive-network gradients agree",inactiveCheck.passed && inactiveCheck.count==4);
    return tu::summary();
}
