#include "../src/application_session.h"
#include <filesystem>
#include <iomanip>
#include <limits>
#include <iostream>

using namespace std;
using namespace baseline;
using namespace routing;

static size_t checks=0;
static void check(bool ok,const string& message) {
    if(!ok) throw runtime_error(message);
    ++checks;
}
static bool sameDouble(double a,double b) {return a==b || (isnan(a)&&isnan(b));}
static void compareForecast(const WindowForecast& a,const WindowForecast& b) {
    check(a.sensorId==b.sensorId && a.originTime==b.originTime && a.targetTime==b.targetTime &&
          a.method==b.method && a.horizonSteps==b.horizonSteps && a.available==b.available &&
          sameDouble(a.speedMph,b.speedMph) && a.reason==b.reason,"forecast equivalence");
}
static void compareLeg(const RouteLeg& a,const RouteLeg& b) {
    check(a.from==b.from && a.to==b.to && a.distanceM==b.distanceM &&
          a.speedMph==b.speedMph && a.minutes==b.minutes,"route leg equivalence");
}
static void compareRoute(const RouteResult& a,const RouteResult& b) {
    check(a.reachable==b.reachable && a.path==b.path && a.etaMinutes==b.etaMinutes &&
          a.originTime==b.originTime && a.targetTime==b.targetTime && a.horizonSteps==b.horizonSteps &&
          a.legs.size()==b.legs.size() && a.unavailableSensors.size()==b.unavailableSensors.size(),"route equivalence");
    for(size_t i=0;i<a.legs.size();++i) compareLeg(a.legs[i],b.legs[i]);
    for(size_t i=0;i<a.unavailableSensors.size();++i)
        check(a.unavailableSensors[i].sensorId==b.unavailableSensors[i].sensorId &&
              a.unavailableSensors[i].reason==b.unavailableSensors[i].reason,"unavailable route equivalence");
}
static void compareResults(const ApplicationSnapshot& a,const PredictionSnapshot& p,
                           const ClassifiedRouteSnapshot& v,bool sameSource) {
    const auto& x=a.prediction;
    const auto& y=a.classified;
    check(x.method==p.method && x.horizonSteps==p.horizonSteps && x.originTime==p.originTime &&
          x.targetTime==p.targetTime && x.framesAccepted==p.framesAccepted &&
          x.predictions.size()==6 && x.step.windows.size()==6 && x.step.frame.events.size()==6,"prediction metadata");
    if(sameSource) check(x.source==p.source && x.step.frame.row==p.step.frame.row,"source metadata");
    check(y.traffic.source==x.source && y.traffic.method==x.method && y.traffic.horizonSteps==x.horizonSteps &&
          y.traffic.originTime==x.originTime && y.traffic.targetTime==x.targetTime &&
          y.traffic.framesAccepted==x.framesAccepted && y.route.source==x.source &&
          y.route.method==x.method && y.route.horizonSteps==x.horizonSteps &&
          y.route.originTime==x.originTime && y.route.targetTime==x.targetTime &&
          y.route.framesAccepted==x.framesAccepted,"coherent application metadata");
    auto row=x.source==ObservationSource::Historical?optional<size_t>(x.step.frame.row):nullopt;
    check(y.traffic.historicalRow==row && y.route.historicalRow==row &&
          y.route.routingForecast.originRow==row.value_or(NO_HISTORICAL_ROW) &&
          y.route.best.originRow==row.value_or(NO_HISTORICAL_ROW) &&
          y.route.alternative.originRow==row.value_or(NO_HISTORICAL_ROW),"historical provenance");
    check(y.route.from==v.route.from && y.route.to==v.route.to && y.route.reason==v.route.reason &&
          y.route.alternativeReason==v.route.alternativeReason && y.route.directEtaMinutes==v.route.directEtaMinutes,"routing metadata");
    compareRoute(y.route.best,v.route.best);
    compareRoute(y.route.alternative,v.route.alternative);
    check(y.traffic.sensors.size()==6 && y.bestLegs.size()==v.bestLegs.size() &&
          y.alternativeLegs.size()==v.alternativeLegs.size(),"classification shape");
    for(size_t i=0;i<6;++i) {
        compareForecast(x.predictions[i],p.predictions[i]);
        compareForecast(y.traffic.sensors[i].forecast,p.predictions[i]);
        check(y.traffic.sensors[i].level==v.traffic.sensors[i].level &&
              y.traffic.sensors[i].reason==v.traffic.sensors[i].reason,"classification equivalence");
        const auto& w=x.step.windows[i]; const auto& z=p.step.windows[i];
        check(w.state==z.state && w.count==z.count && w.latestTimestamp==z.latestTimestamp &&
              w.reason==z.reason && w.window.sensorId==z.window.sensorId &&
              w.window.observations.size()==z.window.observations.size(),"window equivalence");
        for(size_t k=0;k<w.window.observations.size();++k)
            check(w.window.observations[k].timestamp==z.window.observations[k].timestamp &&
                  sameDouble(w.window.observations[k].speedMph,z.window.observations[k].speedMph),"window values");
        const auto& e=x.step.frame.events[i]; const auto& f=p.step.frame.events[i];
        check(e.sensorId==f.sensorId && e.observation.timestamp==f.observation.timestamp &&
              e.available==f.available && sameDouble(e.observation.speedMph,f.observation.speedMph),"observation values");
        check(e.status==(sameSource?f.status:e.available?dp::ObservationStatus::Unknown:dp::ObservationStatus::Missing),"observation provenance");
    }
    for(size_t i=0;i<y.bestLegs.size();++i) {
        compareLeg(y.bestLegs[i].leg,v.bestLegs[i].leg);
        check(y.bestLegs[i].level==v.bestLegs[i].level,"best leg label");
    }
    for(size_t i=0;i<y.alternativeLegs.size();++i) {
        compareLeg(y.alternativeLegs[i].leg,v.alternativeLegs[i].leg);
        check(y.alternativeLegs[i].level==v.alternativeLegs[i].level,"alternative leg label");
    }
}
static vector<string> selectionArgs(ObservationSource s,ForecastMethod m,int h) {
    return {"--mode",sourceName(s),"--model",methodName(m),"--horizon",to_string(h*5),"--from","r2","--to","773062"};
}
static string textFrame(const TrafficSeries& series,size_t row) {
    ostringstream out;
    out<<setprecision(numeric_limits<double>::max_digits10);
    for(size_t s=0;s<6;++s) {
        if(s) out<<" ";
        out<<series.sensors[s]<<"=";
        double v=series.speeds[s][row];
        if(isfinite(v)&&v>0) out<<v; else out<<"X";
    }
    return out.str();
}
static TrafficSeries fixture() {
    TrafficSeries series;
    series.sensors=dp::SELECTED_SENSORS;
    series.speeds.resize(6);
    series.status.resize(6);
    long long t=0;
    check(dp::parseTimestamp("2026-12-04 10:00:00",t),"fixture time");
    for(size_t row=0;row<15;++row) {
        series.times.push_back(t+static_cast<long long>(row)*300);
        for(size_t s=0;s<6;++s) {
            bool missing=(row==8 && (s==1 || s==3));
            double v=s==0?(row==6?80:20):s==1?40:55;
            series.speeds[s].push_back(missing?dp::NAN_VALUE:v);
            series.status[s].push_back(missing?dp::ObservationStatus::Missing:dp::ObservationStatus::Measured);
        }
    }
    return series;
}
static void unitTests() {
    const auto& ids=dp::SELECTED_SENSORS;
    const auto series=fixture();
    const vector<DistanceRecord> roads={{ids[1],ids[5],3000},{ids[1],ids[0],1000},{ids[0],ids[5],2500}};
    const WindowForecaster f; // isolated persistence fixture only
    for(auto s:{ObservationSource::Historical,ObservationSource::Manual})
        for(auto m:{ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork})
            for(int h:{3,6}) {
                auto c=parseApplicationSelection(selectionArgs(s,m,h));
                check(c.source==s && c.method==m && c.horizonSteps==h &&
                      c.from==ids[1] && c.to==ids[5],"all twelve selections parse");
                auto description=describeSelection(c);
                check(description.find(string("mode=")+sourceName(s))!=string::npos &&
                      description.find(string("model=")+methodName(m))!=string::npos &&
                      description.find("horizon="+to_string(h*5))!=string::npos,"selected description");
            }
    auto base=selectionArgs(ObservationSource::Historical,ForecastMethod::Persistence,3);
    auto bad=base;
    auto reject=[&](const vector<string>& args) {
        try { (void)parseApplicationSelection(args); throw logic_error("bad selection accepted"); }
        catch(const invalid_argument&) {++checks;}
    };
    reject({}); bad.pop_back(); reject(bad);
    for(size_t i:{1u,3u,5u,7u,9u}) {bad=base;bad[i]="unknown";reject(bad);}
    for(const auto& extra:vector<vector<string>>{{"--model","nn"},{"--row","-1"},{"--row","18446744073709551616"},
        {"--interval-ms","0"},{"--interval-ms","1.5"},{"--row","0","--time","2026-12-04 10:00:00"},
        {"--time","2026-12-04 10:01:00"},{"--time","invalid"},{"--moderate-at","50"},
        {"--free-flow-at","nan"},{"--speed-floor","-1"},{"--unknown","5"},{"--row"}}) {
        bad=base;bad.insert(bad.end(),extra.begin(),extra.end());reject(bad);
    }
    for(const auto& extra:vector<vector<string>>{{"--row","0"},{"--time","2026-12-04 10:00:00"},{"--interval-ms","1000"}}) {
        bad=selectionArgs(ObservationSource::Manual,ForecastMethod::Persistence,3);
        bad.insert(bad.end(),extra.begin(),extra.end());reject(bad);
    }
    auto c=parseApplicationSelection(base);
    c.intervalMs=100;
    ApplicationSession app(f,series,roads,c);
    check(!app.latest() && app.state()==SessionState::Empty,"empty");
    check(!app.submitText(dp::formatTimestamp(series.times[0]),textFrame(series,0)).accepted,"wrong mode");
    check(app.advanceElapsed(99).empty(),"clock remainder");
    auto first=app.advanceElapsed(201);
    check(first.size()==3 && first[0].prediction.framesAccepted==1 &&
          first[2].prediction.framesAccepted==3 && !first[2].historicalEnded,"every due result");
    app.pause();check(app.advanceElapsed(500).empty(),"paused");app.resume();
    check(app.advanceElapsed(100).size()==1,"resumed");
    auto old=*app.latest();
    auto invalid=c;invalid.startRow=99;
    try {app.configure(invalid);throw logic_error("invalid row accepted");} catch(const out_of_range&) {}
    check(app.latest()->prediction.originTime==old.prediction.originTime && app.framesAccepted()==4,"invalid config atomic");
    invalid=c;invalid.startTime=series.times.back()+300;
    try {app.configure(invalid);throw logic_error("invalid time accepted");} catch(const out_of_range&) {}
    check(app.framesAccepted()==4,"invalid time atomic");
    invalid=c;invalid.method=ForecastMethod::NeuralNetwork;
    try {app.configure(invalid);throw logic_error("unprepared model accepted");} catch(const invalid_argument&) {}
    check(app.framesAccepted()==4,"unprepared config atomic");
    auto rest=app.advanceElapsed(100000);
    check(rest.size()==11 && rest.back().historicalEnded && !rest.front().historicalEnded &&
          app.state()==SessionState::Ended && !app.advance(),"historical end");
    app.reset();check(!app.latest() && app.state()==SessionState::Empty && app.framesAccepted()==0,"historical reset");
    c.startTime=series.times[9]; app.configure(c);
    check(app.advance()->prediction.originTime==series.times[9],"exact timestamp start");
    auto manual=parseApplicationSelection(selectionArgs(ObservationSource::Manual,ForecastMethod::Persistence,6));
    manual.congestion={25,60}; manual.routing.minSpeedMph=10;
    app.configure(manual);
    check(!app.latest() && app.framesAccepted()==0 && app.config().horizonSteps==6,"explicit mode/horizon change");
    for(size_t row=0;row<series.rows();++row) {
        string t=dp::formatTimestamp(series.times[row]);
        if(row==9) {
            const auto before=*app.latest();
            auto rejected=app.submitText(t,"R1=bad");
            check(!rejected.accepted && !rejected.snapshot && app.framesAccepted()==9 &&
                  app.latest()->prediction.originTime==before.prediction.originTime &&
                  app.latest()->classified.route.best.path==before.classified.route.best.path,"atomic manual rejection");
        }
        auto result=app.submitText(t,textFrame(series,row));
        check(result.accepted && result.snapshot && result.snapshot->prediction.framesAccepted==row+1 &&
              result.snapshot->prediction.targetTime==series.times[row]+1800 &&
              !result.snapshot->historicalEnded,"manual application frame");
        auto& r=result.snapshot->classified.route.best;
        bool ready=row>=5 && (row<8 || row>=14);
        check(r.reachable==ready,"manual route readiness");
        if(ready) check(r.path==(row==6?vector<string>{ids[1],ids[0],ids[5]}:vector<string>{ids[1],ids[5]}),"manual route changes");
        if(row>=5) check(result.snapshot->classified.traffic.sensors[0].level==
                         (row==6?CongestionLevel::FreeFlow:CongestionLevel::Heavy),"custom congestion policy");
    }
    app.reset();check(!app.latest() && app.framesAccepted()==0,"manual reset");
    app.configure(c);check(app.advance()->prediction.originTime==series.times[9],"return to historical without old history");
    cout<<"APPLICATION_UNIT_CHECKS="<<checks<<" selections=12\n";
}

static string readFile(const string& path) {
    ifstream in(path,ios::binary);
    if(!in) throw runtime_error("cannot read "+path);
    return string(istreambuf_iterator<char>(in),istreambuf_iterator<char>());
}
static void fullTests() {
    const auto series=loadTrafficSeries(BaselineConfig().dataPath);
    const auto roads=loadSensorDistances("data/sensor_distances.csv");
    check(series.rows()==34272 && series.sensors==dp::SELECTED_SENSORS &&
          !series.status.empty() && roads.size()==30,"full dataset and topology");
    vector<string> paths,before;
    for(int h:{3,6}) for(const auto& id:series.sensors) {
        paths.push_back("models/metr_la_v1/"+id+"_"+to_string(h*5)+".nn");
        before.push_back(readFile(paths.back()));
    }
    const SessionModels models(series);
    const auto& f=models.forecaster();
    ApplicationSession historical(f,series,roads,{}),manual(f,series,roads,
        parseApplicationSelection(selectionArgs(ObservationSource::Manual,ForecastMethod::Persistence,3)));
    size_t frames=0,sourceComparisons=0,referenceComparisons=0,routeComparisons=0;
    const size_t expected[6][4]={{10490,37696,144979,12467},{2162,12606,41828,149036},
        {1963,13231,41402,149036},{10490,37696,144979,12467},{1487,13112,41997,149036},{1098,14153,41345,149036}};
    size_t configuration=0;
    for(int h:{3,6}) for(auto m:{ForecastMethod::Persistence,ForecastMethod::LinearRegression,ForecastMethod::NeuralNetwork}) {
        auto hc=parseApplicationSelection(selectionArgs(ObservationSource::Historical,m,h));
        auto mc=parseApplicationSelection(selectionArgs(ObservationSource::Manual,m,h));
        historical.configure(hc);manual.configure(mc);
        check(historical.modelsReady() && manual.modelsReady() && !historical.latest() && !manual.latest(),"shared prepared owner");
        TrafficSimulation reference(series);
        DynamicRouter refRouter(roads,hc.from,hc.to);
        size_t counts[4]={},routeable=0;
        for(size_t row=0;row<series.rows();++row) {
            auto a=historical.advance();
            auto b=manual.submitText(dp::formatTimestamp(series.times[row]),textFrame(series,row));
            auto step=reference.step();
            check(a && b.accepted && b.snapshot && step,"all modes deliver");
            const long long t=series.times[row];
            auto forecasts=forecastStep(*step,f,h,m);
            PredictionSnapshot ref{ObservationSource::Historical,m,h,t,t+h*300,row+1,move(*step),move(forecasts)};
            auto route=refRouter.update(ref);
            check(route.accepted && route.snapshot,"reference routing");
            auto v=classifyRouteSnapshot(ref,*route.snapshot);
            compareResults(*a,ref,v,true);
            compareResults(*b.snapshot,a->prediction,a->classified,false);
            check(a->historicalEnded==(row+1==series.rows()) && !b.snapshot->historicalEnded &&
                  a->prediction.framesAccepted==row+1 && b.snapshot->prediction.framesAccepted==row+1,"termination and sequence");
            frames+=2;sourceComparisons+=6;referenceComparisons+=6;routeComparisons+=2;
            for(const auto& sensor:a->classified.traffic.sensors) ++counts[static_cast<size_t>(sensor.level)];
            if(a->classified.route.best.reachable) ++routeable;
        }
        for(size_t i=0;i<4;++i) check(counts[i]==expected[configuration][i],"Task 26 classification count");
        check(routeable==(m==ForecastMethod::Persistence?32234u:9464u),"Task 25 route count");
        check(historical.state()==SessionState::Ended && !historical.advance() && manual.framesAccepted()==34272,"full completion");
        cout<<"APPLICATION_CONFIG model="<<methodName(m)<<" horizon="<<h*5
            <<" historical=34272 manual=34272 routeable_each="<<routeable
            <<" heavy="<<counts[0]<<" moderate="<<counts[1]<<" free="<<counts[2]
            <<" unavailable="<<counts[3]<<'\n';
        historical.reset();manual.reset();
        check(!historical.latest() && !manual.latest() && historical.modelsReady() && manual.modelsReady(),"reset no model preparation");
        ++configuration;
    }
    check(configuration==6 && frames==411264 && sourceComparisons==1233792 &&
          referenceComparisons==1233792 && routeComparisons==411264,"full totals");
    for(size_t i=0;i<paths.size();++i) check(readFile(paths[i])==before[i],"checkpoint bytes unchanged");
    cout<<"APPLICATION_EQUIVALENCE configurations=12 frames="<<frames<<" source_comparisons="<<sourceComparisons
        <<" reference_comparisons="<<referenceComparisons<<" route_comparisons="<<routeComparisons
        <<" checkpoints_unchanged=12\n";
}
int main(int argc,char** argv) {
    try {
        if(argc==1) unitTests();
        else if(argc==2 && string(argv[1])=="--full") {
            if(!filesystem::exists(BaselineConfig().dataPath)) {
                cout<<"Full data absent; no fixture fallback\n";return 77;
            }
            fullTests();
        } else throw invalid_argument("unexpected argument");
        return 0;
    } catch(const exception& e) {
        cerr<<"APPLICATION_TEST_FAILED "<<e.what()<<'\n';return 1;
    }
}
