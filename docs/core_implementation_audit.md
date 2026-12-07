# Core implementation audit and finalization — revised Task 30

## Scope and source basis
Starting main: 1ca2a07ac3816404c871a36fff05608af95cda79.
Task 29 final regression 47520245644 and full METR-LA 47520245655
passed. The deferred feature/gui-foundation branch remains at
30bd4a6ea9514d618fac15fb6e550eebd39e4a49; its regression 47556635349
and full workflow 47556635410 passed. No GUI files or dependencies are
merged. Student instruction supersedes the graphical roadmap; this is a
core C++17 project audit, not another model-development phase.

Requirements cross-checked against the original five-slide SPL-1 proposal
presentation, Task 01 updated specification, current README, technical
audit and the actual production implementation. The proposal described
moving-average baseline, LR, NN, classification, Dijkstra, MAE/RMSE and
an output demonstration. The updated Task 01 specification adopted
persistence as baseline, specified six readings, historical/simulated
streaming/manual modes and a GUI subject to approval. GUI is now
explicitly deferred by the student; no independent supervisor approval
or amended signed proposal is claimed. The original illustrative km/h
outputs are not measurements; actual METR-LA uses mph.

## Requirement-to-implementation matrix
| Requirement | Production modules/evidence | Audit outcome |
|---|---|---|
| C++17 from scratch, no external ML library | CMakeLists, math_utils, linear_regression, neural_* | Implemented; STL, custom C++ math |
| Causal data cleaning | tools/prepare_data, data_pipeline, validate_data, traffic_data | Implemented; provenance validated at setup |
| Full 119-day selected dataset | setup_full_data, verify_full_dataset, WindowForecaster | Implemented; runtime grid/provenance gap corrected below |
| Baseline | WindowForecaster persistence = x[0] | Implemented; revised specification supersedes moving average |
| LR | linear_regression, fitComparisonLinear | Implemented; train-only standardization and GD |
| Feedforward NN | neural_network, neural_backpropagation, neural_training, neural_checkpoint | Implemented; validation-selected 6-8-1 or 6-16-1 frozen inference |
| Fair comparison | sample_partitions, forecast_comparison | Implemented; same per-horizon held-out origins and measured targets |
| Forecast horizon/history | features, traffic_window, window_forecaster | Six five-minute readings; 15/30-minute forecasts |
| Dynamic routing | travel_time_graph, graph, route_planner, dynamic_routing | Implemented; model-priced directed waypoints |
| Alternative route | planAlternativeFromSnapshot | Distinct waypoint sequence, not physical disjointness |
| Congestion categories | congestion | Implemented as illustrative speed thresholds, not validated actual congestion |
| Historical and simulated streaming | traffic_feed, prediction_session, continuous_cli | Integrated virtual-clock playback, accelerated; standalone paced feed demonstration also exists |
| Manual input | manual_traffic_input, application_session, continuous_cli | Integrated chronological synchronized frames, atomic rejection |
| Continuous predictions/routes | application_session, continuous_routing | Integrated, not isolated demonstration |
| User-facing output | continuous_cli | Full CLI; no graphical dependency |
| Automated testing | 43 Task 29 registered CTest suites | Reuse all existing checks; targeted rejection cases added to existing window suite |
| Documentation and release | README, docs/technical_audit.md, technical reports | Overview and roadmap refreshed; final release Task 35 |
| GUI | Preserved separate preparation branch | Deferred; not implemented or counted complete |

## Data and chronology
Pinned raw HDF5 SHA-256 is
64784b76d6fb8ec9bff4b6decafb354da2bb37840468fdccee5044e511277c05.
setup_full_data verifies the raw archive, C++ verify_full_dataset verifies
identity against the original sample (legacy sample has a documented
+21600 second offset of unknown cause), prepare_data produces ignored
processed CSV and status sidecar, validate_data checks cleaned values,
provenance and distance records against source. 34,272 timestamps from
2012-03-01 00:00:00 through 2012-06-27 23:55:00, 300-second grid; raw 207
sensors, selected 6. R1..R6 = 716328,716331,716337,717446,717456,773062.
Existing full-data evidence: 205,632 selected cells, 192,068 measured,
2,277 causal forward fills, 11,287 missing. Zero/negative/invalid raw
speeds are missing. Forward fill at most six consecutive missing
observations; no backward fill. Processed M/I/X correspond to finite
positive measured/imputed or missing NaN. U is permitted for generic
loader and manual source, not for the prepared full-data experiment.
No default fixture fallback. The legacy single-origin executable still
accepts explicitly supplied fixture paths for diagnostics.

WindowForecaster.prepare now verifies exact dimensions, all original
calendar timestamps and status/speed consistency before checkpoint access
or training. It also checks frozen checkpoint metadata, train/validation
counts and training scalers. These runtime checks are not a cryptographic
hash of all processed bytes or proof of raw identity. Run setup_full_data
to restore independently validated processed data. A changed held-out
speed that preserves structure is not necessarily detected at runtime.
No need to add an unrequested full runtime hash protocol now.

Training [0,23990), validation [23990,29131), test [29131,34272).
Features newest first, six consecutive observations t-25, t-20, t-15,
t-10, t-5 and t minutes. Six five-minute samples are a nominal 30-minute
window, but timestamp span is 25 minutes; a strict 30-minute elapsed
span needs seven samples and a separate agreed protocol. Target t+15 or
t+30. No future target required for inference. Training retains usable
imputed values, held-out targets must be measured. Shared partitioner
requires validation origin >=23989, test origin >=29130. Runtime learned
inference before training cutoff is unavailable; validation replay of
validation-selected NN is retrospective, not an independent prospective
deployment. Test metrics are the independent held-out evidence under
the established protocol. Do not tune on test outcomes.

## Forecasting and scientific comparison
Persistence returns the newest eligible speed for either horizon.
LR fits training-only standardized features and targets by batch GD
with finite checks and independent OLS diagnostic. Its objective is
half mean squared residual; output is inverse-standardized into mph.
NN has 6 input values, 8 or 16 ReLU hidden units and one linear output
(65 or 129 parameters respectively). The three frozen candidates are
6-8-1 at rates 0.02 and 0.005 and 6-16-1 at rate 0.02. Actual checkpoint
metadata confirms R1 at 15 minutes selected 6-8-1 (candidate 0); the
other eleven selected 6-16-1 (candidate 2). Candidate 1 was not selected.
He hidden and Glorot output initialization; deterministic
candidate selection, MSE backpropagation and mini-batch Gradient Descent,
validation patience and best-epoch restoration. Shared scalers are
learned on training only. Runtime prepares LR once and loads frozen
NN checkpoints once; no per-frame training. The full CI's separate
validation-only training reproduction is a regression check, not a
deployed checkpoint change. All 12 checkpoints remain read-only in
application use. Raw finite model output is not silently clipped; routing
and classification independently reject nonpositive/unusable speeds.

Task 19 documented shared held-out pooled metrics (mph):
| Horizon | Model | MAE | RMSE |
|---|---|---:|---:|
| 15 | Persistence | 4.0816 | 6.7767 |
| 15 | LR | 3.9182 | 6.3429 |
| 15 | NN | 3.8745 | 6.3112 |
| 30 | Persistence | 4.8848 | 8.2721 |
| 30 | LR | 4.8062 | 7.6781 |
| 30 | NN | 4.7431 | 7.5937 |
These are existing Task 19 results, not newly measured Task 30 statistics.
NN vs LR improvements are small (15m RMSE 0.4995%, 30m 1.0993%),
not proof of significance or route quality. Horizon-specific eligible
sets differ; compare within horizon. Legacy LR reports use earlier
test-origin eligibility and remain separate. Diagnostic speed bins in
Task 19 (35/55 mph) differ from production labels (30/50 mph) and
must not be conflated.

## Routing and congestion
Static distance table: 30 directed pairwise shortest-road distances,
not road adjacency. Graph vertices are canonical IDs; outgoing edge
cost = distance_m / (upstream predicted mph * 26.8224) minutes.
DynamicRouter validates six sensor forecasts, provenance/time/sequence
metadata and speed suitability; removes invalid/missing outgoing edges
and preserves raw predictions. Positive representable weights feed
min-heap Dijkstra with deterministic strict-improvement relaxation and
predecessor reconstruction. Alternative calculation omits each edge
of the best path and keeps the cheapest reachable distinct simple
waypoint path. Source availability is required even for source=target;
destination's own speed is not needed for arrival. Missing source,
unreachable path and absent alternative have explicit reasons. A newer
valid unavailable route replaces earlier results; malformed/stale
snapshot rejects. No forcing intermediate waypoints. R2->R6 direct
3319.3 m; R2->R1 874.5 m; R1->R6 2444.6 m. The different upstream
speeds explain why via R1 often wins. The two distances differ by only
0.2 m; even equal speeds can favor the via sequence under the stored
numbers. This is not evidence of separate physical corridors or a
measurable advantage. Task 25 independently checked
route costs and diversity; route oracle is test-only.

Default congestion: heavy for 0<speed<30, moderate for 30<=speed<50,
free-flowing for >=50, unavailable for invalid/missing. Finite positive
ordered configurable thresholds; no fitting or tuning. Labels use raw
forecast at the target timestamp; route-leg labels use upstream sensor.
A routing speed floor does not change a raw valid congestion category.
Classifications are presentation only; no graph or ETA mutation.

## Application lifecycle and maintainability
continuous_main -> runContinuousCli -> full series, SessionModels,
distances, ApplicationSession -> PredictionSession -> rolling window and
WindowForecaster -> DynamicRouter -> classifyRouteSnapshot ->
ApplicationSnapshot -> renderApplicationSnapshot. Legacy routing remains
separate because its origin/argument/exit-code contract differs.
Resource ownership: caller's immutable series/models outlive borrowing
session; static distances copied in memory, not reread each frame.
Explicit configuration changes stage new sessions/router before commit.
Reset clears window, clock, routes and latest results, not models.
Manual parser stages each bounded frame atomically; unknown/duplicate
sensor, invalid number, timestamp gap or reversal rejects. Explicit
missing is valid; recovery needs six consecutive valid observations.
Virtual playback publishes every due snapshot, no auto-wrap; large
batches temporarily retain multiple snapshots. Single-threaded, no
GUI or async dependency. Internal invariant failures are fatal, not
ordinary rejected user input. User-facing errors distinguish missing
results from input errors. Data, prediction, routing and presentation
are already modular; no major rewrite justified.

Code quality: existing staged snapshots/value copies favor clarity and
safe lifetimes at six sensors; benchmark before optimization (Task 34).
The bounded stage demos and older CLI remain useful for evidence and
compatibility, not duplicate production algorithms. README had stale
top-level NN and integration status, corrected with current executable,
setup instructions and frozen evaluation, historical milestone notes
clearly labeled. Scope changes do not remove prior test evidence.

## Targeted defect
Task 29 had already corrected off-grid historical application data and
fresh CLI clock handoff. A separate gap exists at shared full-model
preparation: dimensions/status-empty checks and sample counts/scalers
cannot by themselves verify original calendar identity. Uniformly shifted
timestamps preserve relative intervals and sample values. Incomplete
provenance in training rows can also escape the checkpoint's aggregate
checks. Add deterministic rejection tests to test_window_forecaster:
full-shaped synthetic malformed data (never used as a training dataset):
shifted timeline, irregular time, unknown status, speed/status mismatch
and malformed dimensions. Test expects invalid_argument before model
preparation. A second test uses actual full data with uniformly shifted
timestamps and confirms a failed prepare does not replace already prepared
models. Fix is an early structural validation guard in window_forecaster.cpp,
not a change to model arithmetic. Test-first revision
14eb1894d818a90de08589f44d3190033407050b.
## Actual Task 30 verification results

Test-first revision 14eb1894d818a90de08589f44d3190033407050b:
[failed regression](https://github.com/jawad-48/SPL1/actions/runs/47862520565).
Actual output:
    WINDOW_TEST_FAILED shifted full timeline reached model preparation instead of rejecting invalid dataset: checkpoint partition mismatch: 716328
This synthetic rejection test demonstrates missing early dataset validation,
not that the synthetic dataset successfully trained. The uniform shift of a
real dataset preserves values/relative spacing and hence would not be caught
by the earlier aggregate checks alone. The correction validates before
model preparation; no change to model math or training protocol.

Corrected implementation and roadmap revision
e07778c3757d47ac8b5594184a1f9140e811210c passed
[regression](https://github.com/jawad-48/SPL1/actions/runs/47862809143)
and [full METR-LA](https://github.com/jawad-48/SPL1/actions/runs/47862809596).
All 33 fixture-compatible tests passed; 10 full-only tests intentionally
skipped there and explicitly passed in full CI. Five targeted invalid
dataset cases execute within the existing test_window_forecaster suite.
Full CI additionally confirmed:
    CORE_FULL_TIMELINE_REJECTED=true prepared_preserved=true
    WINDOW_EQUIVALENCE rows=110704 predictions=332112 max_abs_difference=0 checkpoints_unchanged=12

Actual full-data identity: 34,272 original timestamps and 207 raw sensors,
119,232 matching original sample cells, max absolute difference 0, original
calendar 2012-03-01 00:00:00 through 2012-06-27 23:55:00; all 26 independent
preprocessing validation checks passed. Six selected sensors, 119 days,
unchanged source/provenance and eligibility protocol. All 203 gradient
checks passed. Five sets of 332,112 forecast equivalence comparisons,
Task 24 1,233,792 source comparisons, Task 25 411,264 routing updates and
34,434 independent oracle checks, Task 26 1,233,792 classifications,
205,632 route views and 307,090 leg labels, Task 27 12 configurations,
411,264 frames, 1,233,792 source and reference comparisons each and
411,264 route comparisons, Task 28 12 configurations, 138 CLI frames,
828 sensor rows and 276 route presentations all reproduced.
Task 29 actual outputs:
    INTEGRATION_OFF_GRID_REJECTED=true
    INTEGRATION_FRESH_CLOCK=true result=0 frames=1
    INTEGRATION_FIXTURE frames=64 assertions=6236 route_checks=35 direct_checks=168 rejected=8
    INTEGRATION_FULL configurations=12 frames=107 assertions=8836 route_checks=56 direct_checks=210 cutoff_available=6 future_isolation=true

After removing CI timestamp prefixes, all 204 selected equivalence,
dynamic/congestion/application/CLI statistics, integration and gradient
result lines matched Task 29 final full log, as did all 118 legacy routing
diagnostic lines. Both original LR reports and Task 19 summary reports
reproduced. Prediction SHA-256:
7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7.
All twelve frozen checkpoints unchanged (the separate validation-only
training regression also reproduced committed model files). No compiler
warnings/errors observed in corrected logs. Actual evidence is GitHub
Actions execution, not an independent local build. No source coverage
percentage or new performance measurement is claimed. The final
documentation revision must pass both workflows before fast-forward
integration.

## Scientific limitations and priority
| Limitation | Classification and response |
|---|---|
| Speed prediction, not measured congestion categories | Acceptable documented limitation; do not report label accuracy without ground truth |
| Forecast accuracy not route accuracy | Important evaluation gap; Task 32 compare model-priced route proxy on common measured targets, not actual trips |
| Six sensors | Scope limitation; future expansion needs train-only selection and new evaluation |
| Pairwise distances, not adjacency | Structural limitation; never claim street-level routing or physical disjointness |
| Upstream speed for whole leg | Modeling assumption; disclose, no artificial route forcing |
| Single snapshot ETA | Modeling limitation; no actual trajectory timing |
| Historical/manual simulation | Acceptable project scope; never claim live access |
| Dhaka generalization | Future extension; no Dhaka data evaluated |
| Strict 30 elapsed minute input | Clarify if supervisor requires; do not alter frozen protocol unilaterally |
| Windows execution | Not yet independently verified; document tested Linux environment |
| GUI | Explicitly deferred; core CLI remains sufficient for current demonstration scope |

## Revised remaining roadmap and acceptance criteria
31. Realistic simulation and routing scenarios: deterministic real historical
examples and clearly illustrative manual inputs, multiple endpoints, changing
path/ETA, missing/recovery, independent cost checks. Reuse existing pipeline;
do not repeat every full comparison.
32. Comparative model and routing performance: common eligible held-out
origins and measured target speeds; quantify model differences, report
coverage and missing denominators; if route proxy is computed, use the
same topology and actual-target upstream speeds, no trip-time claims.
33. Usability and final demonstration: concise examiner-facing CLI guide,
reproducible historical/manual commands, reset/recovery, accurate output;
no new GUI or ML algorithm.
34. Reliability and measured computational performance: benchmark prepared
inference/routing/session and separate setup, disclose environment, repeat
runs, regression and failure handling. Avoid hardware-independent claims.
35. Documentation/viva/release: coherent final report, reproducible
build/data setup, methods and limitations, test and release evidence.
GUI may be added later on its own branch after approval. No subsequent
task has been started.
