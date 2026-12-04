# Dynamic graph and route updates (Task 25)

## Architecture
DynamicRouter consumes one baseline::PredictionSnapshot per accepted frame.
The adapter converts its forecasts to routing::ForecastSnapshot, retaining
origin/target, method, horizon and session frame sequence in the enclosing
DynamicRouteSnapshot. Historical row is optional; manual input uses
NO_HISTORICAL_ROW only in the legacy adapter and has no dataset row.
The original prediction snapshot is never mutated. The static directed
distance table is copied and validated once at construction. Canonical
endpoints support R1..R6 or sensor IDs. The existing route planner, graph
and alternative planner compute a new result for each snapshot, without
retraining, rereading speeds or modifying the topology.

## Validation and availability
The adapter validates source, method, horizon, five-minute origin grid,
target arithmetic, frame timestamp, nonzero accepted count, source-specific
row semantics, six unique approved sensor IDs and every prediction's
method/horizon/origin/target. Forecast order is normalized. The router
rejects stale or nonadvancing frame counts/timestamps/rows and incompatible
source/method/horizon; reset() clears the latest route for a new session.
Skipped snapshots are allowed if sequence and timestamp advance. A rejection
never replaces the previous result. The latest result is a const reference
valid until update/reset; returned updates contain value copies.

Unavailability is not malformed metadata. Missing forecasts retain their
reason. A nonpositive/nonfinite available forecast, speed below an optional
finite nonnegative floor, or a forecast that cannot price all its outgoing
edges is marked routing-unavailable without substituting a speed. Raw
forecast speed remains unchanged; all outgoing edges of that sensor are
omitted. A current unavailable route replaces any older available route.
The source must be available, even for a zero-distance same-endpoint route.
A destination's own speed is not needed to arrive. Unreachable ETA remains
infinity with empty path and explicit reason. A missing alternative has
current metadata and its own reason. Legacy routing errors remain unchanged.

## Routing mathematics and example
Every directed leg U->V costs distance_m / (forecast_mph(U) * 26.8224)
minutes. Dijkstra minimizes the sum of these positive weights. The alternative
planner excludes each best-path edge in turn and keeps the cheapest distinct
reachable waypoint sequence. No physical road-disjointness is implied.
The direct ETA is reported separately when the direct edge exists.

Synthetic test distances: R2->R6 3000 m, R2->R1 1000 m, R1->R6 2500 m.
With R2=30 mph, R1=30 mph, direct cost is 3000/(30*26.8224) minutes
versus 3500/(30*26.8224) via R1. At R1=75 mph, the via cost becomes
1000/(30*26.8224)+2500/(75*26.8224), strictly less than the direct.
Returning R1 to 30 mph restores the direct optimum. The tests use all six
approved vertices and never change the actual dataset or distances.

## Demonstration
From the repository root, build and run:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/dynamic_routing_demo

Eight final historical NN 15-minute frames and fifteen illustrative manual
persistence 15-minute frames share one prepared model owner. Both use the
actual directed distance table and R2->R6. The manual demo changes R1
speed, causing direct-via-direct updates, then explicitly marks R2 missing
and shows recovery after six valid observations. Each snapshot prints
source, origin/target, forecasts, best and alternative routes and leg details.
The illustrative manual inputs are not actual historical or live traffic.

## Full-data verification protocol
Run test_dynamic_routing --full using checksum-verified 119-day data.
All 34,272 frames per method/horizon are processed for R2->R6 and R2->R3
(six configurations, two pairs). Count route availability, losses and
recoveries (including initial warmup-to-ready), changes only between
consecutive available frames, ETA changes, distinct sequences, via routes,
and direct-versus-best savings. Pre-cutoff is rows 0..23988; post-cutoff
is rows 23989..34271. Persistence is permitted before the learned cutoff.
Report sequence frequencies, examples and the exact denominator for rates.
Mean savings includes zero saving direct routes and uses available direct
routes as denominator. Route costs are checked on every available best path;
an independent exhaustive simple-path oracle checks best/second-best costs
at every 997th row, cutoff, final row and every path change including
availability transitions. All 12 frozen checkpoint bytes are compared.
Prior forecast equivalence and legacy routing checks remain separate.

Actual verification results pending.

## Complexity and limits
For V vertices and E directed edges, adapter O(V^2), edge validation
O(VE), graph construction (existing linear sensor lookup and set checks)
O(E(V+log E)), Dijkstra O((V+E)log V); the second-best planner tries at
most V-1 edge exclusions, each rebuilding the graph and running Dijkstra.
Only the latest snapshot and static distances are stored (O(V+E)).
V=6, E=30. No new production shortest-path algorithm is introduced.
The independent exhaustive oracle is test-only and is feasible for six
vertices. The table contains directed shortest-road distances between
sensor locations, not adjacent physical road segments. One upstream point
speed prices an entire leg. ETA is a snapshot at one predicted traffic
time, not a time-dependent navigation simulation. No claim of measured
trip-time savings or physical route accuracy is made. No congestion
classification, mode selection, final CLI, live API or GUI in this task.
