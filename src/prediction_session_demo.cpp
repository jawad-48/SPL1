#include "prediction_session.h"
#include <iomanip>
#include <iostream>

using namespace std;
using namespace baseline;

static void display(const PredictionSnapshot& snap) {
    cout<<(snap.source==ObservationSource::Historical?"historical":"manual")
        <<" frame="<<snap.framesAccepted<<" origin="<<dp::formatTimestamp(snap.originTime)
        <<" target="<<dp::formatTimestamp(snap.targetTime)<<" horizon="<<snap.horizonSteps*5
        <<" method="<<(snap.method==ForecastMethod::NeuralNetwork?"NN":
                      snap.method==ForecastMethod::LinearRegression?"LR":"persistence")<<'\n';
    size_t available=0;
    for(size_t s=0;s<snap.predictions.size();++s) {
        const auto& p=snap.predictions[s];
        cout<<"  "<<p.sensorId<<" window="<<snap.step.windows[s].count<<" ";
        if(p.available) {cout<<p.speedMph<<" mph"; ++available;}
        else cout<<"unavailable: "<<p.reason;
        cout<<'\n';
    }
    cout<<"  available="<<available<<'\n';
}

int main() {
    try {
        cout<<"Historical replay and illustrative manual inputs; neither is live traffic\n";
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        const SessionModels models(series);
        const auto& f=models.forecaster();
        cout<<fixed<<setprecision(4);
        PredictionSession historical(f,{ForecastMethod::NeuralNetwork,3,100},series,series.rows()-8);
        while(historical.state()!=SessionState::Ended) {
            for(const auto& snap:historical.advanceElapsed(200)) display(snap);
        }
        if(historical.framesAccepted()!=8 || historical.advance())
            throw logic_error("historical termination mismatch");
        cout<<"SESSION_HISTORICAL_END frames="<<historical.framesAccepted()<<'\n';
        historical.resetHistorical(series.rows()-8);
        auto first=historical.advance();
        if(!first || first->framesAccepted!=1 || first->step.windows[0].count!=1)
            throw logic_error("historical reset mismatch");
        cout<<"SESSION_HISTORICAL_RESET frames="<<historical.framesAccepted()<<'\n';

        PredictionSession manual(f,{ForecastMethod::LinearRegression,6,1000});
        long long start;
        if(!dp::parseTimestamp("2026-12-04 10:00:00",start)) throw logic_error("example time");
        for(int row=0;row<14;++row) {
            const string timestamp=dp::formatTimestamp(start+row*300);
            if(row==7) {
                auto rejected=manual.submitText(timestamp,"R1=30 R2=40 R3=50 R4=45 R5=60 R6=bad");
                if(rejected.accepted || manual.framesAccepted()!=7 ||
                   manual.latest()->originTime!=start+6*300)
                    throw logic_error("manual rejection changed session");
                cout<<"SESSION_MANUAL_REJECT unchanged_frames="<<manual.framesAccepted()
                    <<" reason="<<rejected.reason<<'\n';
            }
            ostringstream line;
            line<<"R1="<<30+row<<" R2="<<40+row<<" R3="<<50+row<<" R4=";
            if(row==6) line<<"X"; else line<<45+row;
            line<<" R5="<<60+row<<" R6="<<70-row;
            auto result=manual.submitText(timestamp,line.str());
            if(!result.accepted || !result.snapshot) throw runtime_error(result.reason);
            display(*result.snapshot);
        }
        if(!manual.latest()->predictions[3].available)
            throw logic_error("missing sensor did not recover");
        cout<<"SESSION_MANUAL_RECOVERED frames="<<manual.framesAccepted()<<'\n';
        manual.resetManual();
        if(manual.latest() || manual.state()!=SessionState::Empty || !manual.modelsReady())
            throw logic_error("manual reset mismatch");
        cout<<"SESSION_DEMO_COMPLETE historical=8 manual=14 models_ready=true\n";
        return 0;
    } catch(const exception& e) {
        cerr<<"SESSION_DEMO_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
