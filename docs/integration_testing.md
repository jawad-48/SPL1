# Backend integration testing (Task 29)

## Scope and test-suite audit

Starting main: 0ec0c3d937ce23303ff62a303d3bd98f4e80ffbb.
Task 28 regression and full-data workflows passed. All 40 registered
suites were inspected by registration and test source (31 fixture-compatible,
nine full-only). The table below uses names without the test_ prefix;
"full" means the separately registered _full invocation of the same test.

| Requirement | Existing suites | Coverage / remaining integration risk |
|---|---|---|
| Data and provenance | baseline_data, cleaning, sample_partitions | Schema, causal missing treatment, chronological eligibility; app construction must also respect absolute time grid |
| Baseline models | baseline_model, baseline_end_to_end | Regression, metrics and fixture end-to-end pipeline |
| Numerical correctness | math_utils, neural_network, neural_forward, neural_backpropagation, neural_training, neural_validation | Shapes, initialization, forward, gradients, fitting, selection |
| Checkpoint and comparison | neural_checkpoint, forecast_comparison | Serialization, invalid metadata, prediction comparison |
| Graph and routing | graph, travel_time, speed_forecaster, route_integration, route_diagnostics | Directed shortest paths, oracle, conversion, legacy model reuse, missing data |
| Legacy CLI | routing_cli, routing_executable, clock_origin, unavailable_sensor | Arguments, exit codes, clock origin, missing source |
| Unified inference | window_forecaster, window_forecaster_full, traffic_window, traffic_window_full | Six consecutive readings, direct inference, timestamp and readiness contracts |
| Historical/manual sources | traffic_feed, traffic_feed_full, manual_traffic_input, manual_traffic_input_full | Feed order, clock, parser, missing, recovery, source equivalence |
| Prediction session | prediction_session, prediction_session_full | Continuous updates, snapshots, full-source equivalence |
| Dynamic routes | dynamic_routing, dynamic_routing_full | Independent oracle, route availability and full route statistics |
| Congestion | congestion, congestion_full | Threshold boundaries, policy, raw speed and route preservation |
| Application | application_session, application_session_full | Configuration, resets, all twelve full-data combinations |
| Terminal | continuous_cli, continuous_cli_full | Stream commands, presentation, all twelve bounded configurations |

The existing full suites intentionally overlap at module boundaries.
Retaining those checks protects prior independently verified contracts;
duplicating all 119-day passes in another test would add little evidence.
This audit is requirement-based, not instrumented source-code coverage.

## Prioritized risks and new tests

High priority: disagreement between absolute timestamp requirements,
stale clock state at controller handoff, rejected-frame mutation, shared
session interference, inconsistent metadata across the full application,
and future leakage around the learned-model cutoff.
Medium priority: equal-cost alternatives, same endpoints, policy changes,
unreachable sparse topology and snapshot ownership.

test_application_lifecycle reproduces the timestamp/clock defects.
test_application_integration uses production ApplicationSession,
WindowForecaster and renderer, with deterministic synthetic workflows and
a separate bounded full-data mode. An independent exhaustive simple-path
oracle checks fastest and second distinct waypoint costs, with relative/
absolute tolerance 1e-10. It does not replace production Dijkstra.
The fixture uses reordered mixed IDs and aliases, ties, speed changes,
missing source and independent missing destination/intermediate readings,
eight rejected input variants, corrected retry, partial virtual intervals,
pause/resume, end/reset, independent session state, custom label policy,
routing floor, same endpoint and unreachable sparse topology.

The full-data integration harness shares a single immutable SessionModels
owner, runs all twelve source/model/horizon choices near historical end,
uses a second endpoint pair including identical endpoints, and compares
historical and losslessly text-converted manual results. It also compares
single-step and batch playback at the learned training cutoff while
changing only later observations in a separate in-memory copy, without
refitting the models or altering real data files. It exercises first-row
warmup and final targets beyond the dataset end. The existing Task 27
full-data harness independently checks all twelve configurations through
all 34,272 timestamps; Task 28 checks the stream and actual CLI. Earlier
tests cover malformed files/checkpoints, dimensions, invalid numerical
inputs, threshold neighbors and legacy CLI behavior. The new tests do
not duplicate all those unit tests.

## Snapshot invariants

Six canonical sensor IDs, chronological rolling history, observation and
forecast metadata, source and historical-row provenance, target equal to
origin plus horizon, sequence count, valid reasons for unavailability,
unaltered raw forecasts, separate routing restriction and classification,
consistent route metadata, simple waypoint sequences and leg endpoints,
independent leg cost formula and ETA sum, distinct second-best path,
and final-origin termination. For ready windows compare directly against
WindowForecaster. For equivalent inputs compare forecasts, observations,
windows, routes and legs; source provenance is intentionally different.
Terminal rendering is compared for same-source equivalent results.

## Reproduced defects

Regression reproduction revision 0c7f8b0d63b316ccef5d54dcc955c51108a8c12a:
https://github.com/jawad-48/SPL1/actions/runs/47519528380
The failing log reported INTEGRATION_OFF_GRID_REJECTED=false and
INTEGRATION_FRESH_CLOCK=false result=0 frames=0.

1. HistoricalFeed accepts regularly spaced relative timestamps, but
   DynamicRouter requires absolute five-minute alignment. ApplicationSession
   now validates absolute grid and supported civil timestamp bounds (including
   room for both forecast horizons) before creating a historical session.
   Relative-time lower-level fixtures are unchanged.
2. Empty CLI application sessions could retain a paused clock or partial
   elapsed interval. The controller now resets the already validated empty
   session to its configured initial state before accepting commands.
   Nonempty or mismatching sessions still reject. This does not reprepare
   models. Normal fresh startup and established CLI output remain unchanged.

## Actual verification results

Corrected implementation revision fe8f6f417778e5b8ba9bff80a189391786a2805a
passed [regression CI](https://github.com/jawad-48/SPL1/actions/runs/47519812816)
and [full METR-LA CI](https://github.com/jawad-48/SPL1/actions/runs/47519812818).
The corrected fixture regression executed 33 compatible suites successfully
and intentionally skipped ten full-only suites (43 registered); full CI
explicitly executed the ten full-only tests and the 33 regression suites.
No compiler warnings or errors were found in the corrected logs.

Actual new test output:
    INTEGRATION_OFF_GRID_REJECTED=true
    INTEGRATION_FRESH_CLOCK=true result=0 frames=1
    INTEGRATION_FIXTURE frames=64 assertions=6236 route_checks=35 direct_checks=168 rejected=8
    INTEGRATION_FULL configurations=12 frames=107 assertions=8836 route_checks=56 direct_checks=210 cutoff_available=6 future_isolation=true

The snapshot counts represent calls to the new invariant checker, not
all frames processed by the older harnesses or all operations in the new
tests. The new full test includes 48 historical and 48 manual final-window
snapshots across twelve configurations, ten historical cutoff snapshots
and one first-row snapshot; the cutoff comparison also advances a separate
ten-frame reference session. The route_checks count includes reachable
best and alternative route results whose legs and total ETA were checked.
The independent simple-path oracle is applied at each invariant-checked
snapshot. direct_checks counts ready windows compared to direct inference.
The six available predictions at the cutoff and the future-isolation
comparison are actual full-data results. The fixture test rejects eight
malformed or temporally invalid submissions without changing state.
The assertions are executed check() calls, not formal code coverage.

Full-data regression reproduced the established protocol: 119 days,
34,272 timestamps and six sensors, 70/15/15 chronological partitioning,
causal missing treatment, measured-only targets and the frozen models.
All 203 numerical gradients passed. Tasks 20-24 each reproduced 332,112
held-out forecasts at zero maximum absolute difference; Task 24 retained
1,233,792 cross-source comparisons. Task 25 retained 411,264 dynamic
routing updates and 34,434 oracle checks. Task 26 retained 1,233,792 labels,
205,632 route views and 307,090 route-leg labels. Task 27 retained twelve
configurations, 411,264 frames, 1,233,792 source and 1,233,792 reference
comparisons, and 411,264 route comparisons. Task 28 retained twelve CLI
configurations, 138 bounded frames, 828 sensor rows and 276 route views.
All earlier dynamic-routing, congestion and application/CLI statistic
lines matched the Task 28 logs, and all 118 legacy route diagnostic lines
matched exactly after removing CI timestamps. Both LR reports and
Task 19 comparison reports were reproduced, with prediction SHA-256
7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7.
The existing full harnesses verified all twelve checkpoint files remained
byte-identical; the new integration uses the immutable owner without
independent instrumentation of preparation call counts. Model reuse also
follows the API structure, which exposes no mutable preparation operation.
Existing tests and demonstrations cover the wider set of numerical,
parser, CLI and checkpoint error cases; this new harness intentionally
does not independently duplicate all of them. Verification evidence is
from GitHub Actions, not an independent local build.

## Reproduce

From repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    ctest --test-dir build --output-on-failure
    cmake --build build --target setup_full_data
    ./build/test_application_lifecycle
    ./build/test_application_integration
    ./build/test_application_integration --full

The fixture workflow intentionally skips full-only tests if full data are
absent; full CI explicitly runs them with checksum-verified setup.
No GUI, live traffic source, model tuning or new production algorithm is
introduced. Waypoint routing, upstream speed assumptions, snapshot ETAs
and heuristic congestion labels remain modelling limitations.
