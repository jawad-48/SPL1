#include "../src/route_planner.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>

using namespace std;
using namespace routing;

// Independent enumeration on the priced directed graph. Positive costs imply
// a minimum-cost path can be simple (no repeated vertices).
static double exhaustive(const vector<vector<double>>& cost, int u, int dest,
                         vector<bool>& seen) {
    if (u == dest) return 0;
    seen[u] = true;
    double best = numeric_limits<double>::infinity();
    for (int v = 0; v < static_cast<int>(cost.size()); ++v) {
        if (!seen[v] && isfinite(cost[u][v]))
            best = min(best, cost[u][v] + exhaustive(cost, v, dest, seen));
    }
    seen[u] = false;
    return best;
}

struct PairStats {
    size_t successful = 0, unavailable = 0, direct = 0, viaR1 = 0, comparisons = 0;
    double savings = 0;
    map<string, size_t> paths;
};

static int indexOf(const vector<string>& ids, const string& id) {
    auto it = find(ids.begin(), ids.end(), id);
    if (it == ids.end()) throw runtime_error("unknown sensor");
    return static_cast<int>(it - ids.begin());
}

int main(int argc, char** argv) {
    try {
        if (argc != 1 && argc != 3) throw invalid_argument("usage: route_diagnostics [traffic.csv distances.csv]");
        auto series = baseline::loadTrafficSeries(argc == 3 ? argv[1] : "data/full/processed/traffic_data.csv");
        auto distances = loadSensorDistances(argc == 3 ? argv[2] : "data/full/processed/sensor_distances.csv");
        baseline::BaselineConfig cfg;
        auto model = SpeedForecaster::train(series, cfg);
        const auto& ids = series.sensors;
        int n = static_cast<int>(ids.size());
        vector<vector<PairStats>> stats(n, vector<PairStats>(n));
        size_t origins = 0, checked = 0;
        for (size_t t = model.earliestOriginRow(); t < series.rows() - cfg.features.horizonSteps; ++t) {
            auto snap = model.predictAt(series, t);
            auto tt = buildTravelTimeGraph(distances, snap);
            vector<vector<double>> cost(n, vector<double>(n, numeric_limits<double>::infinity()));
            for (const auto& d : distances) {
                const auto* f = snap.find(d.from);
                if (f && f->available)
                    cost[indexOf(ids, d.from)][indexOf(ids, d.to)] = d.distanceM * 60.0 / (f->speedMph * 1609.344);
            }
            ++origins;
            for (int u = 0; u < n; ++u) for (int v = 0; v < n; ++v) {
                if (u == v) continue;
                auto& st = stats[u][v];
                auto path = tt.graph.shortestPath(ids[u], ids[v]);
                vector<bool> seen(n, false);
                double expected = exhaustive(cost, u, v, seen);
                if (path.reachable != isfinite(expected) ||
                    (path.reachable && abs(path.totalCost - expected) > 1e-9 * max(1.0, expected)))
                    throw runtime_error("Dijkstra and exhaustive enumeration disagree");
                ++checked;
                if (!path.reachable) { ++st.unavailable; continue; }
                ++st.successful;
                string name;
                double pathCost = 0;
                for (size_t k = 0; k < path.path.size(); ++k) {
                    int x = indexOf(ids, path.path[k]);
                    if (k) { name += "-"; pathCost += cost[indexOf(ids, path.path[k-1])][x]; }
                    name += "R" + to_string(x+1);
                    if (k > 0 && k+1 < path.path.size() && x == 0) ++st.viaR1;
                }
                if (abs(pathCost - expected) > 1e-9 * max(1.0, expected)) throw runtime_error("returned path cost mismatch");
                ++st.paths[name];
                if (path.path.size() == 2) ++st.direct;
                if (isfinite(cost[u][v])) {
                    ++st.comparisons;
                    st.savings += cost[u][v] - path.totalCost;
                }
            }
        }
        cout << fixed << setprecision(4);
        cout << "ROUTE DIAGNOSTICS\n";
        cout << "origins=" << origins << " exhaustive_checks=" << checked << "\n";
        cout << "pair,successful,unavailable,unique,direct,via_R1,comparisons,mean_predicted_saving_min\n";
        for (int u = 0; u < n; ++u) for (int v = 0; v < n; ++v) {
            if (u == v) continue;
            auto& st = stats[u][v];
            size_t total = 0;
            for (const auto& p : st.paths) total += p.second;
            if (total != st.successful || total + st.unavailable != origins) throw runtime_error("frequency accounting mismatch");
            cout << "R" << u+1 << "->R" << v+1 << "," << st.successful << "," << st.unavailable << ","
                 << st.paths.size() << "," << st.direct << "," << st.viaR1 << "," << st.comparisons << ",";
            if (st.comparisons) cout << st.savings / st.comparisons;
            else cout << "n/a";
            cout << "\n";
            for (const auto& p : st.paths) cout << "  " << p.first << "," << p.second << "\n";
        }
        cout << "END ROUTE DIAGNOSTICS\n";
    } catch (const exception& e) {
        cerr << "ERROR: " << e.what() << "\n";
        return 1;
    }
}
