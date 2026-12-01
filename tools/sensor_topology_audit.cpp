#include "data_pipeline.h"
#include <iomanip>

using namespace std;

// A distance-additive decomposition is evidence of possible overlap,
// not proof of physical adjacency. Never use this diagnostic to delete roads.
int main() {
    try {
        auto table = dp::loadSpeedsH5(dp::FULL_H5);
        const size_t trainingRows = table.times.size() * 7 / 10;
        auto locations = dp::readLocations(dp::LOCATIONS);
        set<string> known(table.ids.begin(), table.ids.end());
        auto distances = dp::readDistances(dp::DISTANCES, known);
        map<string, double> missingRate;
        vector<string> candidates;
        size_t atOne = 0, atSix = 0, atTen = 0;
        for (size_t s = 0; s < table.ids.size(); ++s) {
            size_t missing = 0;
            for (size_t t = 0; t < trainingRows; ++t)
                if (dp::isMissing(table.rows[t][s])) ++missing;
            double rate = 100.0 * missing / trainingRows;
            const string& id = table.ids[s];
            missingRate[id] = rate;
            if (!locations.count(id)) continue;
            if (rate <= 1) ++atOne;
            if (rate <= 6) ++atSix;
            if (rate <= 10) {
                ++atTen;
                candidates.push_back(id);
            }
        }
        cout << fixed << setprecision(4);
        cout << "SENSOR TOPOLOGY AUDIT\n";
        cout << "training_rows=" << trainingRows << " total_sensors=" << table.ids.size()
             << " missing_le_1pct=" << atOne << " missing_le_6pct=" << atSix
             << " missing_le_10pct=" << atTen << "\n";
        // Investigate candidates within 5 km of the current network center.
        // A local planar approximation is sufficient for this shortlist only.
        double centerLat = 0, centerLon = 0;
        for (const string& id : dp::SELECTED_SENSORS) {
            centerLat += dp::asNumber(locations.at(id).latitude) / dp::SELECTED_SENSORS.size();
            centerLon += dp::asNumber(locations.at(id).longitude) / dp::SELECTED_SENSORS.size();
        }
        vector<string> local;
        cout << "local_candidate,training_missing_pct,latitude,longitude,km_from_center\n";
        for (const string& id : candidates) {
            auto loc = locations.at(id);
            double lat = dp::asNumber(loc.latitude), lon = dp::asNumber(loc.longitude);
            double north = (lat-centerLat)*111.2;
            double east = (lon-centerLon)*111.2*cos(centerLat*3.141592653589793/180);
            double km = sqrt(north*north+east*east);
            if (km > 5) continue;
            local.push_back(id);
            cout << id << "," << missingRate[id] << "," << loc.latitude << "," << loc.longitude << "," << km << "\n";
        }
        cout << "local_candidates=" << local.size() << "\n";
        size_t present = 0, decomposable = 0;
        cout << "current_pair,possible_intermediate,direct_m,via_m\n";
        for (const string& a : dp::SELECTED_SENSORS) {
            for (const string& b : dp::SELECTED_SENSORS) {
                if (a == b) continue;
                auto direct = distances.kept.find({a,b});
                if (direct == distances.kept.end()) continue;
                ++present;
                double length = dp::asNumber(direct->second);
                bool found = false;
                for (const string& c : dp::SELECTED_SENSORS) {
                    if (c == a || c == b) continue;
                    auto first = distances.kept.find({a,c});
                    auto second = distances.kept.find({c,b});
                    if (first == distances.kept.end() || second == distances.kept.end()) continue;
                    double via = dp::asNumber(first->second) + dp::asNumber(second->second);
                    if (abs(via-length) <= 1.0) {
                        found = true;
                        cout << a << "->" << b << "," << c << "," << length << "," << via << "\n";
                    }
                }
                if (found) ++decomposable;
            }
        }
        cout << "current_pairs=" << present << " approximately_additive_pairs=" << decomposable << "\n";
        cout << "END SENSOR TOPOLOGY AUDIT\n";
    } catch (const exception& e) {
        cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}
