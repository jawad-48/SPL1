// Shared sensor settings, CSV parsing and timestamp helpers.
#pragma once

// On Windows (MinGW) make printf understand %zu / %lld exactly like Linux does.
// This must come before the first standard header, so every program includes this file first.
#if defined(__MINGW32__) && !defined(__USE_MINGW_ANSI_STDIO)
#define __USE_MINGW_ANSI_STDIO 1
#endif

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace dp {

// ------------------------------------------------------------------ settings
// The six sensors were chosen by select_sensors.cpp (rules are documented in data/README.md).
const std::vector<std::string> SELECTED_SENSORS = {"716328", "716331", "716337", "717446", "717456", "773062"};
const long long STEP_SECONDS = 300;           // METR-LA is sampled every 5 minutes


const double NAN_VALUE = std::numeric_limits<double>::quiet_NaN();

// ------------------------------------------------------------------ small string helpers
inline std::string fmt(const char* format, ...) {
    va_list args;
    va_start(args, format);
    va_list copy;
    va_copy(copy, args);
    int n = std::vsnprintf(nullptr, 0, format, args);
    va_end(args);
    std::string out(n > 0 ? static_cast<size_t>(n) : 0, '\0');
    std::vsnprintf(&out[0], out.size() + 1, format, copy);
    va_end(copy);
    return out;
}

inline std::string trim(const std::string& s) {
    const size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const size_t last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}

// Split one CSV line at commas. These files never contain quoted commas, so this is enough.
inline std::vector<std::string> splitLine(const std::string& line) {
    std::vector<std::string> fields;
    std::string current;
    for (char c : line) {
        if (c == ',') { fields.push_back(current); current.clear(); }
        else if (c != '\r') current.push_back(c);          // tolerate Windows line endings
    }
    fields.push_back(current);
    return fields;
}

// Read a whole file as lines (without line terminators). Throws if it cannot be opened.
inline std::vector<std::string> readLines(const std::string& path) {
    std::ifstream in(path.c_str());
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

// A number, or NaN if the text is empty or not a number.
inline double parseNumber(const std::string& text) {
    std::string t = trim(text);
    if (t.empty()) return NAN_VALUE;
    char* end = nullptr;
    double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str() || *end != '\0') return NAN_VALUE;
    return v;
}

// ------------------------------------------------------------------ timestamps
// We keep every timestamp as "seconds since 1970-01-01 00:00:00" (an integer), so that the spacing
// between two rows is a simple subtraction. These two functions convert to and from calendar dates.
inline long long daysFromCivil(long long y, int m, int d) {
    y -= (m <= 2);
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const long long yoe = y - era * 400;
    const long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

inline void civilFromDays(long long z, int& y, int& m, int& d) {
    z += 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const long long doe = z - era * 146097;
    const long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const long long mp = (5 * doy + 2) / 153;
    d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
    m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    y = static_cast<int>(yoe + era * 400 + (m <= 2));
}

inline bool parseTimestamp(const std::string& text, long long& seconds) {
    int y, mo, d, h, mi, s;
    char tail;
    if (std::sscanf(text.c_str(), "%d-%d-%d %d:%d:%d%c", &y, &mo, &d, &h, &mi, &s, &tail) != 6) return false;
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 60) return false;
    seconds = daysFromCivil(y, mo, d) * 86400 + h * 3600 + mi * 60 + s;
    return true;
}

inline std::string formatTimestamp(long long seconds) {
    long long days = seconds >= 0 ? seconds / 86400 : -((-seconds + 86399) / 86400);
    long long rest = seconds - days * 86400;
    int y, m, d;
    civilFromDays(days, y, m, d);
    return fmt("%04d-%02d-%02d %02d:%02d:%02d", y, m, d, static_cast<int>(rest / 3600),
               static_cast<int>(rest % 3600 / 60), static_cast<int>(rest % 60));
}

inline const char* weekdayName(long long seconds) {
    static const char* names[] = {"Thursday", "Friday", "Saturday", "Sunday", "Monday", "Tuesday", "Wednesday"};
    long long days = seconds >= 0 ? seconds / 86400 : -((-seconds + 86399) / 86400);
    return names[((days % 7) + 7) % 7];     // 1970-01-01 was a Thursday
}

}  // namespace dp
