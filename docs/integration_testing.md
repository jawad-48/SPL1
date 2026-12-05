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

Actual verification results pending.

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
