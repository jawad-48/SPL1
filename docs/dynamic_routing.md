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

## Actual verification results

Implementation 68908417c5d3402a38f3472765410eaf61845476 passed [regression](https://github.com/jawad-48/SPL1/actions/runs/47411092334) and [full METR-LA](https://github.com/jawad-48/SPL1/actions/runs/47411092248). 28 fixture-compatible and six full-only test suites passed across the workflows; no compiler warnings/errors were found. The full test processed 411,264 route updates and 34,434 independent simple-path oracle checks. All 12 checkpoint files, 203 gradient comparisons, five sets of 332,112 held-out forecasts, comparison reports, both LR reports, prediction SHA-256 and 118 legacy routing diagnostics lines remained unchanged.

Route change rate denominator is consecutive available frames; route frequency and mean savings denominator is available routes (all have a direct edge in the full topology). Recovery counts include first readiness. Learned configurations have 23,989 pre-cutoff unavailable frames, 9,464 available post-cutoff and 819 unavailable post-cutoff, per endpoint pair. Persistence has 32,234 available and 2,038 unavailable. These are model waypoint results, not measured trip-time improvements. Actual full statistics and representative examples:

```text
DYNAMIC_SWITCH method=P horizon=15 pair=R2>R6 row=6 before=R2>R6 before_eta=1.81099177 after=R2>R1>R6 after_eta=1.90226354
DYNAMIC_VIA method=P horizon=15 pair=R2>R6 row=6 path=R2>R1>R6 eta=1.90226354 direct_eta=1.91862084
DYNAMIC_SWITCH method=P horizon=15 pair=R2>R3 row=6 before=R2>R3 before_eta=3.30313812 after=R2>R1>R3 after_eta=3.46497638
DYNAMIC_VIA method=P horizon=15 pair=R2>R3 row=6 path=R2>R1>R3 eta=3.46497638 direct_eta=3.49944695
DYNAMIC_STATS method=P horizon=15 pair=R2>R6 frames=34272 available=32234 unavailable=2038 pre_available=22770 pre_unavailable=1219 post_available=9464 post_unavailable=819 losses=39 recoveries=40 changes=6399 consecutive_available=32194 eta_changes=31792 distinct=2 via=27023 direct_available=32234 faster_than_direct=27023 mean_saving_min=0.47142930 max_saving_min=24.46459430 oracles=6506
DYNAMIC_SEQUENCE method=P horizon=15 pair=R2>R6 path=R2>R1>R6 count=27023
DYNAMIC_SEQUENCE method=P horizon=15 pair=R2>R6 path=R2>R6 count=5211
DYNAMIC_STATS method=P horizon=15 pair=R2>R3 frames=34272 available=32234 unavailable=2038 pre_available=22770 pre_unavailable=1219 post_available=9464 post_unavailable=819 losses=39 recoveries=40 changes=6466 consecutive_available=32194 eta_changes=31793 distinct=4 via=27036 direct_available=32234 faster_than_direct=27036 mean_saving_min=1.00317256 max_saving_min=57.78308635 oracles=6573
DYNAMIC_SEQUENCE method=P horizon=15 pair=R2>R3 path=R2>R1>R3 count=26913
DYNAMIC_SEQUENCE method=P horizon=15 pair=R2>R3 path=R2>R1>R6>R3 count=110
DYNAMIC_SEQUENCE method=P horizon=15 pair=R2>R3 path=R2>R3 count=5198
DYNAMIC_SEQUENCE method=P horizon=15 pair=R2>R3 path=R2>R6>R3 count=13
DYNAMIC_VIA method=LR horizon=15 pair=R2>R6 row=23989 path=R2>R1>R6 eta=2.39180365 direct_eta=3.12951832
DYNAMIC_VIA method=LR horizon=15 pair=R2>R3 row=23989 path=R2>R1>R3 eta=4.14529083 direct_eta=5.70804983
DYNAMIC_SWITCH method=LR horizon=15 pair=R2>R6 row=24186 before=R2>R1>R6 before_eta=1.87824173 after=R2>R6 after_eta=1.90630080
DYNAMIC_SWITCH method=LR horizon=15 pair=R2>R3 row=24186 before=R2>R1>R3 before_eta=3.41711183 after=R2>R3 after_eta=3.47697596
DYNAMIC_STATS method=LR horizon=15 pair=R2>R6 frames=34272 available=9464 unavailable=24808 pre_available=0 pre_unavailable=23989 post_available=9464 post_unavailable=819 losses=16 recoveries=17 changes=907 consecutive_available=9447 eta_changes=9430 distinct=2 via=8718 direct_available=9464 faster_than_direct=8718 mean_saving_min=0.41847868 max_saving_min=5.48081969 oracles=975
DYNAMIC_SEQUENCE method=LR horizon=15 pair=R2>R6 path=R2>R1>R6 count=8718
DYNAMIC_SEQUENCE method=LR horizon=15 pair=R2>R6 path=R2>R6 count=746
DYNAMIC_STATS method=LR horizon=15 pair=R2>R3 frames=34272 available=9464 unavailable=24808 pre_available=0 pre_unavailable=23989 post_available=9464 post_unavailable=819 losses=16 recoveries=17 changes=915 consecutive_available=9447 eta_changes=9430 distinct=3 via=8714 direct_available=9464 faster_than_direct=8714 mean_saving_min=0.88668385 max_saving_min=11.61153790 oracles=983
DYNAMIC_SEQUENCE method=LR horizon=15 pair=R2>R3 path=R2>R1>R3 count=8707
DYNAMIC_SEQUENCE method=LR horizon=15 pair=R2>R3 path=R2>R1>R6>R3 count=7
DYNAMIC_SEQUENCE method=LR horizon=15 pair=R2>R3 path=R2>R3 count=750
DYNAMIC_VIA method=NN horizon=15 pair=R2>R6 row=23989 path=R2>R1>R6 eta=2.39100541 direct_eta=3.17770929
DYNAMIC_VIA method=NN horizon=15 pair=R2>R3 row=23989 path=R2>R1>R3 eta=4.12939492 direct_eta=5.79594721
DYNAMIC_SWITCH method=NN horizon=15 pair=R2>R6 row=24178 before=R2>R1>R6 before_eta=1.95653070 after=R2>R6 after_eta=1.94225260
DYNAMIC_SWITCH method=NN horizon=15 pair=R2>R3 row=24178 before=R2>R1>R3 before_eta=3.54118249 after=R2>R3 after_eta=3.54254983
DYNAMIC_STATS method=NN horizon=15 pair=R2>R6 frames=34272 available=9464 unavailable=24808 pre_available=0 pre_unavailable=23989 post_available=9464 post_unavailable=819 losses=16 recoveries=17 changes=1222 consecutive_available=9447 eta_changes=9430 distinct=2 via=8020 direct_available=9464 faster_than_direct=8020 mean_saving_min=0.39915013 max_saving_min=2.44347008 oracles=1291
DYNAMIC_SEQUENCE method=NN horizon=15 pair=R2>R6 path=R2>R1>R6 count=8020
DYNAMIC_SEQUENCE method=NN horizon=15 pair=R2>R6 path=R2>R6 count=1444
DYNAMIC_STATS method=NN horizon=15 pair=R2>R3 frames=34272 available=9464 unavailable=24808 pre_available=0 pre_unavailable=23989 post_available=9464 post_unavailable=819 losses=16 recoveries=17 changes=1224 consecutive_available=9447 eta_changes=9430 distinct=3 via=8012 direct_available=9464 faster_than_direct=8012 mean_saving_min=0.84576040 max_saving_min=5.18499623 oracles=1293
DYNAMIC_SEQUENCE method=NN horizon=15 pair=R2>R3 path=R2>R1>R3 count=8002
DYNAMIC_SEQUENCE method=NN horizon=15 pair=R2>R3 path=R2>R1>R6>R3 count=10
DYNAMIC_SEQUENCE method=NN horizon=15 pair=R2>R3 path=R2>R3 count=1452
DYNAMIC_SWITCH method=P horizon=30 pair=R2>R6 row=6 before=R2>R6 before_eta=1.81099177 after=R2>R1>R6 after_eta=1.90226354
DYNAMIC_VIA method=P horizon=30 pair=R2>R6 row=6 path=R2>R1>R6 eta=1.90226354 direct_eta=1.91862084
DYNAMIC_SWITCH method=P horizon=30 pair=R2>R3 row=6 before=R2>R3 before_eta=3.30313812 after=R2>R1>R3 after_eta=3.46497638
DYNAMIC_VIA method=P horizon=30 pair=R2>R3 row=6 path=R2>R1>R3 eta=3.46497638 direct_eta=3.49944695
DYNAMIC_STATS method=P horizon=30 pair=R2>R6 frames=34272 available=32234 unavailable=2038 pre_available=22770 pre_unavailable=1219 post_available=9464 post_unavailable=819 losses=39 recoveries=40 changes=6399 consecutive_available=32194 eta_changes=31792 distinct=2 via=27023 direct_available=32234 faster_than_direct=27023 mean_saving_min=0.47142930 max_saving_min=24.46459430 oracles=6506
DYNAMIC_SEQUENCE method=P horizon=30 pair=R2>R6 path=R2>R1>R6 count=27023
DYNAMIC_SEQUENCE method=P horizon=30 pair=R2>R6 path=R2>R6 count=5211
DYNAMIC_STATS method=P horizon=30 pair=R2>R3 frames=34272 available=32234 unavailable=2038 pre_available=22770 pre_unavailable=1219 post_available=9464 post_unavailable=819 losses=39 recoveries=40 changes=6466 consecutive_available=32194 eta_changes=31793 distinct=4 via=27036 direct_available=32234 faster_than_direct=27036 mean_saving_min=1.00317256 max_saving_min=57.78308635 oracles=6573
DYNAMIC_SEQUENCE method=P horizon=30 pair=R2>R3 path=R2>R1>R3 count=26913
DYNAMIC_SEQUENCE method=P horizon=30 pair=R2>R3 path=R2>R1>R6>R3 count=110
DYNAMIC_SEQUENCE method=P horizon=30 pair=R2>R3 path=R2>R3 count=5198
DYNAMIC_SEQUENCE method=P horizon=30 pair=R2>R3 path=R2>R6>R3 count=13
DYNAMIC_VIA method=LR horizon=30 pair=R2>R6 row=23989 path=R2>R1>R6 eta=2.36396887 direct_eta=3.03176577
DYNAMIC_VIA method=LR horizon=30 pair=R2>R3 row=23989 path=R2>R1>R3 eta=4.11512786 direct_eta=5.52975516
DYNAMIC_SWITCH method=LR horizon=30 pair=R2>R6 row=24186 before=R2>R1>R6 before_eta=1.89866821 after=R2>R6 after_eta=1.93344725
DYNAMIC_SWITCH method=LR horizon=30 pair=R2>R3 row=24186 before=R2>R1>R3 before_eta=3.45278588 after=R2>R3 after_eta=3.52648942
DYNAMIC_STATS method=LR horizon=30 pair=R2>R6 frames=34272 available=9464 unavailable=24808 pre_available=0 pre_unavailable=23989 post_available=9464 post_unavailable=819 losses=16 recoveries=17 changes=602 consecutive_available=9447 eta_changes=9430 distinct=2 via=9063 direct_available=9464 faster_than_direct=9063 mean_saving_min=0.40254796 max_saving_min=4.04724586 oracles=670
DYNAMIC_SEQUENCE method=LR horizon=30 pair=R2>R6 path=R2>R1>R6 count=9063
DYNAMIC_SEQUENCE method=LR horizon=30 pair=R2>R6 path=R2>R6 count=401
DYNAMIC_STATS method=LR horizon=30 pair=R2>R3 frames=34272 available=9464 unavailable=24808 pre_available=0 pre_unavailable=23989 post_available=9464 post_unavailable=819 losses=16 recoveries=17 changes=604 consecutive_available=9447 eta_changes=9430 distinct=3 via=9060 direct_available=9464 faster_than_direct=9060 mean_saving_min=0.85267160 max_saving_min=8.57433190 oracles=672
DYNAMIC_SEQUENCE method=LR horizon=30 pair=R2>R3 path=R2>R1>R3 count=9059
DYNAMIC_SEQUENCE method=LR horizon=30 pair=R2>R3 path=R2>R1>R6>R3 count=1
DYNAMIC_SEQUENCE method=LR horizon=30 pair=R2>R3 path=R2>R3 count=404
DYNAMIC_VIA method=NN horizon=30 pair=R2>R6 row=23989 path=R2>R1>R6 eta=2.38562881 direct_eta=3.09922790
DYNAMIC_VIA method=NN horizon=30 pair=R2>R3 row=23989 path=R2>R1>R3 eta=4.14113590 direct_eta=5.65280197
DYNAMIC_SWITCH method=NN horizon=30 pair=R2>R6 row=24180 before=R2>R1>R6 before_eta=1.94849317 after=R2>R6 after_eta=1.91107062
DYNAMIC_SWITCH method=NN horizon=30 pair=R2>R3 row=24180 before=R2>R1>R3 before_eta=3.54980981 after=R2>R3 after_eta=3.48567583
DYNAMIC_STATS method=NN horizon=30 pair=R2>R6 frames=34272 available=9464 unavailable=24808 pre_available=0 pre_unavailable=23989 post_available=9464 post_unavailable=819 losses=16 recoveries=17 changes=1125 consecutive_available=9447 eta_changes=9430 distinct=2 via=8310 direct_available=9464 faster_than_direct=8310 mean_saving_min=0.37453863 max_saving_min=1.84642197 oracles=1193
DYNAMIC_SEQUENCE method=NN horizon=30 pair=R2>R6 path=R2>R1>R6 count=8310
DYNAMIC_SEQUENCE method=NN horizon=30 pair=R2>R6 path=R2>R6 count=1154
DYNAMIC_STATS method=NN horizon=30 pair=R2>R3 frames=34272 available=9464 unavailable=24808 pre_available=0 pre_unavailable=23989 post_available=9464 post_unavailable=819 losses=16 recoveries=17 changes=1131 consecutive_available=9447 eta_changes=9430 distinct=3 via=8302 direct_available=9464 faster_than_direct=8302 mean_saving_min=0.79335947 max_saving_min=3.91174865 oracles=1199
DYNAMIC_SEQUENCE method=NN horizon=30 pair=R2>R3 path=R2>R1>R3 count=8301
DYNAMIC_SEQUENCE method=NN horizon=30 pair=R2>R3 path=R2>R1>R6>R3 count=1
DYNAMIC_SEQUENCE method=NN horizon=30 pair=R2>R3 path=R2>R3 count=1162
DYNAMIC_EQUIVALENCE frames_per_configuration=34272 configurations=6 pairs=2 updates=411264 oracle_checks=34434 checkpoints_unchanged=12
```

Actual demonstration (real static distance table, illustrative manual speeds): R2->R6 3.0938 min at frame 6, R2->R1->R6 1.9543 min at frame 7, direct 3.0938 min at frame 8, unavailable at frame 9 after missing R2, recovered direct 3.0938 min at frame 15. Historical final NN 15-minute forecast: best R2->R1->R6 1.8997 min, alternative direct 1.9102 min. Both demos passed. Evidence is CI execution rather than local terminal execution.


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
