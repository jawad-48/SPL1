# Short-Term Traffic Congestion Prediction and Alternate Route Recommendation System

**SPL-1 | Institute of Information Technology, University of Dhaka | C++17**

## Current application

Predict future traffic speeds at six METR-LA sensors, classify forecast speeds,
and recommend the minimum estimated-time waypoint route and a distinct
alternative using Dijkstra. The production continuous_routing executable
supports historical replay (including accelerated simulated streaming) and
manual observations with persistence, Linear Regression and frozen Neural
Network models at 15- or 30-minute horizons. The original single-origin
routing command remains available for compatibility. No external ML library
or GUI dependency is required.

## Quick start

Requires a C++17 compiler and CMake 3.20+ for the following commands.
Run from the repository root. Linux CI is verified; Windows MinGW build
instructions are provided but Windows execution is not yet independently verified.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
cmake --build build --target setup_full_data
./build/continuous_routing --help
./build/continuous_routing --mode historical --model nn --horizon 15 --from R2 --to R6 --row 34264 --frames 8
./build/continuous_routing --mode manual --model persistence --horizon 15 --from R2 --to R6 --noninteractive < tests/application_selection_input.txt
```

On Windows PowerShell with MinGW g++ and Make on PATH, configure with
`cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release`,
build and prepare data as above, and use `.\build\continuous_routing.exe`.
For manual fixture input use `Get-Content tests/application_selection_input.txt | .\build\continuous_routing.exe --mode manual --model persistence --horizon 15 --from R2 --to R6 --noninteractive`.
Initial full-data setup requires network access; later application runs are local.
The full-only tests intentionally skip when full data are absent; run CTest
again after setup to execute them. See [continuous CLI](docs/continuous_cli.md)
for commands, input validation, reset and exit codes.

## Data and experimental protocol

119 days, 34,272 synchronized five-minute timestamps, 2012-03-01 00:00:00
through 2012-06-27 23:55:00. Raw archive checksum is pinned by setup_full_data;
C++ tools independently validate preprocessing and provenance. The runtime
checks dimensions, calendar grid, provenance and checkpoint compatibility;
these are not an independent cryptographic hash of the processed CSV.
The committed 576-row sample is only for tests and explicit legacy diagnostics,
not a production fallback.

| Alias | Sensor ID |
|---|---|
| R1 | 716328 |
| R2 | 716331 |
| R3 | 716337 |
| R4 | 717446 |
| R5 | 717456 |
| R6 | 773062 |

Speeds are in mph. Zero, negative and invalid raw speeds are missing;
causal forward fill is limited to six consecutive missing observations.
Measured (M), imputed (I), missing (X), manual/unknown (U) are distinguished.
Six consecutive readings cover a nominal six five-minute sampling periods;
first to last observation timestamps are 25 minutes apart. Forecast origin is
the latest reading; target is origin + 15 or 30 minutes. Chronological split
70/15/15: rows [0,23990), [23990,29131), [29131,34272). Training-only scaling;
measured-only held-out targets and shared eligibility for fair model comparison.
Runtime replay at validation origins is retrospective for a validation-selected
NN; independent test evaluation begins at origin row 29130.

## Architecture and verified forecasting results

Validated historical/manual frame -> rolling windows -> selected model ->
prediction snapshot -> directed travel-time graph and Dijkstra -> best and
alternative waypoint paths -> congestion labels -> unified application result
-> terminal output. Prepared models are reused across updates and resets.
Travel time (minutes) = distance (metres) / (upstream predicted mph * 26.8224).
Congestion labels are illustrative: heavy <30 mph (positive), moderate
30 to <50, free-flowing >=50, unavailable otherwise. Policy is configurable
and does not change routes.

Shared test-set metrics (mph), from Task 19 frozen evaluation:

| Horizon | Model | MAE | RMSE |
|---|---|---:|---:|
| 15 min | Persistence | 4.0816 | 6.7767 |
| 15 min | LR | 3.9182 | 6.3429 |
| 15 min | NN | 3.8745 | 6.3112 |
| 30 min | Persistence | 4.8848 | 8.2721 |
| 30 min | LR | 4.8062 | 7.6781 |
| 30 min | NN | 4.7431 | 7.5937 |

These are pooled held-out speed errors, not route accuracy or statistical
significance. See [comparison protocol](docs/forecasting_model_comparison.md).
The older LR reports use a slightly different test-origin eligibility policy
and are preserved for reproducibility.

## Status and limitations

Tasks 01–29 are verified; the revised Task 30 audits and finalizes the core
implementation. GUI work is deferred to an optional later extension.
See [core implementation audit](docs/core_implementation_audit.md) and
[revised roadmap](docs/technical_audit.md). The 43 registered Task 29 suites
comprise 33 fixture-compatible and 10 full-only tests; see
[integration testing](docs/integration_testing.md) for actual execution evidence.
Historical replay is not a live feed; manual inputs are user supplied.
The six-sensor directed distance table contains shortest road distances, not
adjacent road segments. ETAs are model-priced snapshot estimates, and an
alternative waypoint sequence need not be a physically disjoint road. No
measured journey-time or Dhaka traffic generalization claim is made.

## Historical development notes

The sections below record individual task milestones at the time of their
implementation. Statements about later work in those historical sections
are not the current application status.

## Routing interpretation

The CLI reports the optimal and, where available, second-best distinct waypoint sequence under the same forecast snapshot. These are model-priced waypoint sequences, not verified disjoint road corridors. See docs/full_dataset_routing_evaluation.md for the full historical audit and limitations.

## Shared mathematical foundation

The C++17 mathematical utilities and training-only Standardizer are in `src/math_utils.h` and `src/math_utils.cpp`. Linear Regression reuses the scaler; future neural models can reuse it without learning from held-out data. See [mathematical foundation](docs/mathematical_foundation.md) for formulas, examples and constraints. Neural Network implementation begins in Task 12.

## Neural Network structure (Task 12)

`src/neural_network.h` and `.cpp` define a deterministic, untrained 6–8–1 model with 65 parameters. The hidden layer uses He uniform initialization and the scalar output uses Glorot uniform. Shared mathematical types are in `math_utils.h`. See [initialization documentation](docs/neural_network_initialization.md). Forward propagation is implemented in Task 13; training is not implemented yet.

## Neural forward pass (Task 13)

`NeuralNetwork::forward` accepts standardized features and returns hidden preactivations, ReLU activations and a linear scalar prediction. `predictRaw` uses an externally fitted shared Standardizer without refitting. The network remains untrained and is not used by production routing. See [forward-pass documentation](docs/neural_network_forward.md).

## Neural loss and backpropagation (Task 14)

`src/neural_backpropagation.cpp` computes full squared error, MSE, the ReLU derivative and single-sample or mean batch gradients using the current neural parameters. No parameter updates or training occur. See [backpropagation documentation](docs/neural_network_backpropagation.md).

## Neural training (Task 15)

`src/neural_training.h` and `.cpp` implement checked Gradient Descent updates and a reusable NeuralRegressor that owns its training-only Standardizer. The deterministic mini-batch loop supports full-batch training and reports post-epoch MSE. Tests learn only synthetic fixtures; production forecasting and routing still use Linear Regression. See [training documentation](docs/neural_network_training.md).

## Neural validation (Task 16)

The optional validation overload of `NeuralRegressor::fit` uses training-only scaling, validation MSE, patience and best-epoch restoration. `selectNeuralCandidate` compares predefined candidates on the same validation rows. See [validation and chronological audit](docs/neural_network_validation.md). No traffic neural training or routing change yet.

## Shared chronological evaluation (Task 17)

`partitionSamples` in `src/sample_partitions.h` is the shared target and origin eligibility policy for future neural/LR/persistence comparisons. `eligibility_audit` defaults to the verified 119-day data and reports counts only. Original baseline reports are unchanged. See [correctness and frozen experimental protocol](docs/neural_network_correctness.md).

## Full neural training (Task 18)

After `cmake --build build --target setup_full_data`, run `./build/neural_full_training build/neural_models`. This trains the predefined Task 17 candidates for six sensors and two horizons, saves selected models and validation-only CSV reports. No neural test scoring or routing changes. See [training and checkpoint protocol](docs/neural_network_full_training.md). The runner accepts an output directory, not a sample data path.

## Fair forecasting comparison (Task 19)

After checksum-verified `setup_full_data`, run `./build/forecast_comparison build/comparison` from the repository root. Uses the frozen Task 18 checkpoints, fits the original LR only on the shared training rows, and scores persistence, LR and NN on exactly the same validation/test rows. Reports include every prediction, metrics, traffic conditions, examples, and separate timing data. No routing integration yet. See [comparison protocol](docs/forecasting_model_comparison.md).

## Unified window inference (Task 20)

`WindowForecaster` in `src/window_forecaster.h` provides source-independent, timestamped six-reading inference for persistence, Linear Regression and frozen NN at 15 or 30 minutes. Prepare once on verified full data; predict without future targets. Production routing is unchanged. See [interface and verification protocol](docs/unified_forecasting_interface.md). Run `ctest --test-dir build -R test_window_forecaster --output-on-failure` after full data setup.

## Rolling historical windows (Task 21)

`TrafficWindow` maintains six timestamped readings per sensor, with explicit warmup, gap/missing recovery and synchronized retrieval for the Task 20 forecaster. See [rolling window documentation](docs/rolling_historical_window.md). Run `ctest --test-dir build -R test_traffic_window --output-on-failure` after full-data setup.

## Simulated timestamped feed (Task 22)

After `cmake --build build --target setup_full_data`, run `./build/traffic_feed_demo` (virtual playback) or `./build/traffic_feed_demo --paced 1000` (one frame per second plus processing). Full METR-LA only. See [simulation documentation](docs/simulated_traffic_feed.md).

## Manual traffic observations (Task 23)

After full-data setup, run `./build/manual_traffic_demo` or `./build/manual_traffic_demo < tests/manual_demo_input.txt`. Enter method, horizon and six timestamped frames with six `sensor=speed` entries each; `X` means missing. See [manual input documentation](docs/manual_traffic_input.md).

## Continuous prediction session (Task 24)

After full-data setup, run `./build/prediction_session_demo` for bounded historical and illustrative manual updates with shared prepared models. See [continuous session documentation](docs/continuous_prediction_session.md).

## Dynamic routing (Task 25)

After full-data setup, run `./build/dynamic_routing_demo` to see continuously updated best and alternative waypoint routes. See [dynamic routing documentation](docs/dynamic_routing.md).

## Congestion classification (Task 26)

After full-data setup, run `./build/congestion_demo` to display forecast-speed labels and unchanged waypoint routes with upstream leg labels. See [classification documentation](docs/congestion_classification.md).

## Model and input mode selection (Task 27)

After full-data setup, run `./build/application_selection_demo --help` for explicit source/model/horizon/endpoint selection. For example, `./build/application_selection_demo --mode historical --model nn --horizon 15 --from R2 --to R6 --row 34264 --interval-ms 100`. For manual mode, use `--mode manual --model lr --horizon 30 --from R2 --to R6 < tests/application_selection_input.txt`. The reusable application session combines predictions, routes and congestion labels. See [mode selection documentation](docs/model_and_input_selection.md). The legacy `routing` command remains unchanged.

## Continuous predictive routing CLI (Task 28)

After full-data setup, run `./build/continuous_routing --help`. Example: `./build/continuous_routing --mode historical --model nn --horizon 15 --from R2 --to R6 --row 34264 --frames 8`. Without `--frames` or `--noninteractive`, historical mode accepts `step [N]`, `elapsed MS`, `pause`, `resume`, `reset`, `quit`. Manual example: `./build/continuous_routing --mode manual --model persistence --horizon 15 --from R2 --to R6 --noninteractive < tests/application_selection_input.txt`. See [continuous CLI documentation](docs/continuous_cli.md). The legacy `routing` executable is unchanged.

## Backend integration gate (Task 29)

Run `ctest --test-dir build --output-on-failure` for regression suites. After `setup_full_data`, run `./build/test_application_integration --full` for focused full-data lifecycle, cutoff and cross-source scenarios. See [integration testing](docs/integration_testing.md) and [GUI readiness](docs/gui_readiness.md). The complete 119-day equivalence harness remains `./build/test_application_session --full`. GUI development is separate and subject to supervisor-approved framework selection.

## Realistic traffic scenarios (Task 31)

After full-data setup, run `./build/scenario_demo > build/realistic_scenarios.txt` for reproducible real historical and separately labeled illustrative manual cases. The runner searches the original 119-day series, replays selected held-out-origin events and checks route costs independently. For the interactive application use `./build/continuous_routing --mode manual --model persistence --horizon 15 --from R2 --to R6 --noninteractive < tests/realistic_scenario_input.txt`. See [scenario selection and limitations](docs/realistic_simulation_scenarios.md). Scenario selection is descriptive, not a comparative model evaluation or measured trip-time experiment.

## Measured-target routing comparison (Task 32)

After full-data setup, run `./build/routing_comparison build/routing_comparison`. This evaluates all 30 ordered endpoint pairs using identical held-out complete six-sensor cases for persistence, LR and NN at each horizon. Predicted paths are repriced using measured target speeds under the same waypoint graph, not actual trip times. Reports include cohort exclusions, speed and route metrics, paired comparisons, examples and per-decision records. See [protocol and evidence](docs/routing_model_comparison.md). The original Task 19 speed comparison remains unchanged.
