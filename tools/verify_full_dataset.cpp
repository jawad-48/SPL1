#include "data_pipeline.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>

using namespace std;

int main() {
    try {
        auto full = dp::loadSpeedsH5(dp::FULL_H5);
        auto sample = dp::loadSpeedsCsv(dp::SAMPLE_SPEEDS);
        if (full.times.size() != 34272 || full.ids.size() != 207 ||
            full.ids != sample.ids || full.ids != dp::readIdList(dp::ID_LIST))
            throw runtime_error("dataset dimensions or sensor identifiers differ");
        for (size_t i = 1; i < full.times.size(); ++i)
            if (full.times[i] - full.times[i-1] != dp::STEP_SECONDS)
                throw runtime_error("irregular full time grid");
        // Test the timestamp hypothesis against the entire original sample, not one matching cell.
        // Preserve the original HDF5 time axis; the legacy sample was labeled six hours later.
        const long long offset = 6 * 3600;
        size_t matched = 0;
        double maxDiff = 0;
        for (size_t i = 0; i < sample.times.size(); ++i) {
            auto it = lower_bound(full.times.begin(), full.times.end(), sample.times[i] - offset);
            if (it == full.times.end() || *it != sample.times[i] - offset)
                throw runtime_error("shifted sample timestamp not found");
            size_t row = it - full.times.begin();
            for (size_t s = 0; s < full.ids.size(); ++s) {
                double a = full.rows[row][s], b = sample.rows[i][s];
                if (isnan(a) && isnan(b)) { ++matched; continue; }
                if (!isfinite(a) || !isfinite(b) || abs(a-b) > 0.000051) {
                    cerr << setprecision(17) << "Mismatch after six-hour offset: row=" << i
                         << " sensor=" << full.ids[s] << " full=" << a << " sample=" << b << "\n";
                    throw runtime_error("timestamp hypothesis rejected");
                }
                maxDiff = max(maxDiff, abs(a-b));
                ++matched;
            }
        }
        cout << "FULL DATASET IDENTITY PASSED WITH LEGACY SAMPLE OFFSET +21600 SECONDS\n";
        cout << "rows=" << full.times.size() << " sensors=" << full.ids.size() << " matched_cells=" << matched << " max_abs_difference=" << maxDiff << "\n";
        cout << dp::formatTimestamp(full.times.front()) << " -> " << dp::formatTimestamp(full.times.back()) << "\n";
        cout << "sensor,total,measured,imputed,empty,raw_missing_pct,mean,min,max,population_sd,longest_raw_missing_steps,training_missing_pct\n";
        cout << fixed << setprecision(6);
        size_t cutoff = full.times.size()*7/10;
        for (const auto& id : dp::SELECTED_SENSORS) {
            size_t s = find(full.ids.begin(), full.ids.end(), id) - full.ids.begin();
            vector<double> col;
            size_t missing = 0, trainMissing = 0, run = 0, longest = 0, n = 0;
            double mean = 0, m2 = 0, lo = numeric_limits<double>::infinity(), hi = -lo;
            for (size_t i = 0; i < full.times.size(); ++i) {
                double v = full.rows[i][s];
                col.push_back(v);
                if (dp::isMissing(v)) {
                    ++missing; if (i < cutoff) ++trainMissing;
                    longest = max(longest, ++run);
                } else {
                    run = 0; ++n;
                    double delta = v-mean; mean += delta/n; m2 += delta*(v-mean);
                    lo = min(lo,v); hi = max(hi,v);
                }
            }
            if (!n) throw runtime_error("no measured observations for " + id);
            auto cleaned = dp::cleanColumn(full.times,col);
            cout << id << "," << col.size() << "," << n << "," << cleaned.imputed << "," << missing-cleaned.imputed
                 << "," << 100.0*missing/col.size() << "," << mean << "," << lo << "," << hi << "," << sqrt(m2/n)
                 << "," << longest << "," << 100.0*trainMissing/cutoff << "\n";
        }
    } catch (const exception& e) { cerr << "ERROR: " << e.what() << "\n"; return 1; }
}
