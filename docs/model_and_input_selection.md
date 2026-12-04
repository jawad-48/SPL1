# Model and input mode selection (Task 27)

## Motivation and architecture
The application layer composes the verified PredictionSession, DynamicRouter
and classifyRouteSnapshot functions. No forecast mathematics, graph weights,
routing algorithm, congestion thresholds or legacy CLI code is changed.
ApplicationConfig holds source, method, horizon, endpoints, optional row/time,
optional playback interval, CongestionPolicy and RouteConfig.
ApplicationSnapshot owns the original PredictionSnapshot and
ClassifiedRouteSnapshot plus a per-frame historicalEnded flag. The classified
view contains the DynamicRouteSnapshot, including both routes and leg labels.
This preserves original observations/provenance, rolling windows, predictions,
timestamps and unavailable reasons. Each accepted frame produces one coherent
result; rejected frames publish none.

## Selection and validation
The bounded executable application_selection_demo requires explicit --mode
historical|manual, --model persistence|lr|nn, --horizon 15|30,
--from SENSOR and --to SENSOR. Names R1..R6 (case-insensitive R) and the
six canonical IDs are accepted. Mode and model tokens are lowercase.
Historical-only options: --row N or --time "YYYY-MM-DD HH:MM:SS" (mutually
exclusive), --interval-ms N (positive integer). Defaults: row 0 and 1000 ms.
Manual mode rejects these options. Both modes accept --moderate-at MPH,
--free-flow-at MPH and --speed-floor MPH, default 30, 50 and 0 respectively.
Duplicate, unknown, missing or malformed options are errors. Config validation
also checks enums, endpoint aliases, supported civil timestamps on the
five-minute grid, positive ordered finite congestion thresholds and finite
nonnegative speed floor. Dataset-dependent row/time checks occur when
constructing the session; no nearest timestamp or alternate mode is substituted.

## Ownership and lifecycle
The demo loads the verified full 119-day processed series, constructs
SessionModels once, loads the directed distance table once and passes the
immutable model reference and series to ApplicationSession. The caller must
keep these alive and unchanged. The application owns a copy of the distance
records. Each explicit configuration change stages a replacement
PredictionSession and DynamicRouter before committing the new configuration;
a failed validation leaves the previous state intact. The small in-memory
distance table is revalidated by a new router, not reread from disk.
configure() always starts a fresh session (even if the settings are identical);
no cross-source history transfer, automatic model switching or silent fallback.
reset() restores the configured historical starting row or clears manual history,
resets the router and clears the latest application result without model
preparation. The lower-level API accepts an unprepared forecaster only for
isolated persistence testing, as allowed by PredictionSession.

advance() processes one historical frame; advanceElapsed(ms) delegates to the
deterministic clock and publishes every due frame in order, with the final-row
flag computed per snapshot. pause/resume delegate to the historical session.
Historical reset does not preload observations. Manual submitText delegates to
the Task 23 parser, preserving exact spacing, atomic rejection and recovery.
latest() is a const reference valid until a successful update/reset/configure;
returned snapshots are value copies. The session does not pretend a stale result
is current. Internal invariant failures are fatal errors, not routine rejected
input or fallback. The module is single-threaded.

## Demonstration
From the repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/application_selection_demo --help
    ./build/application_selection_demo --mode historical --model nn --horizon 15 --from R2 --to R6 --row 34264 --interval-ms 100
    ./build/application_selection_demo --mode manual --model lr --horizon 30 --from R2 --to R6 < tests/application_selection_input.txt

The historical demo advances up to eight frames using injected virtual elapsed
time, not real waiting. With start row 34264 it reaches the dataset end.
Manual reads alternating timestamp and six sensor=speed entries until 15
accepted frames or clean EOF; an incomplete final pair is a usage error.
Rejected frames allow retry without advancing. The provided example uses
illustrative speeds, missing R2 and R4, and one malformed retry. Both modes
print configuration, observation provenance, readiness, forecast speed,
classification, fastest and alternate route/ETA and leg labels; reset is
verified at the end. Demo exit codes: 0 normal completion (including valid
unavailable routes/EOF), 2 selection or incomplete-input error, 1 setup or
invariant failure. The bounded demo is not the final CLI; the existing routing
command and its exit codes are unchanged.

## Full verification and actual results
Implementation revision 40ba5f216082ff2d9ab0ef29e7aef05ebd7d628b passed
[regression](https://github.com/jawad-48/SPL1/actions/runs/47437528935) and
[full METR-LA](https://github.com/jawad-48/SPL1/actions/runs/47437528924).
All 30 fixture-compatible and eight full-data-only suites passed across the
two workflows (38 registered). No compiler warnings or errors were found.
One SessionModels owner is shared by the two application sessions across all
six configurations. Each replays 34,272 frames; manual readings are losslessly
formatted using max_digits10 and retain manual Unknown/Missing provenance.
A separate TrafficSimulation plus forecastStep, DynamicRouter and classifier
provide the historical reference. All forecast metadata, reasons, values,
windows, observation values/provenance, routes, alternative paths, ETAs, leg
costs and labels are compared. The historical and manual results preserve the
Task 25 R2->R6 route counts and Task 26 label distributions.

| Model | Horizon (min) | Routeable per source | Heavy | Moderate | Free-flowing | Unavailable |
|---|---:|---:|---:|---:|---:|---:|
| Persistence | 15 | 32234 | 10490 | 37696 | 144979 | 12467 |
| LR | 15 | 9464 | 2162 | 12606 | 41828 | 149036 |
| NN | 15 | 9464 | 1963 | 13231 | 41402 | 149036 |
| Persistence | 30 | 32234 | 10490 | 37696 | 144979 | 12467 |
| LR | 30 | 9464 | 1487 | 13112 | 41997 | 149036 |
| NN | 30 | 9464 | 1098 | 14153 | 41345 | 149036 |

Route denominator per source is 34,272 frames; classification denominator
per source/configuration is 205,632 sensor-origins. The learned-model cutoff
remains enforced. The comparison totals include unavailable results.
Actual CI output:
    APPLICATION_EQUIVALENCE configurations=12 frames=411264 source_comparisons=1233792 reference_comparisons=1233792 route_comparisons=411264 checkpoints_unchanged=12

All twelve selectable executable demonstrations completed (8 historical
frames reaching end and 15 accepted manual frames for each model/horizon).
All six manual demos rejected the invalid frame at count 9 and continued;
all twelve demos reset with models_ready=true frames=0. Empty manual EOF
also completed normally with zero accepted frames.
In the actual persistence 15-minute manual example, frames 6, 7, 8 used
R2->R6 3.0938 min, R2->R1->R6 1.9543 min and direct 3.0938 min,
respectively. Frame 9 had unavailable R2 and R4 and no route; malformed
input did not advance the state; frame 15 recovered direct 3.0938 min.
These are illustrative forecasts and snapshot ETAs, not measured trip times.

All 203 gradient comparisons, Tasks 20-24 each with 332,112 exact held-out
predictions, Task 24's 1,233,792 source comparisons, Task 25's 411,264
updates and 34,434 oracle checks, Task 26's 1,233,792 classifications and
307,090 leg labels reproduced. All Task 25/26 statistics and 118 legacy
routing diagnostics lines matched exactly after stripping log timestamps.
All 12 frozen checkpoints, both LR reports and Task 19 comparison reports
remained unchanged, including prediction SHA-256
7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7.
Full CI uses checksum-verified data, with no two-day fixture fallback.
Evidence comes from GitHub Actions, not a separate local build.

## Complexity and limitations
Configuration validation and construction are one-time per explicit
configuration change; the historical feed validates the regular timeline.
The shared model preparation is not repeated. A frame costs the sum of
existing prediction, routing and classification costs. Internal application
storage is one latest snapshot, plus bounded histories and static distance
records (O(S*d+E) for sensors S, lag d, edges E), excluding shared full data
and models. Returning K historical snapshots costs O(K*(S*d+L)) storage,
where L is the maximum number of route legs; K is bounded by remaining data.
The implementation preserves the upstream-speed, directed shortest-distance
waypoint and snapshot ETA assumptions and heuristic absolute-speed labels.
No live API, GUI or actual road-congestion accuracy claim is made. Task 28
should reuse parseApplicationSelection, describeSelection and ApplicationSession
while separating terminal rendering/input from reusable application logic.
Preserve the legacy routing CLI contract; do not duplicate forecasting or
routing algorithms.
