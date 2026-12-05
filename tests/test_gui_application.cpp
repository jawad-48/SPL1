#include "../src/gui/gui_application.h"
#include <filesystem>
#include <iostream>
#include <type_traits>

using namespace baseline;
using namespace std;

static_assert(!is_copy_constructible<GuiApplication>::value,"owner must not be copied");
static_assert(!is_move_constructible<GuiApplication>::value,"owner must not be moved");
static_assert(!is_copy_assignable<GuiApplication>::value,"owner must not be reassigned");
static_assert(!is_move_assignable<GuiApplication>::value,"owner must have stable storage");

static void check(bool condition,const string& message) {
    if(!condition) throw runtime_error(message);
}

int main(int argc,char** argv) {
    try {
        if(argc==1) {
            // Validation before any graphical dependency exists.
            auto c=validateApplicationConfig(ApplicationConfig{});
            check(c.from==dp::SELECTED_SENSORS[1] && c.to==dp::SELECTED_SENSORS[5],"canonical defaults");
            check(c.source==ObservationSource::Historical && c.horizonSteps==3,"initial defaults");
            c.horizonSteps=4;
            bool rejected=false;
            try {validateApplicationConfig(c);}catch(const invalid_argument&) {rejected=true;}
            check(rejected,"invalid configuration");
            cout<<"GUI_OWNER_CONTRACT stable=true defaults_valid=true\n";
            return 0;
        }
        if(argc!=2 || string(argv[1])!="--full") throw invalid_argument("unexpected argument");
        if(!filesystem::exists(BaselineConfig().dataPath)) {
            cout<<"Full data absent; no fixture fallback\n";return 77;
        }
        ApplicationConfig c;
        c.method=ForecastMethod::NeuralNetwork;
        c.startRow=34264;
        GuiApplication owner(c);
        auto& session=owner.session();
        check(owner.rows()==34272 && session.modelsReady(),"full prepared resources");
        check(!session.latest() && session.framesAccepted()==0 && session.state()==SessionState::Empty,"initial state");
        auto updates=session.advanceElapsed(8000);
        check(updates.size()==8 && updates.back().historicalEnded && session.state()==SessionState::Ended,"historical end");
        check(updates.back().prediction.predictions.size()==6,"six sensor predictions");
        session.reset();
        check(!session.latest() && session.framesAccepted()==0 && session.modelsReady(),"reset reuses owner");
        c.source=ObservationSource::Manual;
        c.startRow.reset();
        c.method=ForecastMethod::LinearRegression;
        c.horizonSteps=6;
        session.configure(c);
        check(!session.latest() && session.modelsReady() && session.config().source==ObservationSource::Manual,"fresh manual mode");
        auto invalid=c;invalid.horizonSteps=4;
        bool rejected=false;
        try {session.configure(invalid);}catch(const invalid_argument&) {rejected=true;}
        check(rejected && session.config().horizonSteps==6 && !session.latest(),"invalid selection atomic");
        auto bad=session.submitText("2026-12-04 10:00:00","R1=bad");
        check(!bad.accepted && !bad.snapshot && !session.latest(),"rejection leaves initial state");
        cout<<"GUI_OWNER_FULL rows=34272 historical=8 reset=true reconfigured=true rejected=true models_ready=true\n";
        return 0;
    } catch(const exception& e) {cerr<<"GUI_OWNER_FAILED "<<e.what()<<'\n';return 1;}
}
