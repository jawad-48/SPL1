#include "../src/neural_training.h"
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
    return a.W1==b.W1 && a.b1==b.b1 && a.W2==b.W2 && a.b2==b.b2;
}

static double rawMse(const NeuralRegressor& model, const Matrix& X, const Vector& y) {
    double total=0;
    for (size_t i=0;i<X.size();++i) {
        double e=model.predict(X[i])-y[i];
        total+=e*e;
    }
    return total/X.size();
}

static void printReport(const char* name, const NeuralTrainingReport& r) {
    cout << scientific << setprecision(12) << "VALIDATION " << name
         << " epochs=" << r.epochsCompleted << " updates=" << r.updates
         << " best_epoch=" << r.bestEpoch << " selected_epoch=" << r.selectedEpoch
         << " reason=" << r.termination << " initial_train=" << r.initialMse
         << " initial_val=" << r.initialValidationMse
         << " executed_train=" << r.lossHistory.back()
         << " executed_val=" << r.validationHistory.back()
         << " selected_train=" << r.finalMse << " selected_val=" << r.finalValidationMse << "\n";
    for (size_t i=0;i<r.lossHistory.size();++i)
        cout << "VAL_HISTORY " << name << " epoch=" << i << " train=" << r.lossHistory[i]
             << " val=" << r.validationHistory[i] << "\n";
}

int main() {
    Matrix X={{-2},{-1},{0},{1},{2}};
    Vector y={-3,-1,1,3,5};
    Matrix VX={{-1.5},{0.5},{1.5}};
    NeuralConfig config={1,8,42};
    NeuralTrainingOptions opt;
    opt.maxEpochs=8; opt.batchSize=2; opt.shuffle=true;
    NeuralValidationOptions stop={0,0};
    NeuralRegressor model(config);

    // Construct a checkpoint fixture with validation labels equal to the
    // predictions of an independently fitted two-epoch training-only model.
    // This is deliberately engineered for restoration testing, not accuracy.
    NeuralRegressor epochTwo(config);
    auto two=opt; two.maxEpochs=2;
    expect("reference two-epoch fit succeeds",epochTwo.fit(X,y,two).success);
    Vector vy;
    for (const auto& row:VX) vy.push_back(epochTwo.predict(row));
    auto r=model.fit(X,y,VX,vy,opt,stop);
    expect("validation fit succeeds",r.success && model.isFitted());
    expect("maximum epochs with patience disabled",r.epochsCompleted==8 && r.updates==24 &&
           r.termination=="max_epochs");
    expect("paired histories include epoch zero",r.lossHistory.size()==9 && r.validationHistory.size()==9 &&
           r.initialMse==r.lossHistory[0] && r.initialValidationMse==r.validationHistory[0]);
    expect("best epoch is two",r.bestEpoch==2 && r.selectedEpoch==2);
    expect("all four checkpoint arrays restored",same(model.network().parameters(),epochTwo.network().parameters()));
    expect("selected train and validation loss recalculated",r.finalMse==r.lossHistory[2] &&
           r.finalValidationMse==r.validationHistory[2] && r.bestValidationMse==r.finalValidationMse);
    expect("restoration differs from executed end",r.validationHistory.back()>r.finalValidationMse &&
           r.lossHistory.back()<r.finalMse);
    expect("training statistics independent of validation",model.scaler().featureMean==epochTwo.scaler().featureMean &&
           model.scaler().featureStd==epochTwo.scaler().featureStd &&
           model.scaler().targetMean==epochTwo.scaler().targetMean &&
           model.scaler().targetStd==epochTwo.scaler().targetStd);
    double sd=model.scaler().targetStd;
    expect("raw and standardized selected validation loss agree",near(rawMse(model,VX,vy)/(sd*sd),r.finalValidationMse));
    printReport("checkpoint",r);

    // Replay each epoch independently without validation to verify that
    // validation never influences updates, including deterministic shuffling.
    bool samePath=true, correctValidation=true;
    NeuralRegressor independent(config);
    Standardizer initialScaler;
    initialScaler.fit(X,y);
    NeuralNetwork initial(config);
    double initialVal=0;
    for (size_t i=0;i<VX.size();++i) {
        double e=initial.predictRaw(VX[i],initialScaler)-vy[i];
        initialVal+=e*e/VX.size();
    }
    correctValidation=near(initialVal/(sd*sd),r.validationHistory[0]);
    for (int e=1;e<=8;++e) {
        auto options=opt; options.maxEpochs=e;
        auto ref=independent.fit(X,y,options);
        samePath=samePath && ref.success && ref.finalMse==r.lossHistory[e] && ref.selectedEpoch==e &&
                 ref.bestEpoch==-1 && ref.validationHistory.empty();
        correctValidation=correctValidation && near(rawMse(independent,VX,vy)/(sd*sd),r.validationHistory[e]);
    }
    expect("each training epoch identical without validation",samePath);
    expect("independent raw loss at every epoch agrees",correctValidation);
    expect("executed final model differs from restored model",!same(independent.network().parameters(),model.network().parameters()));
    NeuralRegressor twin(config);
    auto twinReport=twin.fit(X,y,VX,vy,opt,stop);
    expect("validation training deterministic",twinReport.lossHistory==r.lossHistory &&
           twinReport.validationHistory==r.validationHistory && same(twin.network().parameters(),model.network().parameters()));

    auto early=model.fit(X,y,VX,vy,opt,{2,0});
    expect("patience two stops two epochs after exact best",early.success && early.bestEpoch==2 &&
           early.epochsCompleted==4 && early.updates==12 && early.termination=="early_stopping");
    expect("early checkpoint identical to reference",same(model.network().parameters(),epochTwo.network().parameters()));
    auto threshold=model.fit(X,y,VX,vy,opt,{3,1e6});
    expect("minimum meaningful improvement counts patience separately",threshold.epochsCompleted==3 &&
           threshold.bestEpoch==2 && threshold.selectedEpoch==2 && threshold.termination=="early_stopping");
    expect("small improvement still saved as strict best",same(model.network().parameters(),epochTwo.network().parameters()));
    // First improvement is <0.9, but cumulative improvement at epoch 2
    // exceeds 0.9. Patience must reset at epoch 2 and stop at epoch 4.
    auto cumulative=model.fit(X,y,VX,vy,opt,{2,0.9});
    expect("cumulative small improvements reset patience",cumulative.success &&
           cumulative.epochsCompleted==4 && cumulative.selectedEpoch==2 &&
           cumulative.initialValidationMse-cumulative.validationHistory[1]<0.9 &&
           cumulative.validationHistory[1]-cumulative.validationHistory[2]<0.9 &&
           cumulative.initialValidationMse-cumulative.validationHistory[2]>=0.9);
    expect("cumulative checkpoint matches independent reference",
           same(model.network().parameters(),epochTwo.network().parameters()));
    printReport("cumulative",cumulative);
    printReport("early",early);
    printReport("threshold",threshold);

    NeuralRegressor flat(config);
    auto tie=flat.fit({{0},{0}},{7,7},{{0}},{7},opt,{3,0});
    expect("epoch zero eligible and exact ties retain earliest",tie.success && tie.bestEpoch==0 &&
           tie.selectedEpoch==0 && tie.epochsCompleted==3 && tie.finalValidationMse==0 &&
           same(flat.network().parameters(),initial.parameters()));
    expect("constant scaler and raw prediction",flat.scaler().targetStd==1 && flat.predict({0})==7);

    // Fixed conflicting validation relationship (distribution shift), not a
    // claim of naturally occurring overfitting or held-out generalization.
    Vector opposite={4,0,-2};
    auto longer=opt; longer.maxEpochs=40;
    auto conflict=model.fit(X,y,VX,opposite,longer,{0,0});
    bool diverged=false;
    for (size_t i=1;i<conflict.lossHistory.size();++i)
        if (conflict.lossHistory[i]<conflict.lossHistory[i-1] &&
            conflict.validationHistory[i]>conflict.validationHistory[i-1]) diverged=true;
    expect("conflicting validation shows training improvement and validation deterioration",conflict.success && diverged);
    expect("selected epoch equals independent earliest minimum",conflict.bestEpoch==
           distance(conflict.validationHistory.begin(),min_element(conflict.validationHistory.begin(),conflict.validationHistory.end())));
    printReport("conflicting",conflict);

    const auto saved=model.network().parameters();
    const double savedPrediction=model.predict({1});
    const double nan=numeric_limits<double>::quiet_NaN();
    const double inf=numeric_limits<double>::infinity();
    const double huge=numeric_limits<double>::max();
    expect("empty validation rejected",rejects<invalid_argument>([&]{model.fit(X,y,{}, {},opt,stop);}));
    expect("wrong validation width rejected",rejects<invalid_argument>([&]{model.fit(X,y,{{1,2}},{1},opt,stop);}));
    expect("ragged validation rejected",rejects<invalid_argument>([&]{model.fit(X,y,{{1},{2,3}},{1,2},opt,stop);}));
    expect("mismatched validation targets rejected",rejects<invalid_argument>([&]{model.fit(X,y,VX,{1},opt,stop);}));
    expect("NaN validation feature rejected",rejects<invalid_argument>([&]{model.fit(X,y,{{nan}},{1},opt,stop);}));
    expect("infinite validation target rejected",rejects<invalid_argument>([&]{model.fit(X,y,{{1}},{inf},opt,stop);}));
    expect("negative patience rejected",rejects<invalid_argument>([&]{model.fit(X,y,VX,vy,opt,{-1,0});}));
    expect("invalid minimum improvement rejected",rejects<invalid_argument>([&]{model.fit(X,y,VX,vy,opt,{1,-1});}) &&
           rejects<invalid_argument>([&]{model.fit(X,y,VX,vy,opt,{1,nan});}) &&
           rejects<invalid_argument>([&]{model.fit(X,y,VX,vy,opt,{1,inf});}));
    auto fail=model.fit(X,y,{{1}},{huge},opt,stop);
    expect("validation numerical failure reported without publishing",!fail.success &&
           fail.selectedEpoch==-1 && fail.termination=="numerical_failure" && !fail.failure.empty());
    expect("failed fits preserve model and scaler",same(saved,model.network().parameters()) && model.predict({1})==savedPrediction);
    NeuralRegressor fresh(config);
    expect("failed first validation fit remains unfitted",!fresh.fit(X,y,{{1}},{huge},opt,stop).success && !fresh.isFitted());

    NeuralCandidate a{config,opt,stop};
    NeuralCandidate b=a; b.config.hiddenSize=4;
    NeuralCandidate bad=a; bad.training.learningRate=huge;
    auto selection=selectNeuralCandidate(X,y,VX,vy,{a,b,a,bad});
    expect("selection reports all candidates including failure",selection.reports.size()==4 &&
           selection.reports[0].success && selection.reports[1].success && !selection.reports[3].success);
    int expected=selection.reports[1].finalValidationMse<selection.reports[0].finalValidationMse?1:0;
    expect("validation-only candidate selection and first tie",selection.selectedIndex==expected &&
           selection.model.isFitted() && near(rawMse(selection.model,VX,vy)/(sd*sd),
           selection.reports[expected].finalValidationMse));
    auto allBad=selectNeuralCandidate(X,y,VX,vy,{bad});
    expect("all numerical failures produce no selected model",allBad.selectedIndex==-1 && !allBad.model.isFitted());
    expect("empty candidate list rejected",rejects<invalid_argument>([&]{selectNeuralCandidate(X,y,VX,vy,{});}));
    cout << "CANDIDATES selected=" << selection.selectedIndex << " val0=" << selection.reports[0].finalValidationMse
         << " val1=" << selection.reports[1].finalValidationMse << " val2=" << selection.reports[2].finalValidationMse << "\n";
    // A constant feature/target with changing validation statistics must not
    // affect scaling; exercise repeated fitting and raw inference.
    NeuralRegressor mixed({2,4,17});
    auto fit=mixed.fit({{1,7},{2,7},{3,7}},{9,9,9},
                       {{100,99},{200,99}},{9,9},opt,{0,0});
    expect("constant feature and target fit with validation",fit.success &&
           mixed.scaler().featureStd[1]==1 && mixed.scaler().targetStd==1 &&
           near(mixed.scaler().featureMean[0],2) && mixed.scaler().featureMean[1]==7 &&
           mixed.scaler().targetMean==9 && isfinite(mixed.predict({2,7})));
    auto snapshot=mixed.network().parameters();
    double raw=mixed.predict({2,7});
    auto repeat=mixed.fit({{1,7},{2,7},{3,7}},{9,9,9},
                          {{100,99},{200,99}},{9,9},opt,{0,0});
    expect("constant-feature validation refit deterministic",repeat.success &&
           repeat.validationHistory==fit.validationHistory && same(snapshot,mixed.network().parameters()) &&
           raw==mixed.predict({2,7}));
    return tu::summary();
}
