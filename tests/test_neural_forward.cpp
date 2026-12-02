#include "../src/neural_network.h"
#include "test_util.h"

#include <limits>
#include <stdexcept>

using namespace std;
using namespace baseline;
using tu::expect;
using tu::near;

// Small exception helper confined to tests.
template<class Exception, class Operation>
static bool rejects(Operation operation) {
    try { operation(); }
    catch (const Exception&) { return true; }
    return false;
}

static bool same(const NeuralParameters& a, const NeuralParameters& b) {
    return a.W1 == b.W1 && a.b1 == b.b1 && a.W2 == b.W2 && a.b2 == b.b2;
}

static bool sameForward(const ForwardResult& a, const ForwardResult& b) {
    return a.z1 == b.z1 && a.a1 == b.a1 && a.prediction == b.prediction;
}

int main() {
    const double nan = numeric_limits<double>::quiet_NaN();
    const double inf = numeric_limits<double>::infinity();
    const double huge = numeric_limits<double>::max();

    expect("ReLU negative becomes zero", relu(-3.0) == 0);
    expect("ReLU positive unchanged", relu(2.5) == 2.5);
    expect("ReLU zero", relu(0.0) == 0);
    expect("ReLU vector elementwise", relu(Vector{-2,0,3}) == Vector{0,0,3});
    expect("ReLU scalar NaN rejected", rejects<invalid_argument>([&]{ relu(nan); }));
    expect("ReLU scalar infinity rejected", rejects<invalid_argument>([&]{ relu(inf); }));
    expect("ReLU negative infinity rejected", rejects<invalid_argument>([&]{ relu(-inf); }));
    expect("ReLU vector nonfinite rejected", rejects<invalid_argument>([&]{ relu(Vector{1,nan}); }));
    expect("ReLU empty vector rejected", rejects<invalid_argument>([]{ relu(Vector{}); }));

    // Independent hand calculation:
    // x=(2,-1); z1=(2-2+1, -2-1, 2+1-3)=(1,-3,0).
    // a1=(1,0,0); output=-2*1+4*0+3*0-1=-3.
    NeuralNetwork net({2,3,42});
    const NeuralParameters known = {{{1,2},{-1,1},{1,-1}}, {1,0,-3},
                                    {{-2,4,3}}, {-1}};
    net.setParameters(known);
    const ForwardResult first = net.forward({2,-1});
    expect("known parameters installed", same(net.parameters(), known));
    expect("hidden preactivation by hand", first.z1 == Vector{1,-3,0});
    expect("active inactive and zero neurons", first.a1 == Vector{1,0,0});
    expect("negative linear output retained", first.prediction == -3);
    expect("intermediate shape for configurable network", first.z1.size() == 3 && first.a1.size() == 3);
    expect("repeat forward identical", sameForward(first,net.forward({2,-1})));

    // x=(0,2); z1=(5,2,-5); a1=(5,2,0); output=-10+8-1=-3.
    // x=(0,1); z1=(3,1,-4); a1=(3,1,0); output=-6+4-1=-3.
    // x=(0,-1); z1=(-1,-1,-2); a1=(0,0,0); output=-1.
    const ForwardResult inactive = net.forward({0,-1});
    expect("changed input changes output", inactive.prediction == -1 && inactive.prediction != first.prediction);
    expect("all hidden neurons inactive leaves output bias", inactive.a1 == Vector{0,0,0});
    expect("positive output not clipped", net.forward({-2,0}).prediction == 7);
    expect("forward leaves weights and biases unchanged", same(net.parameters(),known));
    expect("wrong input length rejected", rejects<invalid_argument>([&]{ net.forward({1}); }));
    expect("empty input rejected", rejects<invalid_argument>([&]{ net.forward({}); }));
    expect("NaN input rejected", rejects<invalid_argument>([&]{ net.forward({nan,0}); }));
    expect("infinite input rejected", rejects<invalid_argument>([&]{ net.forward({0,inf}); }));

    NeuralParameters bad = known;
    bad.W1.pop_back();
    expect("hidden row count rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.W1[0].pop_back();
    expect("ragged hidden weights rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.W1 = {{1},{2},{3}};
    expect("hidden column count rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.W2.push_back({1,2,3});
    expect("output row count rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.W2[0].pop_back();
    expect("output column count rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.b1.pop_back();
    expect("hidden bias count rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.b2.clear();
    expect("output bias count rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.W1[0][0] = nan;
    expect("NaN weight rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.W2[0][0] = inf;
    expect("infinite output weight rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.b1[0] = inf;
    expect("infinite hidden bias rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    bad = known; bad.b2[0] = nan;
    expect("NaN output bias rejected", rejects<invalid_argument>([&]{ net.setParameters(bad); }));
    expect("invalid replacement preserves prior network", same(net.parameters(),known) &&
           sameForward(first,net.forward({2,-1})));

    NeuralNetwork extreme({1,1,0});
    extreme.setParameters({{{huge}}, {0}, {{1}}, {0}});
    expect("hidden product overflow rejected", rejects<overflow_error>([&]{ extreme.forward({2}); }));
    extreme.setParameters({{{huge}}, {huge}, {{1}}, {0}});
    expect("hidden bias addition overflow rejected", rejects<overflow_error>([&]{ extreme.forward({1}); }));
    extreme.setParameters({{{1}}, {0}, {{huge}}, {0}});
    expect("output product overflow rejected", rejects<overflow_error>([&]{ extreme.forward({2}); }));
    extreme.setParameters({{{1}}, {0}, {{huge}}, {huge}});
    expect("output bias addition overflow rejected", rejects<overflow_error>([&]{ extreme.forward({1}); }));

    // Fit a synthetic training scaler: input mean (10,20), SD (2,4),
    // target mean 50, SD 10. Raw (14,16) -> (2,-1) -> -3 -> 20.
    Standardizer scaler;
    scaler.fit({{8,16},{12,24}}, {40,60});
    expect("raw prediction uses fitted scaler and inverse transform", net.predictRaw({14,16},scaler) == 20);
    expect("raw inference does not refit scaler", scaler.featureMean == Vector{10,20} &&
           scaler.featureStd == Vector{2,4} && scaler.targetMean == 50 && scaler.targetStd == 10);
    expect("raw inference preserves parameters", same(net.parameters(),known));
    Standardizer unfitted;
    expect("unfitted raw scaler rejected", rejects<logic_error>([&]{ net.predictRaw({14,16},unfitted); }));
    Standardizer wrong;
    wrong.fit({{1},{2}}, {1,2});
    expect("wrong scaler dimensions rejected", rejects<invalid_argument>([&]{ net.predictRaw({1},wrong); }));
    expect("raw NaN rejected", rejects<invalid_argument>([&]{ net.predictRaw({nan,16},scaler); }));
    scaler.targetStd = huge;
    expect("inverse target overflow rejected", rejects<overflow_error>([&]{ net.predictRaw({14,16},scaler); }));

    NeuralNetwork standard;
    const auto defaultResult = standard.forward(Vector(6,0));
    expect("default 6-8-1 forward dimensions", defaultResult.z1 == Vector(8,0) &&
           defaultResult.a1 == Vector(8,0) && defaultResult.prediction == 0);
    expect("default deterministic forward", sameForward(standard.forward({1,2,3,4,5,6}),
           NeuralNetwork().forward({1,2,3,4,5,6})));
    net.initialize({2,3,42});
    expect("reinitialize replaces manually installed parameters", same(net.parameters(),NeuralNetwork({2,3,42}).parameters()));

    return tu::summary();
}
