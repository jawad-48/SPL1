#include "../src/neural_training.h"
#include "test_util.h"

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

static double referencePrediction(const NeuralParameters& p, const Vector& x) {
    double result = p.b2[0];
    for (size_t j = 0; j < p.W1.size(); ++j) {
        double z = p.b1[j];
        for (size_t k = 0; k < x.size(); ++k) z += p.W1[j][k] * x[k];
        if (z > 0) result += p.W2[0][j] * z;
    }
    return result;
}

static double referenceMse(const NeuralRegressor& model, const Matrix& X, const Vector& y) {
    double sum = 0;
    for (size_t i = 0; i < X.size(); ++i) {
        double e = referencePrediction(model.network().parameters(),model.scaler().scaleFeatures(X[i]))
                   - model.scaler().scaleTarget(y[i]);
        sum += e*e;
    }
    return sum / X.size();
}

// Independent scalar implementation for a 1-1-1 model, one epoch, no shuffle.
static NeuralParameters referenceEpoch(const Matrix& rawX, const Vector& rawY,
                                       size_t batchSize, double rate) {
    Standardizer scaler;
    scaler.fit(rawX,rawY);
    NeuralParameters p = NeuralNetwork({1,1,42}).parameters();
    for (size_t start = 0; start < rawX.size(); start += batchSize) {
        size_t end = start + batchSize;
        if (end > rawX.size()) end = rawX.size();
        double gw1=0, gb1=0, gw2=0, gb2=0;
        for (size_t i=start; i<end; ++i) {
            double x = scaler.scaleFeatures(rawX[i])[0];
            double z = p.W1[0][0]*x+p.b1[0];
            double a = z>0?z:0;
            double delta = 2*(p.W2[0][0]*a+p.b2[0]-scaler.scaleTarget(rawY[i]));
            double hidden = z>0?p.W2[0][0]*delta:0;
            gw1 += hidden*x; gb1 += hidden; gw2 += delta*a; gb2 += delta;
        }
        double factor=rate/(end-start);
        p.W1[0][0]-=factor*gw1; p.b1[0]-=factor*gb1;
        p.W2[0][0]-=factor*gw2; p.b2[0]-=factor*gb2;
    }
    return p;
}

static bool nearParams(const NeuralParameters& a,const NeuralParameters& b) {
    return near(a.W1[0][0],b.W1[0][0]) && near(a.b1[0],b.b1[0]) &&
           near(a.W2[0][0],b.W2[0][0]) && near(a.b2[0],b.b2[0]);
}

static void experiment(const char* name, const Matrix& X, const Vector& y, double limit) {
    NeuralRegressor model({1,8,42});
    NeuralTrainingOptions options;
    options.batchSize=16;
    const auto report=model.fit(X,y,options);
    expect("synthetic fit succeeds",report.success && model.isFitted());
    if (!report.success) {
        cout << "SYNTHETIC_FAILURE " << name << " " << report.failure << "\n";
        return;
    }
    double mae=0, mse=0;
    for (size_t i=0;i<X.size();++i) {
        double e=model.predict(X[i])-y[i];
        mae+=abs(e)/X.size(); mse+=e*e/X.size();
    }
    cout << scientific << setprecision(12) << "SYNTHETIC " << name
         << " n=" << X.size() << " epochs=" << report.epochsCompleted
         << " updates=" << report.updates << " rate=" << options.learningRate
         << " batch=" << options.batchSize << " seed=42 shuffle_seed=42 initial=" << report.initialMse
         << " final=" << report.finalMse << " raw_mae=" << mae << " raw_rmse=" << sqrt(mse) << "\n";
    cout << "HISTORY " << name;
    for (int epoch : {0,1,10,100,300,600}) cout << " " << epoch << "=" << report.lossHistory.at(epoch);
    cout << "\n";
    expect("synthetic loss decreases and meets fixed bound",report.finalMse < report.initialMse &&
           report.finalMse < limit);
    expect("synthetic history represents final parameters",near(report.finalMse,referenceMse(model,X,y)));
    expect("synthetic raw RMSE agrees with scaled MSE",near(sqrt(mse),
           sqrt(report.finalMse)*model.scaler().targetStd));
    expect("synthetic exact epochs and updates",report.epochsCompleted==600 && report.updates==1800 &&
           report.lossHistory.size()==601 && report.termination=="max_epochs");
}

int main() {
    const double nan=numeric_limits<double>::quiet_NaN();
    const double inf=numeric_limits<double>::infinity();
    const double huge=numeric_limits<double>::max();
    NeuralNetwork net({2,3,42});
    const NeuralParameters known={{{1,2},{-1,1},{1,-1}}, {1,0,-3}, {{-2,4,3}}, {-1}};
    net.setParameters(known);
    const auto g=net.lossAndGradients({2,-1},1).gradients;
    applyGradient(net,g,0.125);
    const NeuralParameters expected={{{-3,4},{-1,1},{1,-1}}, {-1,0,-3}, {{-1,4,3}}, {0}};
    expect("hand update all four arrays",same(net.parameters(),expected));
    for (double rate : {0.0,-1.0,nan,inf})
        expect("invalid rate rejected",rejects<invalid_argument>([&]{applyGradient(net,g,rate);}));
    NeuralGradients bad=g;
    bad.dW1[0].pop_back();
    expect("invalid hidden gradient rejected",rejects<invalid_argument>([&]{applyGradient(net,bad,0.1);}));
    bad=g; bad.db1.pop_back();
    expect("invalid hidden bias gradient rejected",rejects<invalid_argument>([&]{applyGradient(net,bad,0.1);}));
    bad=g; bad.dW2.clear();
    expect("invalid output gradient rejected",rejects<invalid_argument>([&]{applyGradient(net,bad,0.1);}));
    bad=g; bad.db2.clear();
    expect("invalid output bias rejected",rejects<invalid_argument>([&]{applyGradient(net,bad,0.1);}));
    bad=g; bad.db2[0]=nan;
    expect("NaN gradient rejected",rejects<invalid_argument>([&]{applyGradient(net,bad,0.1);}));
    bad=g; bad.dW2[0][0]=inf;
    expect("infinite gradient rejected",rejects<invalid_argument>([&]{applyGradient(net,bad,0.1);}));
    bad=g; bad.db2[0]=huge;
    expect("gradient product overflow rejected",rejects<overflow_error>([&]{applyGradient(net,bad,2);}));
    expect("all failed updates preserve original arrays",same(net.parameters(),expected));
    NeuralNetwork extreme({1,1,42});
    extreme.setParameters({{{huge}},{0},{{0}},{0}});
    expect("subtraction overflow rejected",rejects<overflow_error>([&]{applyGradient(extreme,
           {{{-huge}},{0},{{0}},{0}},1);}));
    expect("subtraction overflow preserves parameter",extreme.parameters().W1[0][0]==huge);

    Matrix X={{-2},{-1},{0},{1},{2}};
    Vector y={-3,-1,1,3,5};
    NeuralRegressor model({1,1,42});
    expect("untrained predict rejected",rejects<logic_error>([&]{model.predict({0});}));
    expect("untrained scaler rejected",rejects<logic_error>([&]{model.scaler();}));
    NeuralTrainingOptions options;
    options.maxEpochs=1; options.batchSize=2; options.shuffle=false;
    auto report=model.fit(X,y,options);
    expect("partial batch update count",report.success && report.epochsCompleted==1 && report.updates==3);
    expect("partial batch matches independent scalar reference",
           nearParams(model.network().parameters(),referenceEpoch(X,y,2,options.learningRate)));
    expect("history initial and post-epoch",report.lossHistory.size()==2 &&
           report.lossHistory[0]==report.initialMse && report.lossHistory[1]==report.finalMse &&
           near(report.finalMse,referenceMse(model,X,y)));
    expect("stored training-only statistics",model.scaler().featureMean.size()==1 && near(model.scaler().featureMean[0],0) &&
           near(model.scaler().featureStd[0],sqrt(2.0)) && near(model.scaler().targetMean,1) &&
           near(model.scaler().targetStd,sqrt(8.0)));
    expect("raw inference matches independent calculation",near(model.predict({3}),
           referencePrediction(model.network().parameters(),{3/sqrt(2.0)})*sqrt(8.0)+1));
    expect("inference does not refit scaler",model.scaler().featureMean.size()==1 && near(model.scaler().featureMean[0],0) && near(model.scaler().targetMean,1));
    const auto saved=model.network().parameters();
    expect("repeat fit resets deterministic parameters",model.fit(X,y,options).lossHistory==report.lossHistory &&
           same(model.network().parameters(),saved));
    options.batchSize=50;
    report=model.fit(X,y,options);
    expect("full batch one update",report.success && report.updates==1 &&
           nearParams(model.network().parameters(),referenceEpoch(X,y,5,options.learningRate)));
    options.maxEpochs=4; options.batchSize=2; options.shuffle=true;
    NeuralRegressor twin({1,1,42});
    report=model.fit(X,y,options);
    const auto twinReport=twin.fit(X,y,options);
    expect("same seeds and data deterministic",report.success && twinReport.success &&
           report.lossHistory==twinReport.lossHistory && same(model.network().parameters(),twin.network().parameters()));
    expect("epochs and updates exactly counted",report.epochsCompleted==4 && report.updates==12);
    options.shuffleSeed=43;
    expect("different shuffle seed changes training",twin.fit(X,y,options).success &&
           !same(model.network().parameters(),twin.network().parameters()));
    const auto trained=model.network().parameters();
    double prediction=model.predict({0.5});
    options.learningRate=huge;
    auto failure=model.fit(X,y,options);
    expect("numerical failure reported",!failure.success && failure.termination=="numerical_failure" &&
           !failure.failure.empty());
    expect("failed refit preserves trained model and scaler",model.isFitted() &&
           same(model.network().parameters(),trained) && model.predict({0.5})==prediction);
    NeuralRegressor fresh({1,1,42});
    expect("failed first fit remains unfitted",!fresh.fit(X,y,options).success && !fresh.isFitted() &&
           rejects<logic_error>([&]{fresh.predict({1});}));
    options.learningRate=0;
    expect("invalid training rate rejected",rejects<invalid_argument>([&]{model.fit(X,y,options);}));
    options.learningRate=0.02; options.maxEpochs=0;
    expect("invalid epochs rejected",rejects<invalid_argument>([&]{model.fit(X,y,options);}));
    options.maxEpochs=1; options.batchSize=0;
    expect("invalid batch size rejected",rejects<invalid_argument>([&]{model.fit(X,y,options);}));
    options.batchSize=2;
    expect("empty training rejected",rejects<invalid_argument>([&]{model.fit({}, {},options);}));
    expect("invalid training shape rejected",rejects<invalid_argument>([&]{model.fit({{1,2}},{1},options);}));
    expect("target mismatch rejected",rejects<invalid_argument>([&]{model.fit(X,{1},options);}));
    expect("nonfinite training rejected",rejects<invalid_argument>([&]{model.fit({{nan}},{1},options);}));
    expect("invalid fit preserves model",same(model.network().parameters(),trained) && model.predict({0.5})==prediction);

    Matrix samples;
    Vector linear, nonlinear, constant;
    for (int i=-20;i<=20;++i) {
        double x=i/10.0;
        samples.push_back({x});
        linear.push_back(3*x+2);
        nonlinear.push_back(2*abs(x)+1);
        constant.push_back(7);
    }
    experiment("linear",samples,linear,0.02);
    experiment("piecewise",samples,nonlinear,0.03);
    experiment("constant",samples,constant,0.005);
    return tu::summary();
}
