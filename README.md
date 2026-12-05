# Short-Term Traffic Congestion Prediction and Alternate Route Recommendation System

**SPL-1 Project | Institute of Information Technology, University of Dhaka**

## Project Overview

This project aims to predict short-term traffic congestion and recommend faster alternative routes using historical traffic-speed data.

The system forecasts traffic speed 15 minutes ahead using Linear Regression, converts predicted speeds into estimated travel-time costs, and applies Dijkstra's shortest-path algorithm to identify the route with the minimum estimated travel time.

The current implementation provides a C++17 command-line application with interactive origin and destination selection.

## Objectives

- Predict short-term traffic speed for selected road sensors.
- Estimate travel time using predicted traffic speeds.
- Find the minimum estimated travel-time route using Dijkstra's algorithm.
- Compare Linear Regression predictions against a persistence baseline.
- Build an integrated and testable C++ application.

## System Architecture

The system follows this workflow:

1. **Historical Traffic Data:** Load traffic-speed observations for six selected sensors.
2. **Data Preprocessing:** Clean invalid readings and handle missing values.
3. **Speed Prediction:** Train six Linear Regression models, one for each sensor.
4. **Travel-Time Estimation:** Convert predicted speeds and directed sensor distances into travel-time costs.
5. **Route Optimization:** Apply Dijkstra's algorithm to find the minimum-cost route.
6. **Route Recommendation:** Display the recommended sensor route, individual leg costs, and estimated total travel time.

## Dataset

The project uses six selected traffic sensors from the METR-LA dataset.

| Alias | Sensor ID |
|---|---:|
| r1 | 716328 |
| r2 | 716331 |
| r3 | 716337 |
| r4 | 717446 |
| r5 | 717456 |
| r6 | 773062 |

- Observation interval: 5 minutes
- Speed unit: miles per hour (mph)
- Full local dataset: 34,272 observations
- Committed sample dataset: 576 rows covering two days

**Application data:** 119 days (34,272 timestamps), March 1–June 27, 2012. The two-day fixture is only for regression tests. Both application executables default to data/full/processed/traffic_data.csv; there is no fallback to sample data.

## Data Preprocessing

The preprocessing pipeline includes:

- Treating zero, negative, and NaN speed readings as missing values.
- Forward-filling missing readings using the previous valid observation, up to six consecutive observations.
- Preparing chronological traffic-speed data for model training and evaluation.

## Linear Regression Baseline

The current forecasting implementation uses Linear Regression trained with batch gradient descent.

### Model configuration

- Six independent models, one per sensor.
- Input features: the latest six speed readings (30 minutes of historical observations).
- Forecast horizon: 15 minutes; a 30-minute horizon is also supported by the baseline evaluation.
- Chronological dataset split: 70% training, 15% validation, and 15% testing.
- Feature standardization is performed using training data.

### Baseline comparison

The Linear Regression model is compared against a persistence baseline, which predicts that the future speed remains equal to the latest observed speed.

Performance is evaluated using:

- Mean Absolute Error (MAE)
- Root Mean Squared Error (RMSE)

See the following reports for the actual evaluation results:

- `docs/full_baseline_report_15min.txt`
- `docs/full_baseline_report_30min.txt`
- `docs/linear_regression_baseline.md`

## Predictive Route Recommendation

The routing component combines predicted traffic speeds with directed sensor-to-sensor distances.

For each directed edge, estimated travel time is calculated as:

**Travel time (minutes) = Distance (metres) / (Predicted speed (mph) × 26.8224)**

The resulting travel-time values are used as edge weights in a directed graph.

Dijkstra's algorithm then identifies the route with the minimum total estimated travel time between the selected origin and destination sensors.

The routing application displays:

- Predicted speeds for all six sensors.
- Recommended route.
- Individual route-leg distances and estimated travel times.
- Total estimated travel time.

## Build and Run

After configuring and building, run `cmake --build build --target setup_full_data` once to automatically download the checksum-pinned HDF5 and prepare the full dataset with the C++ tools. Then run `build/routing` (Windows: `build/routing.exe`) or `build/linear_baseline` from the repository root. No sample fallback is permitted. An internet connection is needed for initial setup; subsequent runs are local.

Requires CMake 3.16+ and a C++17 compiler (MinGW g++ on Windows, g++ on Linux).

Windows PowerShell (with MinGW Make and g++ on PATH):

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
cmake --build build --target setup_full_data
.\build\routing.exe --from r2 --to r3 --row 34271
```

Linux (with g++ and Make installed):

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
cmake --build build --target setup_full_data
./build/routing --from r2 --to r3 --row 34271
```

Use CMake 3.20+ for the exact CTest commands above, or run `ctest --output-on-failure` from inside build with older versions.

Build only the applications: `cmake --build build --target applications`.

Build one application: `cmake --build build --target linear_baseline` or `cmake --build build --target routing`.

Build offline utilities: `cmake --build build --target data_tools`.

Remove generated binaries and objects: `cmake --build build --target clean`.

For debugging, configure a separate ignored directory, such as build/debug, with `-DCMAKE_BUILD_TYPE=Debug` and the same generator.

The regression suite explicitly uses the committed two-day sample; application commands use all 119 days. Run from the repository root. Linux CI verifies both sample and full-data workflows; Windows compilation has not yet been verified.

## Testing

The project includes automated tests covering:

- Data preparation and validation
- Linear Regression and forecasting
- Graph algorithms
- Travel-time calculation
- Route planning
- Command-line interaction
- End-to-end routing integration

The midterm test record reports 426 passing tests across eight test suites. These tests assess software correctness, not predictive accuracy.

## Current Implementation Status

### Completed

- Traffic-data preparation and validation
- Data cleaning and preprocessing
- Linear Regression baseline
- Model evaluation against persistence
- Dijkstra's shortest-path implementation
- Predictive travel-time graph
- Route planning
- Interactive command-line interface
- Origin and destination selection
- Automated software testing

### In Progress

- Application packaging and routing topology improvements

### Planned

- Feedforward Neural Network implementation
- Comparison between Linear Regression and Neural Network models
- Graphical user interface
- Full system integration and refinement

## Current Limitations

- Routing operates on selected sensor waypoints rather than a complete street-level road network.
- Travel-time estimates use a forecast snapshot rather than continuously changing traffic conditions throughout a journey.
- The full-dataset evaluation is complete; see docs/full_dataset_evaluation.md.
- The current application uses a command-line interface.

## Future Work

The remaining development work focuses on implementing and evaluating a Neural Network model, developing a graphical interface, improving system integration, and conducting further testing and refinement.

---

**Project:** SPL-1  
**Student:** Muhtasim Jawad  
**Roll:** 1706  
**Institute:** Institute of Information Technology, University of Dhaka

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

## Task 30 GUI preparation (approval pending)

See [GUI foundation](docs/gui_foundation.md) for the framework evaluation and framework-independent owner. No graphical executable or approved toolkit is present on this preparation branch. The default headless build remains available; `SPL1_BUILD_GUI=ON` intentionally rejects until the approval gate and implementation are complete.
