#include "../src/math_utils.h"
#include "../src/linear_regression.h"
#include "test_util.h"
#include <limits>
#include <stdexcept>

using namespace std;
using namespace baseline;
using tu::expect;
using tu::near;

// Tiny test helper; templates are confined to the test code.
template<class Exception, class Operation>
static bool rejects(Operation operation) {
    try { operation(); }
    catch (const Exception&) { return true; }
    return false;
}

int main() {
    const Vector a = {1, 2, 3}, b = {4, -1, 2};
    const Matrix A = {{1, 2, 3}, {4, 5, 6}};
    const Matrix B = {{7, 8}, {9, 10}, {11, 12}};
    expect("vector addition", add(a,b) == Vector{5,1,5});
    expect("vector subtraction", subtract(a,b) == Vector{-3,3,1});
    expect("scalar multiplication", scale(a,-2) == Vector{-2,-4,-6});
    expect("dot product", dot(a,b) == 8);
    expect("matrix-vector multiplication", matrixVector(A,{1,0,-1}) == Vector{-2,-2});
    expect("matrix multiplication", multiply(A,B) == Matrix{{58,64},{139,154}});
    expect("transpose rectangular matrix", transpose(A) == Matrix{{1,4},{2,5},{3,6}});
    expect("outer product", outerProduct({2,-1},{3,4,5}) == Matrix{{6,8,10},{-3,-4,-5}});
    expect("mean", mean({2,4,6,8}) == 5);
    expect("population variance", populationVariance({2,4,6,8}) == 5);
    expect("standard deviation", near(standardDeviation({2,4,6,8}), sqrt(5.0)));
    expect("one element variance", populationVariance({9}) == 0);
    expect("constant mean exact", mean(Vector(10000, 70)) == 70);
    expect("constant variance zero", populationVariance(Vector(10000, 70)) == 0);

    Standardizer sc;
    expect("unfitted scaler rejects inference", rejects<logic_error>([&]{ sc.scaleTarget(3); }));
    sc.fit({{1,10},{3,10},{5,10}}, {2,4,6});
    const double sd = sqrt(8.0/3);
    expect("stored feature statistics", sc.featureMean == Vector{3,10} && near(sc.featureStd[0],sd));
    expect("constant feature scale one", sc.featureStd[1] == 1 && sc.scaleFeatures({3,10}) == Vector{0,0});
    expect("feature scale hand calculation", near(sc.scaleFeatures({5,10})[0],2/sd));
    expect("target scale hand calculation", near(sc.scaleTarget(6),2/sd));
    expect("inverse target hand calculation", near(sc.inverseTarget(2/sd),6));
    expect("new data uses training statistics", near(sc.scaleTarget(100),96/sd) && sc.targetMean == 4);
    expect("target round trip", near(sc.inverseTarget(sc.scaleTarget(27)),27));
    expect("scalar and vector transforms agree", sc.scaleFeature(5,0) == sc.scaleFeatures({5,10})[0]);
    expect("wrong feature length", rejects<invalid_argument>([&]{ sc.scaleFeatures({1}); }));
    expect("invalid feature index", rejects<invalid_argument>([&]{ sc.scaleFeature(1,2); }));
    sc.fit({{1},{1}}, {7,7});
    expect("constant target scale one", sc.targetStd == 1 && sc.scaleTarget(7) == 0 && sc.inverseTarget(2) == 9);
    expect("bad refit rejected", rejects<invalid_argument>([&]{ sc.fit({{1},{2}}, {1}); }));
    expect("failed refit invalidates scaler", !sc.isFitted() && rejects<logic_error>([&]{ sc.inverseTarget(0); }));

    const double inf = numeric_limits<double>::infinity();
    const double nan = numeric_limits<double>::quiet_NaN();
    const double huge = numeric_limits<double>::max();
    expect("empty vector", rejects<invalid_argument>([]{ mean({}); }));
    expect("empty matrix", rejects<invalid_argument>([]{ transpose({}); }));
    expect("empty matrix row", rejects<invalid_argument>([]{ transpose({{}}); }));
    expect("ragged matrix", rejects<invalid_argument>([]{ transpose({{1},{2,3}}); }));
    expect("vector mismatch", rejects<invalid_argument>([]{ dot({1},{2,3}); }));
    expect("matrix-vector mismatch", rejects<invalid_argument>([]{ matrixVector({{1,2}},{1}); }));
    expect("matrix-matrix mismatch", rejects<invalid_argument>([]{ multiply({{1,2}},{{1,2}}); }));
    expect("NaN input", rejects<invalid_argument>([&]{ dot({nan},{1}); }));
    expect("infinite matrix value", rejects<invalid_argument>([&]{ transpose({{inf}}); }));
    expect("infinite factor", rejects<invalid_argument>([&]{ scale({1},inf); }));
    expect("vector addition overflow", rejects<overflow_error>([&]{ add({huge},{huge}); }));
    expect("dot overflow", rejects<overflow_error>([&]{ dot({huge},{2}); }));
    expect("matrix overflow", rejects<overflow_error>([&]{ multiply({{huge}},{{2}}); }));
    expect("variance overflow", rejects<overflow_error>([&]{ populationVariance({huge,-huge}); }));
    sc.fit({{1},{2}}, {3,4});
    expect("NaN target inference", rejects<invalid_argument>([&]{ sc.scaleTarget(nan); }));
    sc.targetStd = 0;
    expect("corrupted zero scale rejected", rejects<invalid_argument>([&]{ sc.inverseTarget(1); }));
    sc.targetStd = 2;
    expect("inverse scale overflow", rejects<overflow_error>([&]{ sc.inverseTarget(huge); }));
    Vector weights = {123};
    double bias = 456;
    expect("OLS overflow fails without replacing output", !solveNormalEquation({{huge},{-huge}}, {1,2}, weights,bias) &&
           weights == Vector{123} && bias == 456);
    return tu::summary();
}
