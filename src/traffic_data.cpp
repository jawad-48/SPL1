#include "traffic_data.h"

using namespace std;

namespace baseline {

static TrafficSeries parseStream(istream& input, const string& sourceName) {
    string line;
    if (!getline(input, line)) throw runtime_error(sourceName + ": the file is empty");

    // ---- header: "timestamp" followed by sensor IDs, each ID at most once
    const vector<string> header = dp::splitLine(line);
    if (header.size() < 2 || dp::trim(header[0]) != "timestamp")
        throw runtime_error(sourceName + ": the first header column must be 'timestamp'");
    map<string, size_t> column;                      // sensor ID -> column index
    for (size_t c = 1; c < header.size(); ++c) {
        const string id = dp::trim(header[c]);
        if (!column.emplace(id, c).second)
            throw runtime_error(sourceName + ": sensor ID '" + id + "' appears twice in the header");
    }

    // ---- exactly the six approved sensors must be present (anything else is ignored, but counted)
    TrafficSeries series;
    series.source = sourceName;
    series.sensors = dp::SELECTED_SENSORS;
    vector<size_t> selectedColumn;
    string missing;
    for (const string& id : series.sensors) {
        auto it = column.find(id);
        if (it == column.end()) missing += (missing.empty() ? "" : ", ") + id;
        else selectedColumn.push_back(it->second);
    }
    if (!missing.empty()) throw runtime_error(sourceName + ": required sensor(s) missing from the header: " + missing);
    series.ignoredColumns = (header.size() - 1) - series.sensors.size();
    series.speeds.assign(series.sensors.size(), vector<double>());

    // ---- data rows
    size_t lineNumber = 1;
    while (getline(input, line)) {
        ++lineNumber;
        if (dp::trim(line).empty()) continue;
        const vector<string> f = dp::splitLine(line);
        if (f.size() != header.size())
            throw runtime_error(dp::fmt("%s: line %zu has %zu fields, expected %zu", sourceName.c_str(), lineNumber, f.size(), header.size()));
        long long t;
        if (!dp::parseTimestamp(dp::trim(f[0]), t))
            throw runtime_error(dp::fmt("%s: line %zu has an invalid timestamp '%s'", sourceName.c_str(), lineNumber, f[0].c_str()));
        if (!series.times.empty() && t <= series.times.back())
            throw runtime_error(dp::fmt("%s: line %zu: timestamps must be strictly increasing (no duplicates, no going back)", sourceName.c_str(), lineNumber));
        series.times.push_back(t);
        for (size_t s = 0; s < selectedColumn.size(); ++s) {
            const string text = dp::trim(f[selectedColumn[s]]);
            if (text.empty()) { series.speeds[s].push_back(dp::NAN_VALUE); continue; }      // empty = missing, by the cleaning policy
            const double v = dp::parseNumber(text);
            if (!isfinite(v))
                throw runtime_error(dp::fmt("%s: line %zu, sensor %s: '%s' is not a number", sourceName.c_str(), lineNumber, series.sensors[s].c_str(), text.c_str()));
            if (v <= 0)
                throw runtime_error(dp::fmt("%s: line %zu, sensor %s: speed %s is not positive; cleaned data marks missing values with an empty field", sourceName.c_str(), lineNumber, series.sensors[s].c_str(), text.c_str()));
            series.speeds[s].push_back(v);
        }
    }
    if (input.bad()) throw runtime_error(sourceName + ": error reading CSV");
    if (series.times.empty()) throw runtime_error(sourceName + ": the file has a header but no data rows");
    return series;
}

TrafficSeries parseTrafficSeries(const vector<string>& lines, const string& sourceName) {
    stringstream input;
    for (const string& line : lines) input << line << '\n';
    return parseStream(input, sourceName);
}

TrafficSeries loadTrafficSeries(const string& path) {
    ifstream input(path);
    if (!input) throw runtime_error("cannot open " + path);
    return parseStream(input, path);
}

}  // namespace baseline
