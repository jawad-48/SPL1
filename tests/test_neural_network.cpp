#include "../src/neural_network.h"
#include "test_util.h"

#include <cmath>
#include <limits>
#include <stdexcept>

using namespace std;
using namespace baseline;
using tu::expect;
using tu::near;

static bool same(const NeuralParameters& a, const NeuralParameters& b) {
    return a.W1 == b.W1 && a.b1 == b.b1 && a.W2 == b.W2 && a.b2 == b.b2;
}

static bool shape(const NeuralParameters& p, size_t inputs, size_t hidden) {
    if (p.W1.size() != hidden || p.b1.size() != hidden ||
        p.W2.size() != 1 || p.b2.size() != 1) return false;
    for (const Vector& row : p.W1)
        if (row.size() != inputs) return false;
    return p.W2[0].size() == hidden;
}

static bool bounded(const Matrix& weights, double limit) {
    for (const Vector& row : weights) {
        for (double weight : row) {
            if (!isfinite(weight) || abs(weight) > limit) return false;
        }
    }
    return true;
}

static bool invalidConfig(NeuralNetwork& net, const NeuralConfig& config) {
    try { net.initialize(config); }
    catch (const invalid_argument&) { return true; }
    return false;
}

int main() {
    NeuralNetwork net;
    const NeuralParameters initial = net.parameters();
    expect("default architecture and seed", net.config().inputSize == 6 &&
           net.config().hiddenSize == 8 && net.config().seed == 42);
    expect("default parameter dimensions", shape(initial, 6, 8));
    expect("65 trainable parameters", net.parameterCount() == 65);
    expect("hidden biases zero", initial.b1 == Vector(8,0.0));
    expect("output bias zero", initial.b2 == Vector{0.0});
    expect("He hidden weights finite and in [-1,1]", bounded(initial.W1,1.0));
    expect("Glorot output weights finite and in bounds", bounded(initial.W2,sqrt(2.0/3.0)));
    expect("hidden rows break symmetry", initial.W1[0] != initial.W1[1]);
    expect("same seed and architecture identical", same(initial, NeuralNetwork().parameters()));
    NeuralNetwork other({6,8,43});
    expect("different seed changes weights", initial.W1 != other.parameters().W1 &&
           initial.W2 != other.parameters().W2);

    net.initialize({3,4,17});
    expect("configurable architecture", shape(net.parameters(),3,4));
    expect("3-4-1 parameter count 21", net.parameterCount() == 21);
    expect("configurable hidden scale", bounded(net.parameters().W1,sqrt(2.0)));
    expect("configurable output scale", bounded(net.parameters().W2,sqrt(6.0/5.0)));
    expect("reinitialize matches fresh instance", same(net.parameters(),NeuralNetwork({3,4,17}).parameters()));
    const NeuralParameters saved = net.parameters();
    expect("zero input rejected", invalidConfig(net,{0,4,17}));
    expect("negative hidden rejected", invalidConfig(net,{3,-1,17}));
    expect("zero hidden rejected", invalidConfig(net,{3,0,17}));
    expect("negative input rejected", invalidConfig(net,{-1,4,17}));
    expect("oversized input rejected", invalidConfig(net,{1025,4,17}));
    expect("oversized hidden rejected", invalidConfig(net,{3,1025,17}));
    expect("extreme dimension rejected before allocation",
           invalidConfig(net,{numeric_limits<int>::max(),4,17}));
    expect("invalid reinitialization preserves old configuration and weights",
           net.config().inputSize == 3 && net.config().hiddenSize == 4 &&
           net.config().seed == 17 && same(saved,net.parameters()));
    net.initialize({1,1,0});
    expect("minimum architecture and seed zero", shape(net.parameters(),1,1) &&
           net.parameterCount() == 4 && bounded(net.parameters().W1,sqrt(6.0)));
    net.initialize({6,8,42});
    expect("reset restores original parameters", same(initial,net.parameters()));

    // Pool independent seeded draws to check initialization scale, not the
    // noisy empirical variance of a single tiny layer.
    Vector hiddenDraws, outputDraws;
    for (uint32_t seed = 0; seed < 512; ++seed) {
        NeuralNetwork sample({6,8,seed});
        for (const Vector& row : sample.parameters().W1)
            for (double weight : row) hiddenDraws.push_back(weight);
        for (double weight : sample.parameters().W2[0]) outputDraws.push_back(weight);
    }
    expect("hidden draw mean close to zero", abs(mean(hiddenDraws)) < 0.03);
    expect("hidden variance close to 1/3", near(populationVariance(hiddenDraws),1.0/3.0,0.02));
    expect("output draw mean close to zero", abs(mean(outputDraws)) < 0.04);
    expect("output variance close to 2/9", near(populationVariance(outputDraws),2.0/9.0,0.025));

    // The shared scaler remains independent of neural parameter initialization.
    Standardizer scaler;
    scaler.fit({{1,2,3,4,5,6},{3,4,5,6,7,8}}, {10,14});
    expect("shared scaler produces six inputs", scaler.scaleFeatures({2,3,4,5,6,7}) == Vector(6,0.0));
    expect("initialization does not change training statistics", scaler.targetMean == 12 &&
           scaler.targetStd == 2 && same(initial,net.parameters()));

    return tu::summary();
}
