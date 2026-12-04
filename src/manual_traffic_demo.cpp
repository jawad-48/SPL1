#include "manual_traffic_input.h"
#include <iomanip>
#include <iostream>

using namespace std;
using namespace baseline;

int main() {
    try {
        cout<<"Manual user-supplied traffic simulation (not live or historical measurements)\n";
        cout<<"Choose method: persistence, lr, nn; then horizon: 15 or 30 minutes\n";
        string methodText,horizonText;
        if(!getline(cin,methodText) || !getline(cin,horizonText))
            throw runtime_error("missing method or horizon");
        methodText=dp::trim(methodText);
        horizonText=dp::trim(horizonText);
        ForecastMethod method;
        if(methodText=="persistence") method=ForecastMethod::Persistence;
        else if(methodText=="lr") method=ForecastMethod::LinearRegression;
        else if(methodText=="nn") method=ForecastMethod::NeuralNetwork;
        else throw invalid_argument("unknown method");
        if(horizonText!="15" && horizonText!="30") throw invalid_argument("horizon must be 15 or 30");
        int horizon=horizonText=="15"?3:6;
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        WindowForecaster forecaster;
        forecaster.prepare(series);
        ManualTrafficInput session;
        optional<SimulationStep> last;
        while(session.framesAccepted()<6) {
            cout<<"Frame "<<session.framesAccepted()+1<<"/6: timestamp YYYY-MM-DD HH:MM:SS\n";
            string timestamp,line;
            if(!getline(cin,timestamp)) throw runtime_error("input ended before six accepted frames");
            cout<<"Six sensor=speed entries in mph; use X for missing (R1 through R6 or sensor IDs)\n";
            if(!getline(cin,line)) throw runtime_error("input ended before frame readings");
            auto result=session.submitText(timestamp,line);
            if(!result.accepted) {
                cout<<"Rejected: "<<result.reason<<"; re-enter entire frame\n";
                continue;
            }
            last=move(result.step);
            cout<<"Accepted frame "<<session.framesAccepted()<<'\n';
        }
        cout<<"Method="<<methodText<<" horizon="<<horizon*5<<" minutes\n";
        cout<<fixed<<setprecision(4);
        auto predictions=forecastStep(*last,forecaster,horizon,method);
        size_t available=0;
        for(const auto& p:predictions) {
            cout<<p.sensorId<<" origin="<<dp::formatTimestamp(p.originTime)
                <<" target="<<dp::formatTimestamp(p.targetTime)<<" ";
            if(p.available) {cout<<p.speedMph<<" mph"; ++available;}
            else cout<<"unavailable: "<<p.reason;
            cout<<'\n';
        }
        cout<<"MANUAL_DEMO_COMPLETE frames="<<session.framesAccepted()<<" available="<<available
            <<" unavailable="<<predictions.size()-available<<'\n';
        return 0;
    } catch(const exception& e) {
        cerr<<"MANUAL_DEMO_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
