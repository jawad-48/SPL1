# Fair forecasting model comparison — Task 19

## Frozen protocol (specified before scoring)

Use checksum-verified 119-day METR-LA, six approved sensors, 34272 timestamps and shared sample partitioner. The unchanged Task 18 checkpoints are read-only; no neural refitting, selection or tuning during comparison. Existing separate CI training regression reproduces all 36 validation-only fits and 12 model files before comparison; comparison loads committed checkpoints, never those newly fitted files. LR fits identical shared training rows with original GdOptions; persistence is x[0]. Independent eligibility_audit checks exact row IDs and all inputs against source before scoring. Checkpoint counts and training-only scaler statistics must match; validation errors must reproduce saved values exactly. Test origins >=29130 and measured targets only. Validation origins >=23989. All methods scored in one row record, no clipping or silent omission. Failure aborts experiment and logs sensor/horizon/row, so successful reports have missing=failures=0. Prediction bias = mean(prediction-actual). Improvement = 100*(reference error-model error)/reference error; zero reference is undefined. Pooled metrics accumulate every individual observation.

Fixed descriptive diagnostic categories, not official traffic classifications: actual target speed <35 mph congested, 35 to <55 moderate, >=55 free-flow. Absolute change from origin x[0] to target >=10 mph rapid_change, split into rapid_drop and rapid_recovery; otherwise stable. Also split by any imputed input vs all measured inputs (verified full provenance). Conditions are separate overlapping dimensions, not mutually exclusive across dimensions. Test condition labels are retrospective, not available for inference; never tune from them. Examples: first 12 eligible chronological test rows of R1 per horizon, and minimum/maximum absolute NN error over all test rows per horizon (first encountered on ties in sensor then time order).

## Reproducibility and timing

Run setup_full_data then ./build/forecast_comparison build/comparison from root, with empty output directory. predictions.csv contains all validation/test predictions and errors, row IDs, timestamps, six inputs and provenance count. metrics.csv reports per-sensor and pooled metrics, conditions.csv pooled diagnostic slices, examples.csv deterministic examples, counts.csv sample counts, timings.csv separate nondeterministic measurements. Full CI retains all files as an artifact; committed summary reports and SHA256 of complete predictions.csv are compared on future CI runs. Benchmark each sensor/horizon with first up to 256 validation input vectors repeated cyclically 200000 times per model, same loop and volatile accumulation, 100 checkpoint loads including file I/O/parse/checksum; steady_clock, no training or preprocessing timed. Cached file effects and loop overhead apply. C++17 Release Linux GitHub runner, not a hardware-independent benchmark. No production routing changes. Existing LR reports preserved. Post-test deployment recommendation will be explicitly labeled; no modified model will be independently evaluated on the same test set. Actual measurements appended after CI.

## Executed comparison and verification

Implementation 0ed47c02212d8d34177f1e3df5332bc65cea4d0a passed [full data 46956178153](https://github.com/jawad-48/SPL1/actions/runs/46956178153) and [regression 46956178116](https://github.com/jawad-48/SPL1/actions/runs/46956178116). All 22 suites passed, including 22/22 new comparison checks, 323 prior checks and 203 finite-difference comparisons. No compiler warning lines in retrieved logs. All 36 candidate reports/histories and 12 original model files reproduced exactly in a separate validation-only training regression. The comparison itself loaded frozen committed checkpoints. All eligibility records and routing diagnostic text match Task 18 exactly, including 308400 route checks. Old LR reports reproduced byte-for-byte, second-best waypoint retained. 110704 shared observations and 332112 predictions (54400 neural test predictions), zero missing, numerical failures or nonpositive predictions. All full comparison rows and timestamps are preserved in [workflow artifact](https://github.com/jawad-48/SPL1/actions/runs/46956178153/artifacts/15645288374) (artifact ID 15645288374). Committed summaries are copied verbatim from actual runner CSV output; predictions.sha256 verifies regenerated complete prediction file. The report hash is 7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7. Final revision must reproduce deterministic outputs before integration.

### Pooled results (mph)

| Horizon | Split | Model | n | MAE | RMSE | Bias | MAE improvement vs persistence % | RMSE improvement vs persistence % |
|---:|---|---|---:|---:|---:|---:|---:|---:|
| 15 | validation | persistence | 28206 | 3.8324 | 6.4280 | -0.0200 | 0.0000 | 0.0000 |
| 15 | validation | linear | 28206 | 3.7084 | 6.0108 | 0.0119 | 3.2343 | 6.4914 |
| 15 | validation | neural | 28206 | 3.6223 | 5.9558 | -0.0356 | 5.4804 | 7.3468 |
| 15 | test | persistence | 27263 | 4.0816 | 6.7767 | 0.0317 | 0.0000 | 0.0000 |
| 15 | test | linear | 27263 | 3.9182 | 6.3429 | 0.1898 | 4.0035 | 6.4012 |
| 15 | test | neural | 27263 | 3.8745 | 6.3112 | 0.0851 | 5.0741 | 6.8686 |
| 30 | validation | persistence | 28098 | 4.5590 | 7.7642 | -0.0307 | 0.0000 | 0.0000 |
| 30 | validation | linear | 28098 | 4.5519 | 7.2412 | 0.0158 | 0.1563 | 6.7354 |
| 30 | validation | neural | 28098 | 4.4301 | 7.1411 | -0.1310 | 2.8276 | 8.0253 |
| 30 | test | persistence | 27137 | 4.8848 | 8.2721 | 0.0556 | 0.0000 | 0.0000 |
| 30 | test | linear | 27137 | 4.8062 | 7.6781 | 0.3059 | 1.6095 | 7.1802 |
| 30 | test | neural | 27137 | 4.7431 | 7.5937 | 0.0692 | 2.9008 | 8.2006 |

NN vs LR test MAE/RMSE improvements: 15m 1.1153% / 0.4995%; 30m 1.3124% / 1.0993%. NN beats LR on both pooled metrics, but only 8/12 sensor-horizon cases per metric. No significance testing; overlapping windows and correlated sensors preclude treating observations as independent. Test metrics differ from original LR report because 12/30 early targets are excluded under the shared protocol. Validation is selected performance, not independent test evidence.

### Test traffic-condition diagnostics (mph)

| Horizon | Condition | Model | n | MAE | RMSE | Bias |
|---:|---|---|---:|---:|---:|---:|
| 15 | congested | persistence | 3581 | 7.5153 | 10.8843 | 4.4698 |
| 15 | congested | linear | 3581 | 8.4114 | 11.4135 | 7.3274 |
| 15 | congested | neural | 3581 | 8.2911 | 11.2152 | 7.5173 |
| 15 | moderate | persistence | 5617 | 6.5487 | 8.7908 | -0.3184 |
| 15 | moderate | linear | 5617 | 5.6093 | 7.5786 | 0.7520 |
| 15 | moderate | neural | 5617 | 5.4245 | 7.4296 | -0.0715 |
| 15 | free_flow | persistence | 18065 | 2.6339 | 4.6684 | -0.7391 |
| 15 | free_flow | linear | 18065 | 2.5017 | 4.1274 | -1.3999 |
| 15 | free_flow | neural | 18065 | 2.5171 | 4.2445 | -1.3395 |
| 15 | stable | persistence | 24543 | 2.6298 | 3.5431 | 0.0454 |
| 15 | stable | linear | 24543 | 2.6907 | 3.7053 | 0.0262 |
| 15 | stable | neural | 24543 | 2.6645 | 3.6996 | -0.0483 |
| 15 | rapid_change | persistence | 2720 | 17.1818 | 18.6287 | -0.0911 |
| 15 | rapid_change | linear | 2720 | 14.9941 | 16.7145 | 1.6655 |
| 15 | rapid_change | neural | 2720 | 14.7930 | 16.6052 | 1.2889 |
| 15 | rapid_drop | persistence | 1332 | 17.4500 | 19.0305 | 17.4500 |
| 15 | rapid_drop | linear | 1332 | 16.9880 | 18.6888 | 16.9880 |
| 15 | rapid_drop | neural | 1332 | 16.4050 | 18.2777 | 16.4050 |
| 15 | rapid_recovery | persistence | 1388 | 16.9244 | 18.2347 | -16.9244 |
| 15 | rapid_recovery | linear | 1388 | 13.0806 | 14.5705 | -13.0387 |
| 15 | rapid_recovery | neural | 1388 | 13.2461 | 14.8239 | -13.2174 |
| 15 | imputed_input | persistence | 263 | 5.3193 | 8.5067 | -0.4680 |
| 15 | imputed_input | linear | 263 | 4.9497 | 7.7107 | -0.1596 |
| 15 | imputed_input | neural | 263 | 4.8916 | 7.6428 | 0.0605 |
| 15 | measured_inputs | persistence | 27000 | 4.0696 | 6.7576 | 0.0366 |
| 15 | measured_inputs | linear | 27000 | 3.9082 | 6.3281 | 0.1932 |
| 15 | measured_inputs | neural | 27000 | 3.8646 | 6.2969 | 0.0854 |
| 30 | congested | persistence | 3580 | 9.2534 | 13.3935 | 6.1861 |
| 30 | congested | linear | 3580 | 11.0116 | 14.4024 | 10.2061 |
| 30 | congested | neural | 3580 | 10.7675 | 13.9743 | 10.3450 |
| 30 | moderate | persistence | 5591 | 7.5637 | 10.1104 | 0.1231 |
| 30 | moderate | linear | 5591 | 6.3761 | 8.5218 | 1.6547 |
| 30 | moderate | neural | 5591 | 5.9147 | 8.0788 | 0.6063 |
| 30 | free_flow | persistence | 17966 | 3.1807 | 5.9834 | -1.1869 |
| 30 | free_flow | linear | 17966 | 3.0812 | 5.0114 | -2.0866 |
| 30 | free_flow | neural | 17966 | 3.1781 | 5.2798 | -2.1456 |
| 30 | stable | persistence | 23511 | 2.7209 | 3.6314 | 0.0707 |
| 30 | stable | linear | 23511 | 3.0395 | 4.1014 | -0.0447 |
| 30 | stable | neural | 23511 | 3.0195 | 4.1094 | -0.2306 |
| 30 | rapid_change | persistence | 3626 | 18.9157 | 20.6544 | -0.0422 |
| 30 | rapid_change | linear | 3626 | 16.2617 | 18.2247 | 2.5794 |
| 30 | rapid_change | neural | 3626 | 15.9192 | 17.9461 | 2.0127 |
| 30 | rapid_drop | persistence | 1821 | 18.7906 | 20.5924 | 18.7906 |
| 30 | rapid_drop | linear | 1821 | 18.7217 | 20.5804 | 18.7217 |
| 30 | rapid_drop | neural | 1821 | 17.8270 | 19.8328 | 17.8270 |
| 30 | rapid_recovery | persistence | 1805 | 19.0419 | 20.7168 | -19.0419 |
| 30 | rapid_recovery | linear | 1805 | 13.7798 | 15.4891 | -13.7060 |
| 30 | rapid_recovery | neural | 1805 | 13.9945 | 15.8163 | -13.9418 |
| 30 | imputed_input | persistence | 289 | 6.1923 | 10.2939 | -1.8595 |
| 30 | imputed_input | linear | 289 | 5.7338 | 8.9604 | -1.3606 |
| 30 | imputed_input | neural | 289 | 5.4778 | 8.7526 | -0.9649 |
| 30 | measured_inputs | persistence | 26848 | 4.8708 | 8.2476 | 0.0763 |
| 30 | measured_inputs | linear | 26848 | 4.7962 | 7.6632 | 0.3238 |
| 30 | measured_inputs | neural | 26848 | 4.7352 | 7.5803 | 0.0803 |

Persistence wins in retrospectively congested and stable subsets. LR wins free-flow RMSE/MAE and rapid-recovery errors; NN wins moderate and rapid-drop errors. NN congested speed bias is +7.52/+10.35 mph, substantial overprediction despite small pooled bias. Do not select models using future target speed or future change categories (unavailable at inference). Imputed-input subsets have larger errors than all-measured inputs; association does not establish causation.

### Prediction examples

| Example | Horizon | Sensor | Origin | Target | Actual | Persistence | LR | NN | NN error |
|---|---:|---|---|---|---:|---:|---:|---:|---:|
| best_neural | 15 | 716328 | 2012-06-21 09:30:00 | 2012-06-21 09:45:00 | 54.6250 | 54.7500 | 55.9284 | 54.6249 | -0.0001 |
| worst_neural | 15 | 717456 | 2012-06-25 15:05:00 | 2012-06-25 15:20:00 | 9.8750 | 68.8333 | 66.5644 | 64.7712 | 54.8962 |
| best_neural | 30 | 716331 | 2012-06-24 06:00:00 | 2012-06-24 06:30:00 | 67.5714 | 69.2500 | 65.8486 | 67.5716 | 0.0002 |
| worst_neural | 30 | 717456 | 2012-06-25 14:50:00 | 2012-06-25 15:20:00 | 9.8750 | 67.6667 | 65.5327 | 64.8014 | 54.9264 |

Worst NN cases both target sensor 717456 at 2012-06-25 15:20, actual 9.875 mph after high-speed historical readings, all six inputs measured. Large errors are consistent with limited recent history failing to anticipate an abrupt change; cause is not established. Complete input histories and all individual errors in examples.csv; chronological examples are first 12 eligible R1 test rows per horizon. No cherry-picked examples used in scoring.

### Inference runtime and storage

Measured Ubuntu GitHub runner (Ubuntu 26.04 runner image 20261122.9, GNU C++ 15.2.0, Release), arithmetic means of 12 equal-repeat per-sensor/horizon timings: persistence 3.755 ns, LR 29.249 ns, NN 325.724 ns, checkpoint load 80607.795 ns. 200000 iterations per model per pair and 100 checkpoint loads per pair. These measure repeated warm inference with loop overhead; cached file loads not cold disk. Full timing rows in docs/forecast_comparison_runtime.csv. Model parameter counts 65 or 129 NN plus 14 scaling values; LR 7 coefficients/bias plus 14 scaling values in current representation. Time complexity persistence O(1), LR O(d), NN O(dh), load O(dh), shared evaluation O(Ndh) plus LR fit O(E n d) per sensor/horizon. All are computationally tiny at six sensors and five-minute update cadence. No Windows/hardware-independent latency guarantee.

### Post-evaluation deployment recommendation

Recommend frozen NN as primary experimental 15-minute predictor with LR and persistence retained as explicit alternative modes, not a test-tuned per-sensor hybrid. Lowest pooled errors, moderate/rapid-drop improvements and negligible inference cost support this choice, but gains over LR are modest and may not generalize. Congested target overprediction and abrupt-drop failure are consequential; production route weights need documented handling, uncertainty/availability indicators and evaluation later, not invented accuracy guarantees. Cannot use retrospective condition labels to switch at runtime. This decision is informed by test results and is not an independent evaluation of a new deployment policy. Neither routing nor model parameters changed. Additional real-time feeds, physical road adjacency and independent temporal validation remain limitations.
