#include "neural_experiment.h"
#include <stdexcept>
#include <cmath>

using namespace std;

namespace baseline {

static void checkSample(const Sample& s,const SplitBoundaries& split,int horizon,bool validation) {
    if(s.x.size()!=6 || s.originRow<5 || s.originRow>=s.targetRow ||
       s.targetRow-s.originRow!=static_cast<size_t>(horizon) ||
       (validation ? (s.targetRow<split.trainEnd || s.targetRow>=split.validationEnd ||
                       s.originRow<split.trainEnd-1) : s.targetRow>=split.trainEnd))
        throw invalid_argument("sample outside allowed training/validation boundaries");
}

static void extract(const vector<Sample>& samples,const SplitBoundaries& split,int horizon,
                    bool validation,Matrix& X,Vector& y) {
    X.reserve(samples.size()); y.reserve(samples.size());
    size_t previous=0;
    for(const Sample& s:samples) {
        checkSample(s,split,horizon,validation);
        if(!X.empty() && s.targetRow<=previous)
            throw invalid_argument("samples must be in chronological order");
        X.push_back(s.x); y.push_back(s.y);
        previous=s.targetRow;
    }
}

NeuralSelectionResult trainTrafficCandidates(const vector<Sample>& train,
                                             const vector<Sample>& validation,
                                             const SplitBoundaries& split,int horizon) {
    if((horizon!=3 && horizon!=6) || split.trainEnd==0 ||
       split.validationEnd<=split.trainEnd || split.validationEnd>=split.rows)
        throw invalid_argument("invalid experiment horizon or split");
    Matrix X,VX; Vector y,vy;
    extract(train,split,horizon,false,X,y);
    extract(validation,split,horizon,true,VX,vy);
    return selectNeuralCandidate(X,y,VX,vy,frozenCandidates());
}

Metrics scoreNeuralValidation(const FrozenNeuralModel& model,const vector<Sample>& validation,
                               const SplitBoundaries& split,MetricAccumulator& pooled,
                               size_t& nonpositive) {
    MetricAccumulator local;
    nonpositive=0;
    for(const Sample& s:validation) {
        checkSample(s,split,model.info.horizon,true);
        double prediction=model.predict(s.x);
        local.add(prediction,s.y);
        pooled.add(prediction,s.y);
        if(prediction<=0) ++nonpositive;
    }
    return local.result();
}

} // namespace baseline
