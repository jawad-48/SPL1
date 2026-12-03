#include "traffic_feed.h"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <thread>

using namespace std;
using namespace baseline;

static const char* stateName(WindowState state) {
    if(state==WindowState::Ready) return "ready";
    if(state==WindowState::WarmingUp) return "warming up";
    if(state==WindowState::Empty) return "empty";
    return "unavailable";
}

int main(int argc,char** argv) {
    try {
        long long interval=1000;
        bool paced=false;
        if(argc!=1) {
            if(argc!=3 || string(argv[1])!="--paced")
                throw invalid_argument("usage: traffic_feed_demo [--paced milliseconds]");
            size_t used=0;
            interval=stoll(argv[2],&used);
            if(used!=string(argv[2]).size() || interval<1 || interval>60000)
                throw invalid_argument("paced interval must be 1..60000 milliseconds");
            paced=true;
        }
        const auto series=loadTrafficSeries(BaselineConfig().dataPath);
        if(series.rows()!=34272 || series.status.empty())
            throw runtime_error("checksum-verified full METR-LA data required; run setup_full_data");
        WindowForecaster forecaster;
        forecaster.prepare(series);
        TrafficSimulation simulation(series,series.rows()-8);
        SimulationClock clock(interval);
        const ForecastMethod methods[]={ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork};
        const char* names[]={"Persistence","LR","NN"};
        cout<<"Historical simulation (not live); rows "<<simulation.position()<<".."<<series.rows()-1
            <<"; playback interval "<<interval<<" ms; "<<(paced?"paced":"virtual elapsed time")<<'\n';
        cout<<fixed<<setprecision(4);
        while(!simulation.ended()) {
            if(paced) this_thread::sleep_for(chrono::milliseconds(interval));
            if(clock.elapsed(interval)!=1) throw logic_error("clock step mismatch");
            auto step=simulation.step();
            if(!step) throw logic_error("missing frame");
            cout<<"FRAME "<<step->frame.row<<" "<<dp::formatTimestamp(step->frame.timestamp)<<'\n';
            for(size_t s=0;s<step->frame.events.size();++s) {
                const auto& event=step->frame.events[s];
                const auto& window=step->windows[s];
                cout<<"  "<<event.sensorId<<" speed=";
                if(event.available) cout<<event.observation.speedMph<<" mph";
                else cout<<"missing";
                cout<<" provenance="<<static_cast<char>(event.status)<<" window="<<stateName(window.state)
                    <<" count="<<window.count;
                if(!window.reason.empty()) cout<<" reason="<<window.reason;
                cout<<'\n';
            }
            for(int h:{3,6}) for(size_t m=0;m<3;++m) {
                auto predictions=forecastStep(*step,forecaster,h,methods[m]);
                cout<<"  "<<names[m]<<" "<<h*5<<"min target="
                    <<dp::formatTimestamp(step->frame.timestamp+h*300)<<'\n';
                for(const auto& p:predictions) {
                    cout<<"    "<<p.sensorId<<" ";
                    if(p.available) cout<<p.speedMph<<" mph";
                    else cout<<"unavailable: "<<p.reason;
                    cout<<'\n';
                }
            }
        }
        cout<<"FEED_DEMO_COMPLETE end_of_dataset=true next_row="<<simulation.position()<<'\n';
        return 0;
    } catch(const exception& e) {
        cerr<<"FEED_DEMO_FAILED "<<e.what()<<'\n';
        return 1;
    }
}
