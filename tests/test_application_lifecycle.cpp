#include "../src/continuous_cli.h"
#include <iostream>

using namespace std;
using namespace baseline;

static TrafficSeries fixture() {
    TrafficSeries s;
    s.sensors=dp::SELECTED_SENSORS;
    s.speeds.resize(6,vector<double>(8,40));
    s.status.resize(6,vector<dp::ObservationStatus>(8,dp::ObservationStatus::Measured));
    long long start=0;
    if(!dp::parseTimestamp("2026-12-04 10:00:00",start)) throw logic_error("fixture time");
    for(int i=0;i<8;++i) s.times.push_back(start+i*300);
    return s;
}

int main() {
    try {
        const auto data=fixture();
        const WindowForecaster f;
        const vector<routing::DistanceRecord> roads={{data.sensors[1],data.sensors[5],3000}};
        ApplicationConfig c;
        c.intervalMs=100;
        auto shifted=data;
        for(auto& t:shifted.times) ++t;
        bool rejected=false;
        try { ApplicationSession invalid(f,shifted,roads,c); }
        catch(const invalid_argument&) { rejected=true; }
        cout<<"INTEGRATION_OFF_GRID_REJECTED="<<boolalpha<<rejected<<endl;
        ApplicationSession app(f,data,roads,c);
        app.pause();
        ContinuousCliOptions opts;
        opts.application=c;
        istringstream commands("step\nquit\n");
        ostringstream out,err;
        int result=runContinuousSession(app,opts,commands,out,err);
        bool freshClock=result==0 && app.framesAccepted()==1 &&
            out.str().find("CLI_COMPLETE frames=1 session_frames=1")!=string::npos;
        cout<<"INTEGRATION_FRESH_CLOCK="<<freshClock<<" result="<<result
            <<" frames="<<app.framesAccepted()<<endl;
        if(!rejected || !freshClock) return 1;
        return 0;
    } catch(const exception& e) {cerr<<e.what()<<endl;return 1;}
}
