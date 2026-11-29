// Offline dataset preparation, cleaning and connectivity checks.
#pragma once

#include "../src/data_utils.h"

namespace dp {

const int MAX_FILL_STEPS = 6;                 // carry a reading forward for at most 6 steps = 30 minutes
const double IMPLAUSIBLE_MPH = 85.0;          // reported only, never deleted
const char* const SAMPLE_SPEEDS = "data/sample/speeds_sample.csv";
const char* const FULL_H5 = "data/full/metr-la.h5";
const char* const ID_LIST = "data/sample/graph_sensor_ids.txt";
const char* const LOCATIONS = "data/sample/graph_sensor_locations.csv";
const char* const DISTANCES = "data/sample/distances_la_2012.csv";

inline std::string readWholeFile(const std::string& path) {
    std::ifstream in(path.c_str(), std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// ------------------------------------------------------------------ the speed table
struct SpeedTable {
    std::vector<long long> times;                // one entry per row
    std::vector<std::string> ids;                // one entry per sensor column
    std::vector<std::vector<double>> rows;       // rows[time][sensor], NaN if not a number
};

// Wide CSV: first column is the timestamp, every other column is one sensor (header = sensor ID).
inline SpeedTable loadSpeedsCsv(const std::string& path) {
    std::vector<std::string> lines = readLines(path);
    if (lines.empty()) throw std::runtime_error(path + " is empty");
    std::vector<std::string> header = splitLine(lines[0]);
    SpeedTable t;
    t.ids.assign(header.begin() + 1, header.end());
    for (size_t i = 1; i < lines.size(); ++i) {
        if (lines[i].empty()) continue;
        std::vector<std::string> f = splitLine(lines[i]);
        if (f.size() != header.size())
            throw std::runtime_error(fmt("%s: row %zu has %zu fields, expected %zu", path.c_str(), i + 1, f.size(), header.size()));
        long long ts;
        if (!parseTimestamp(f[0], ts)) throw std::runtime_error(fmt("%s: bad timestamp on row %zu: '%s'", path.c_str(), i + 1, f[0].c_str()));
        t.times.push_back(ts);
        std::vector<double> row;
        row.reserve(f.size() - 1);
        for (size_t j = 1; j < f.size(); ++j) row.push_back(parseNumber(f[j]));
        t.rows.push_back(row);
    }
    return t;
}

// ------------------------------------------------------------------ the three small files
inline std::vector<std::string> readIdList(const std::string& path) {
    std::vector<std::string> ids;
    for (const std::string& part : splitLine(trim(readWholeFile(path)))) ids.push_back(trim(part));
    return ids;
}

struct Location { std::string latitude, longitude; };

inline int columnIndex(const std::vector<std::string>& header, const std::string& name, const std::string& file) {
    for (size_t i = 0; i < header.size(); ++i) if (header[i] == name) return static_cast<int>(i);
    throw std::runtime_error(file + ": missing column '" + name + "'");
}

inline std::map<std::string, Location> readLocations(const std::string& path) {
    std::vector<std::string> lines = readLines(path);
    std::vector<std::string> header = splitLine(lines.at(0));
    int ci = columnIndex(header, "sensor_id", path), cl = columnIndex(header, "latitude", path), co = columnIndex(header, "longitude", path);
    std::map<std::string, Location> out;
    for (size_t i = 1; i < lines.size(); ++i) {
        if (lines[i].empty()) continue;
        std::vector<std::string> f = splitLine(lines[i]);
        out[f.at(ci)] = Location{f.at(cl), f.at(co)};
    }
    return out;
}

typedef std::pair<std::string, std::string> Edge;

struct DistanceData {
    std::map<Edge, std::string> kept;            // (from,to) -> distance text, only pairs inside `wanted`
    std::set<std::string> everyId;               // every sensor ID that appears anywhere in the file
    size_t rows = 0;
};

inline DistanceData readDistances(const std::string& path, const std::set<std::string>& wanted) {
    std::ifstream in(path.c_str());
    if (!in) throw std::runtime_error("cannot open " + path);
    std::string line;
    std::getline(in, line);
    std::vector<std::string> header = splitLine(line);
    int cf = columnIndex(header, "from", path), ct = columnIndex(header, "to", path), cc = columnIndex(header, "cost", path);
    DistanceData d;
    while (std::getline(in, line)) {
        if (line.empty() || line == "\r") continue;
        std::vector<std::string> f = splitLine(line);
        ++d.rows;
        d.everyId.insert(f.at(cf));
        d.everyId.insert(f.at(ct));
        if (f[cf] != f[ct] && wanted.count(f[cf]) && wanted.count(f[ct])) d.kept[Edge(f[cf], f[ct])] = f.at(cc);
    }
    return d;
}

// ------------------------------------------------------------------ missing-value policy
// In METR-LA a speed of 0 means "no measurement". Non-finite (including NaN) and negative
// values are treated the same way.
inline bool isMissing(double v) { return !std::isfinite(v) || v <= 0; }

struct CleanResult {
    std::vector<double> values;                  // NaN = left empty
    std::vector<ObservationStatus> status;
    int imputed = 0;
    std::map<int, int> runs;                     // length of a run of missing values -> how many such runs
};

// Apply the policy to ONE sensor's readings. Every decision for row i uses only rows 0..i:
// a missing value is replaced by the last real reading as long as that reading is at most
// MAX_FILL_STEPS old. We never look ahead to see how long the gap will turn out to be.
inline CleanResult cleanColumn(const std::vector<long long>& times, const std::vector<double>& column) {
    if (times.size() != column.size()) throw std::invalid_argument("timestamp and speed counts differ");
    CleanResult r;
    r.values.reserve(column.size());
    r.status.reserve(column.size());
    double lastValid = NAN_VALUE;
    bool haveLast = false;
    int run = 0;
    for (size_t i = 0; i < column.size(); ++i) {
        if (i > 0 && times[i] - times[i - 1] != STEP_SECONDS) haveLast = false;   // hole in the time grid
        double v = column[i];
        if (!isMissing(v)) {
            if (run > 0) r.runs[run]++;
            run = 0;
            lastValid = v;
            haveLast = true;
            r.values.push_back(v);
            r.status.push_back(ObservationStatus::Measured);
        } else {
            ++run;
            if (haveLast && run <= MAX_FILL_STEPS) { r.values.push_back(lastValid); r.status.push_back(ObservationStatus::Imputed); ++r.imputed; }
            else { r.values.push_back(NAN_VALUE); r.status.push_back(ObservationStatus::Missing); }
        }
    }
    if (run > 0) r.runs[run]++;
    return r;
}

// Longest stretch of identical consecutive real readings (a very long one suggests a stuck sensor).
inline int longestIdenticalRun(const std::vector<double>& column) {
    int best = 0, current = 0;
    bool havePrev = false;
    double prev = 0;
    for (double v : column) {
        if (isMissing(v)) { current = 0; havePrev = false; continue; }
        current = (havePrev && v == prev) ? current + 1 : 1;
        prev = v;
        havePrev = true;
        best = std::max(best, current);
    }
    return best;
}

// Speeds are written with exactly 4 decimals, rounded half-up on the value itself, so the text
// does not depend on the C library's printf rounding. Empty text means "missing".
inline std::string formatSpeed(double v) {
    if (!std::isfinite(v)) return "";
    long long q = std::llround(v * 10000.0);
    return fmt("%lld.%04lld", q / 10000, q % 10000);
}

// ------------------------------------------------------------------ graph check
inline bool stronglyConnected(const std::vector<std::string>& nodes, const std::vector<Edge>& edges) {
    if (nodes.empty()) return true;
    std::map<std::string, int> index;
    for (size_t i = 0; i < nodes.size(); ++i) index[nodes[i]] = static_cast<int>(i);
    std::vector<std::vector<int>> forward(nodes.size()), backward(nodes.size());
    for (const Edge& e : edges) {
        forward[index.at(e.first)].push_back(index.at(e.second));
        backward[index.at(e.second)].push_back(index.at(e.first));
    }
    auto reachesAll = [&](const std::vector<std::vector<int>>& adj) {
        std::vector<bool> seen(nodes.size(), false);
        std::vector<int> stack = {0};
        seen[0] = true;
        size_t count = 1;
        while (!stack.empty()) {
            int u = stack.back();
            stack.pop_back();
            for (int w : adj[u]) if (!seen[w]) { seen[w] = true; ++count; stack.push_back(w); }
        }
        return count == nodes.size();
    };
    return reachesAll(forward) && reachesAll(backward);
}

// distance text -> number, for the report
inline double asNumber(const std::string& text) { return std::strtod(text.c_str(), nullptr); }

}  // namespace dp
