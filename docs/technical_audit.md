# SPL-1 technical audit and development roadmap

AI-assisted static review, 2026-11-30. Reviewed base commit 17009b683b655569867b3d7d1568c73e2cdc7642. No production code changes or test execution in this audit.

## Findings
- Preserve Graph::shortestPath, route planning from ForecastSnapshot, metrics, sensor ID mapping, and chronological training-only scaling.
- Add repeatable build/test commands before refactoring. README test count is stale relative to midterm claims.
- Separate shared runtime CSV/time utilities from offline data preparation. Keep the specialized HDF5 reader isolated; CSV is sufficient for normal application input.
- Preserve measured versus forward-filled provenance; evaluate against measured targets, with identical evaluation samples for all models.
- Align evaluation origins with the training cutoff. Existing target-based split prevents held-out target leakage but earliest validation origins precede the final training observation.
- Validate training options and finite inputs; make OLS diagnostic optional, retain regression correctness tests.
- Separate window-based inference from historical row indices. Keep newest-first feature order and six five-minute samples; forecast three steps ahead.
- Isolate unavailable/invalid sensor forecasts in streaming mode rather than terminating the entire update.
- Separate CLI presentation from application orchestration. Train once per session, not per incoming reading.
- Routing uses pairwise shortest-road distances, upstream sensor speed and a single forecast snapshot; it is not verified street navigation.
- Full dataset is local, not committed. Existing 15-minute sample report: LR MAE 4.8605, RMSE 6.9282; persistence MAE 5.1416, RMSE 7.5402 mph. Not final accuracy.

## Proposed architecture
Historical replay / simulated timestamped feed / manual input -> validated rolling six-reading windows -> trained persistence/LR/MLP -> ForecastSnapshot -> congestion labels and travel-time graph -> Dijkstra -> CLI/GUI.
Use one coherent timestamp per sensor batch; reject duplicate/reversed timestamps, handle gaps and warm-up, allow accelerated simulation with a held-out historical seed. Never label simulated readings as measured live traffic. Manual zero speed requires explicit semantics distinct from METR-LA missing-value encoding. Keep model training independent of inference.

## Task roadmap
Each task is a proposed meaningful change, not a commitment to an artificial commit count. Preserve regression tests, report actual execution status, and commit only real changes. Dependencies are sequential unless otherwise stated.

| # | Objective / likely files | Completion check / proposed commit subject |
|---|---|---|
| 01 | Static audit and roadmap (this document) | Findings and limits recorded / Document technical audit and roadmap |
| 02 | Unified build and test commands (Makefile or simple scripts, README) | Build both applications and run existing suites / Add reproducible build and test workflow |
| 03 | Shared CSV/time helpers and sensor configuration (tools/data_common.h, src/traffic_data.*) | Existing loader and tools tests preserved / Separate shared data utilities |
| 04 | Streamline loader and cleaning (traffic_data.*, data_pipeline.h) | Mapping, malformed rows, gaps preserved / Simplify traffic parsing and cleaning |
| 05 | Measured/imputed provenance (data pipeline, traffic_data.*, features.*) | Imputed targets excluded from principal scoring / Preserve observation provenance |
| 06 | Feature and split rules (features.*, baseline_pipeline.*) | Newest-first and cutoff tests / Align chronological evaluation windows |
| 07 | LR safeguards and optional OLS (linear_regression.*) | Toy fit, finite inputs, unchanged valid predictions / Simplify linear regression training |
| 08 | Baseline reporting and copies (baseline_pipeline.*, baseline_report.*, metrics.*) | Pooled metrics and sample regression checks / Streamline baseline evaluation |
| 09 | Full-data preparation and evaluation support (tools, docs) | 34272 rows expected; no large raw file committed / Document full dataset evaluation workflow |
| 10 | Full-data baseline report (docs) | Actual local run results only / Record full dataset baseline results |
| 11 | Shared numeric helpers and standardization (src) | Small hand calculations / Extract reusable model utilities |
| 12 | MLP model structure and initialization (new neural_network.*) | Deterministic seed and valid dimensions / Add neural network parameters |
| 13 | ReLU and forward pass (neural_network.*) | Hand-calculated output / Implement neural forward propagation |
| 14 | MSE and backpropagation (neural_network.*) | Numerical gradients / Implement neural gradients |
| 15 | Parameter updates and training loop (neural_network.*) | Loss decreases on toy data / Add neural training loop |
| 16 | NN validation and checkpoint selection (neural_network.*) | Validation only for tuning / Add validation-based model selection |
| 17 | NN correctness tests (tests) | XOR and gradient tests / Test neural network mathematics |
| 18 | Six-sensor NN training (forecasting pipeline) | Same splits and feature order / Train sensor neural models |
| 19 | Fair model evaluation (baseline reports) | Identical measured target set / Compare forecasting models |
| 20 | Model inference interface (speed_forecaster.*) | Window inference matches historical prediction / Separate training and inference |
| 21 | Rolling traffic window (new traffic_window.*) | Warmup, ordering, gaps, eviction / Add rolling traffic windows |
| 22 | Simulated timestamped feed (new traffic_feed.*) | Deterministic replay, accelerated clock / Add simulated traffic stream |
| 23 | Manual readings (traffic feed and input) | Reject malformed values, atomic sensor batches / Add manual traffic input |
| 24 | Continuous prediction session (new session module) | Train once, handle unavailable sensors / Add continuous forecast updates |
| 25 | Dynamic graph and routes (route_planner.*, travel_time_graph.*) | Route changes after speed changes / Update routes on new readings |
| 26 | Congestion labels (new congestion.*) | Threshold boundary tests / Add congestion classification |
| 27 | Model and input mode selection (session, CLI) | All supported modes share inference / Add forecast and feed selection |
| 28 | Simplify CLI orchestration (routing_cli.*) | Existing CLI contracts and manual demo / Separate terminal presentation |
| 29 | Integration tests (tests) | End-to-end stream, missing and invalid data / Test simulated routing pipeline |
| 30 | Core implementation audit and finalization | Requirements matrix, documented limits, targeted defect regression and full CI |
| 31 | Realistic traffic simulation and routing scenarios | Deterministic historical and illustrative manual scenarios; verify routes and costs independently |
| 32 | Comparative model and routing performance analysis | Same held-out origins and explicit route proxy, uncertainty and denominator reporting |
| 33 | Application usability and final demonstration workflow | Reproducible examiner-facing CLI runs, help, recovery and reset |
| 34 | Final regression, performance and reliability verification | Measured runtime with environment details, repeatability, complete test evidence |
| 35 | Final documentation, viva preparation and release | Reproducible release, methods, results, limitations and assistance disclosure as required |

## Audit scope and limitations
Repository tree and branch listing inspected. Production source files and headers retrieved (empty main.cpp identified in tree); all 11 test executables and 2 test headers retrieved and coverage inspected; all eight offline tool files retrieved and key functions inspected. README, data README, data quality report, baseline reports, baseline/routing documentation and gitignore inspected. Large raw CSVs, binary PDFs/PPTX/archives/bundle in repository were not independently opened; supplied project documents informed requirements. No compiler execution or benchmarking performed. Some files were inspected through selected sections rather than line-by-line; findings are preliminary until reproducible tests and deeper targeted reviews. No confirmed critical bug asserted.

Next: Task 02, establish repeatable build and test baseline before any behavior-changing refactoring. Full-data evaluation requires the local dataset. GUI technology requires approval.

## Task 11 verification checkpoint

Shared math utilities and Standardizer implemented on 661cfb27e88535e6975f637be95185134203e36a; both Linux verification workflows passed (46890250898, 46890250959), 14 suites and 46 mathematical checks, unchanged baseline reports. See mathematical_foundation.md. Task 12 is neural parameter structure and deterministic initialization only, not forward propagation or training.

## Task 12 scope

Implement the neural parameter structure and deterministic initialization only, using shared math_core. Forward propagation is Task 13. No change to the full METR-LA data, baseline or waypoint model is intended; see neural_network_initialization.md for verification.

## Task 12 verification checkpoint

Neural structure and deterministic initialization at fe3063d1f9103abef4b58f301248c52f5ea130dc passed both Linux workflows (46897026760, 46897026693), all 15 suites, 31 initialization and 46 mathematics checks. Existing baseline reports unchanged. See neural_network_initialization.md. Task 13 is ReLU and forward propagation only.

## Task 13 scope

Implement ReLU, a validated parameter replacement interface and forward propagation in neural_core. Use the shared training-only scaler for optional raw-unit inference. No training, loss or backpropagation. See neural_network_forward.md.

## Task 13 verification checkpoint

Checked ReLU and forward propagation at fbb30dda9c38434ad812e8416eba7314b679a603 passed both Linux workflows (46898554735, 46898554665), 16 suites, 49 new forward checks, 31 initialization and 46 math checks. Full baseline reports and routing diagnostics unchanged. See neural_network_forward.md. Task 14 is MSE and backpropagation only.

## Task 14 scope

Implement full MSE and analytical single-sample/batch gradients, and independently check every parameter using central finite differences. No parameter updates or training. See neural_network_backpropagation.md.

## Task 14 verification checkpoint

Full MSE and backpropagation implementation 80748fcf1f712896fbc93c9950a31ce360902cc7 passed Linux workflows 46900788171 and 46900788182, all 17 suites, 42 new checks and 143 parameter-wise finite differences (max error 2.096669504681e-09, tolerance 1e-6). Full baseline reports and route diagnostics unchanged. See neural_network_backpropagation.md. Task 15 introduces parameter updates and training on synthetic fixtures; validation and full neural traffic evaluation follow in later tasks.

## Task 15 scope

Checked parameter updates and deterministic synthetic neural training, using shared training-only scaling. Validation selection and full METR-LA neural experiments remain later tasks. See neural_network_training.md.

## Task 15 verification checkpoint

Neural gradient updates and synthetic training at fdc59dcb015c2843e9c719070c61a5c5b4c6369d passed both Linux workflows 46935919666 and 46935919715, all 18 suites, 54 new checks. All 143 prior gradient comparisons passed; full baseline reports and route diagnostics unchanged. Initial two failing assertions were corrected for floating-point mean rounding without algorithm changes. See neural_network_training.md for actual synthetic loss history. Task 16 introduces validation-only selection and best-epoch checkpointing, without test-set tuning.

## Task 16 scope

Validation-aware training, early stopping, in-memory checkpointing and predefined validation-only candidates. Preserve legacy reports; future neural comparisons require test-origin cutoff at validationEnd-1. See neural_network_validation.md.

## Task 16 verification checkpoint

Validation and early stopping at ed20cb8c65ea58e51b9f202bf94c05f879a684fe passed full 46938486550 and regression 46938486262: 19 suites, 37 new checks, unchanged baseline and routing reports and 143 gradient comparisons. Synthetic best epoch restored exactly; see neural_network_validation.md for actual histories and chronological leakage audit. Task 17 strengthens numerical, lifecycle and chronological correctness before any traffic neural fit. Tasks 18–19 must use test-origin cutoff validationEnd-1 and identical eligible rows for all models.

## Task 17 scope

Shared chronological sample eligibility, extended finite differences and lifecycle tests, full-data eligibility audit, and predefined Task 18–19 candidate protocol. No neural traffic training or changes to production routing. See neural_network_correctness.md.

## Task 17 implementation verification checkpoint

Original implementation 7b6fe3c29056b756b8fbe4326fabe9d8c947fe75 passed both Linux workflows 46948531984 and 46948531931, 20 CTest suites and 203 numerical gradient comparisons (max absolute error 2.865651715922e-09). Full stricter test eligibility: 27263 rows for 15 minutes, 27137 for 30 minutes, excluding an additional 12/30 measured sensor-target rows. Original baseline and routing outputs unchanged. See neural_network_correctness.md for per-sensor counts and the frozen candidate protocol. Subsequent strengthened audit requires final verification before integration. No Task 18 work started.

## Task 18 scope

Full 119-day neural training, fixed validation-only candidate selection, exact model/scaler persistence and reload checks. No neural test evaluation or production routing changes. See neural_network_full_training.md; completion requires actual CI and committed trained models.

## Task 18 implementation verification checkpoint

Full neural experiment 9fe3fea8f79a4c6ff0cdc8d69daa659b0e264ca8 passed 46951946924 and 46951946959: 36 successful fits, 12 selected checkpoints, 21 suites, 27 new checkpoint checks, 203 preserved gradient comparisons. Validation counts 28206/28098, all 56304 reload predictions exactly equal. Pooled neural validation MAE/RMSE 3.6223/5.9558 (15m), 4.4301/7.1411 (30m), mph. Original LR and routing reports unchanged. Models and histories frozen under models/metr_la_v1; final revision must reproduce them exactly before main integration. Task 19 evaluates the frozen checkpoints; no neural test scoring performed in Task 18.

## Task 19 scope

Evaluate the unchanged Task 18 checkpoints, persistence and original LR under shared chronology. Preserve old reports and routing. See forecasting_model_comparison.md. Task 20 introduces unified window inference only after verification.

## Task 19 implementation verification checkpoint

0ed47c02212d8d34177f1e3df5332bc65cea4d0a passed 46956178153 and 46956178116, 22 suites and 22 new comparison checks. 110704 shared rows, 332112 predictions, 54400 first neural test predictions. Pooled test MAE/RMSE persistence/LR/NN: 15m 4.0816/6.7767, 3.9182/6.3429, 3.8745/6.3112; 30m 4.8848/8.2721, 4.8062/7.6781, 4.7431/7.5937. NN primary experimental recommendation, both baselines retained, congestion weakness documented. Reports under reports/comparison_v1; prediction file artifact and SHA256 preserved. Original reports, checkpoints and routing unchanged. Task 20 unified window interface not started. Final revision must pass both workflows before integration.

## Task 20 implementation scope

Source-independent `window_forecaster.*` reuses shared chronological training and frozen checkpoints without changing production routing. Timestamped window validation, isolated batch results and raw predictions at both horizons. Full-data equivalence and regression verification required before integration. See unified_forecasting_interface.md. Task 21 rolling state has not started.

## Task 21 implementation scope

Source-independent rolling sensor histories in `traffic_window.*`; bounded six-reading state, interruption recovery, stale detection and full sequential historical equivalence. Production routing and frozen models unchanged. See rolling_historical_window.md. Task 22 remains out of scope until verified integration.

## Task 22 implementation scope

Historical feed cursor, deterministic elapsed-time clock, rolling-window simulation and bounded full-data demonstration. Full sequential source/event/window/prediction equivalence. No changes to production routing or frozen models. See simulated_traffic_feed.md. Task 23 manual observation input is out of scope.

## Task 23 implementation scope

Manual synchronized frame parsing, canonical sensor normalization, atomic insertion, rolling-window integration and bounded forecasting demo. Full historical text-roundtrip equivalence. Task 24 continuous prediction session is out of scope.

## Task 24 implementation scope

Continuous historical/manual prediction sessions, shared immutable prepared models, timestamped forecast snapshots, deterministic elapsed batches and resets. Full configuration/source equivalence. Dynamic graph and route updates (Task 25) are out of scope.

## Task 25 implementation scope

Dynamic forecast-to-route adapter, explicit route availability, fastest and alternative waypoint updates, full historical route statistics and independent simple-path oracle. Congestion classification (Task 26) is out of scope.

## Task 26 implementation scope

Configurable fixed absolute-speed congestion labels, independent forecast and route display integration, full historical distributions, no alteration of graph weights or model outputs. Final mode selection (Task 27) is out of scope.

## Task 27 implementation scope

Explicit validated model/input/horizon selection and coherent application snapshots, immutable model reuse, source-specific configuration, historical and manual demonstration, all twelve combinations through the full historical/manual pipeline. Legacy routing CLI contracts remain unchanged. Final CLI orchestration (Task 28) is out of scope.

## Task 28 implementation scope

Separate continuous routing executable and stream-based controller, shared snapshot renderer (also used by Task 27 demonstration), deterministic historical controls, validated manual input and explicit reset/termination; bounded all-mode CLI verification with existing full pipeline regression. Legacy routing contracts preserved. Comprehensive integration testing (Task 29) is out of scope.

## Task 29 implementation scope

Audit all forty prior registered suites; verify application metadata, clock and session independence, cross-source workflows, routing oracle, policy separation and chronological isolation. Reproduce and correct absolute historical grid validation and empty CLI clock initialization defects. Preserve earlier full-dataset numerical contracts. GUI-facing ownership and integration documented; GUI implementation is out of scope.

## Revised direction (Task 30)

GUI development is postponed at the student's request. Preserve feature/gui-foundation separately; no graphical dependency in the core release. The six remaining objectives above supersede the original GUI roadmap. See docs/core_implementation_audit.md. Historical task notes remain historical evidence.

## Task 31 implementation scope

The realistic scenario runner reuses production ApplicationSession and one full-data model owner; deterministic persistence-based historical selection and separate illustrative manual inputs, ready-window and provenance reports, independent route/alternative cost checks. See docs/realistic_simulation_scenarios.md. No new algorithms or GUI; descriptive cases do not establish route decision accuracy. Comparative evaluation remains Task 32.

## Task 32 evaluation scope

Compare frozen models on a shared complete-case held-out cohort. Score model-selected waypoint paths under measured-target upstream speeds and reference-optimal Dijkstra costs, with paired regret and ETA-error metrics. No actual journey-time claim or test-time model tuning. See docs/routing_model_comparison.md. GUI deferred; Task 33 addresses the examiner-facing CLI workflow.
