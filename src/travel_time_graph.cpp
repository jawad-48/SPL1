#include "travel_time_graph.h"

#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

using namespace std;

namespace routing {

vector<DistanceRecord> parseSensorDistances(const vector<string>& lines, const string& sourceName) {
    if (lines.empty()) throw runtime_error(sourceName + ": the file is empty");
    const vector<string> header = dp::splitLine(lines[0]);
    if (header.size() != 3 || dp::trim(header[0]) != "from_sensor_id" || dp::trim(header[1]) != "to_sensor_id" || dp::trim(header[2]) != "distance_m")
        throw runtime_error(sourceName + ": the header must be exactly 'from_sensor_id,to_sensor_id,distance_m'");

    const set<string> known(dp::SELECTED_SENSORS.begin(), dp::SELECTED_SENSORS.end());
    set<pair<string, string> > seen;
    vector<DistanceRecord> records;
    for (size_t i = 1; i < lines.size(); ++i) {
        if (dp::trim(lines[i]).empty()) continue;
        const vector<string> f = dp::splitLine(lines[i]);
        if (f.size() != 3) throw runtime_error(dp::fmt("%s: line %zu has %zu fields, expected 3", sourceName.c_str(), i + 1, f.size()));
        DistanceRecord r;
        r.from = dp::trim(f[0]);
        r.to = dp::trim(f[1]);
        if (!known.count(r.from)) throw runtime_error(dp::fmt("%s: line %zu: '%s' is not one of the six selected sensors", sourceName.c_str(), i + 1, r.from.c_str()));
        if (!known.count(r.to)) throw runtime_error(dp::fmt("%s: line %zu: '%s' is not one of the six selected sensors", sourceName.c_str(), i + 1, r.to.c_str()));
        if (r.from == r.to) throw runtime_error(dp::fmt("%s: line %zu: a sensor cannot have a distance to itself (%s)", sourceName.c_str(), i + 1, r.from.c_str()));
        r.distanceM = dp::parseNumber(dp::trim(f[2]));
        if (!isfinite(r.distanceM) || r.distanceM <= 0)
            throw runtime_error(dp::fmt("%s: line %zu: distance '%s' must be a finite number greater than 0", sourceName.c_str(), i + 1, dp::trim(f[2]).c_str()));
        if (!seen.insert(make_pair(r.from, r.to)).second)
            throw runtime_error(dp::fmt("%s: line %zu: the directed pair %s -> %s appears twice", sourceName.c_str(), i + 1, r.from.c_str(), r.to.c_str()));
        records.push_back(r);
    }
    if (records.empty()) throw runtime_error(sourceName + ": the file has a header but no distance rows");
    return records;
}

vector<DistanceRecord> loadSensorDistances(const string& path) {
    return parseSensorDistances(dp::readLines(path), path);
}

double travelTimeMinutes(double distanceM, double speedMph, double minSpeedMph) {
    if (!isfinite(distanceM) || distanceM <= 0) throw invalid_argument("distance must be finite and greater than 0 (meters)");
    if (!isfinite(speedMph) || speedMph <= 0) throw invalid_argument("speed must be finite and greater than 0 (mph)");
    if (!(minSpeedMph >= 0.0) || !isfinite(minSpeedMph)) throw invalid_argument("minSpeedMph must be finite and >= 0");
    if (speedMph < minSpeedMph) throw invalid_argument(dp::fmt("speed %.6g mph is below the %.6g mph floor", speedMph, minSpeedMph));
    const double minutes = distanceM / (speedMph * METERS_PER_MINUTE_PER_MPH);
    if (!isfinite(minutes) || minutes <= 0) throw invalid_argument("travel time is not a finite positive number for this distance and speed");
    return minutes;
}

const RouteLeg* TravelTimeGraph::findLeg(const string& from, const string& to) const {
    for (const RouteLeg& leg : legs) {
        if (leg.from == from && leg.to == to) return &leg;
    }
    return nullptr;
}

TravelTimeGraph buildTravelTimeGraph(const vector<DistanceRecord>& distances, const ForecastSnapshot& snapshot, double minSpeedMph) {
    TravelTimeGraph out;
    for (const SensorForecast& s : snapshot.sensors) {
        out.graph.addVertex(s.sensorId);
        if (!s.available) {
            UnavailableSensor u;
            u.sensorId = s.sensorId;
            u.reason = s.reason;
            out.unavailableSensors.push_back(u);
        }
    }
    set<pair<string, string> > seen;
    for (const DistanceRecord& r : distances) {
        const SensorForecast* upstream = snapshot.find(r.from);
        if (upstream == nullptr || snapshot.find(r.to) == nullptr)
            throw invalid_argument("distance record " + r.from + " -> " + r.to + " names a sensor that is not in the forecast snapshot");
        if (!seen.insert(make_pair(r.from, r.to)).second)
            throw invalid_argument("the directed pair " + r.from + " -> " + r.to + " appears twice in the distance records");
        // No forecast means no outgoing edge; never guess a missing speed.
        if (!upstream->available) continue;
        RouteLeg leg;
        leg.from = r.from;
        leg.to = r.to;
        leg.distanceM = r.distanceM;
        leg.speedMph = upstream->speedMph;                       // upstream-speed assumption
        leg.minutes = travelTimeMinutes(r.distanceM, upstream->speedMph, minSpeedMph);
        out.graph.addDirectedEdge(leg.from, leg.to, leg.minutes);
        out.legs.push_back(leg);
    }
    return out;
}

}  // namespace routing
