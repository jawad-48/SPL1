# Congestion classification (Task 26)

## Motivation and policy
Congestion labels interpret forecast speeds for presentation only. The default
policy is deliberately fixed before evaluation: heavy for 0 < mph < 30,
moderate for 30 <= mph < 50, free-flowing for mph >= 50. Unavailable forecasts
or nonpositive/nonfinite speeds are unavailable, never free-flowing. Both
thresholds are configurable, finite, positive and strictly increasing.
These absolute-speed labels are illustrative heuristics, not validated
traffic-engineering standards or observed congestion ground truth.
Sensor-specific free-flow references could improve interpretation, but
would require training-only reference estimation and separate validation.
No thresholds were fitted or tuned on held-out data.

## API and integration
CongestionPolicy, CongestionLevel, SensorCongestion, CongestionSnapshot,
LegCongestion and ClassifiedRouteSnapshot provide machine-readable results.
classifyForecast preserves the entire raw WindowForecast, including its
availability flag, speed, model reason and timestamps; classification adds
an independent label and reason. classifySnapshot validates metadata using
the existing Task 25 adapter, then classifies original raw predictions
in canonical sensor order, not routing-filtered speeds.
classifyLatest reads the session's current accepted snapshot or returns
nullopt before initialization/reset. Classification is stateless: every
accepted frame is classified afresh, a rejected frame publishes no new
labels, and resetting the source session removes its latest snapshot.
Previously returned value copies remain historical results and are not
implicitly current.

classifyRouteSnapshot validates source/method/horizon/origin/target/frame
sequence, historical-row provenance, canonical sensor IDs and original
speeds against the route snapshot, then attaches labels to best and
alternative legs by the upstream sensor's forecast. It preserves the
complete original route snapshot, including graph-derived leg costs,
waypoint paths, ETA, reasons and direct ETA, without recalculating any
route. A routing speed floor can disable a route while a positive raw
forecast still has a valid congestion label. An unavailable route and
an unavailable sensor classification are independent concepts.
Labels apply to the forecast target, not present-day observations.

## Demonstration
From repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/congestion_demo

Eight historical NN 15-minute frames and fifteen illustrative manual
persistence 15-minute frames share the full-data prepared model owner.
The manual R1 sequence crosses 29.99, 30, 49.99 and 50 mph, R4 becomes
unavailable and recovers after six valid frames, malformed input leaves
the latest timestamp unchanged, and reset clears the latest results.
Both best and alternative route legs display their upstream label.
Manual speeds are illustrative, not measured traffic.

## Verification protocol
Unit tests cover default/custom thresholds, nextafter boundary neighbors,
invalid policies, missing/nonfinite/nonpositive speeds, raw speed and
metadata preservation, canonical ordering, stale/mismatched route
snapshots, independent routing availability, manual transitions, rejected
input and reset. The full test processes all 34,272 synchronized frames
for each of six model/horizon combinations, compares all six labels per
frame against independent literal conditions, compares per-sensor totals,
and checks the unchanged original route and every leg in the classification
view. All configurations use R2->R6 for route integration. Task 25's
separate full verification preserves both endpoint-pair statistics.
Per-configuration distribution denominator is 205,632 sensor-origins;
per-sensor denominator is 34,272. Available count is heavy+moderate+free.
Unavailable categories use the original reason and rolling window state:
cutoff (ready but learned origin before training cutoff), warming-up,
interrupted/missing history, or other invalid/unavailable forecast.
Transitions count consecutive different labels including unavailable;
representative available-to-available transitions are printed. No measured
future-target comparison or claim of classification accuracy is made.
All twelve checkpoint bytes are compared before/after.

Actual verification results pending.

## Complexity and limitations
One speed classification is O(1). Canonical snapshot validation and
ordering is O(S^2) for S=6 sensors; labeling L route legs is O(S*L).
The view copies only the current forecast metadata and route/leg results;
storage is O(S+L). No model training, data loading or Dijkstra is performed
by classification. The static distance table contains directed shortest
road distances, not physical adjacent road segments. A point speed label
does not establish congestion on a whole physical leg; ETA is still a
snapshot estimate. No actual live traffic, final mode selection, final CLI
or GUI is implemented here.
