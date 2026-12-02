# Full-dataset neural training — Task 18

## Protocol

Task 17 frozen candidate grid unchanged. A: 6–8–1 rate .02; B: 6–8–1 rate .005; C: 6–16–1 rate .02. All use batch 128, max 80 epochs, patience 10, minImprovement 1e-6, initialization/shuffle seed 42. Six sensors and both horizons; 36 candidates, 12 selected checkpoints required. Full 119-day checksum-verified METR-LA setup via existing CMake target. No two-day application experiment. Train/validation vectors only enter trainTrafficCandidates, which checks target and origin boundaries and chronological order. Test count retained but vector discarded before fitting. No neural test inference. Earlier baseline and routing run unchanged separately. Validation MSE is standardized; MAE/RMSE in mph. Report nonpositive raw predictions without clipping. First strict minimum wins; restore best epoch including epoch zero. No refit on validation.

## Checkpoints and reproducibility

Model file contains version, protocol, raw HDF5 SHA256, 34272/23990/29131 row metadata, sensor, horizon, candidate, full config and seeds, best/executed epochs, train/validation counts, restored validation MSE and raw metrics, means, scales, target stats, W1 b1 W2 b2. Fixed shapes from the frozen grid, max_digits10 and classic locale round-trip binary doubles. Token and configuration validation, finite numbers, positive scales, expected sensor/horizon and FNV-1a payload checksum (accidental corruption detection only). Shared Standardizer::fromStatistics restores statistics without fitting. Validation-only raw predictions compared exactly before/after reload; scaler compared with independently refitted training-only statistics. Output directory must be empty to prevent overwrites. Full CI trains from scratch and compares deterministic files against committed models when present. Runtime measured separately and not part of deterministic report. Actual data identity verified by setup, not by reading model metadata alone.

Run from repository root:
```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
cmake --build build --target setup_full_data
./build/neural_full_training build/neural_models
```

Reports: candidates.csv (all outcomes), history.csv (each row contains epoch-indexed train:validation standardized MSE pairs starting at epoch zero), selected.csv (validation metrics and exact reload counts), pooled.csv. Model files named sensor_horizon.nn. FIT_SECONDS log records elapsed wall time for each fit, excluded from deterministic CSV. Failed candidates recorded; all-failed sensor/horizon invalidates run. No neural test accuracy, physical routing validation or cross-platform bitwise guarantee. Actual CI, training outcomes and model files must be collected before completion.

## Actual full-data training outcomes

Verified implementation 9fe3fea8f79a4c6ff0cdc8d69daa659b0e264ca8: [full experiment 46951946924](https://github.com/jawad-48/SPL1/actions/runs/46951946924), [regression 46951946959](https://github.com/jawad-48/SPL1/actions/runs/46951946959), both successful. The saved model files and CSV reports in models/metr_la_v1/ are copied exactly from the successful C++ runner's emitted file contents, not reconstructed predictions. The original artifact is available in full run 46951946924 (artifact 15643543591). The final revision must reproduce these files byte-for-byte. All 36 fits succeeded, 26 early stopping and 10 max epochs, 1989 executed epochs, 353249 parameter updates. Candidate C wins 11, A wins one, B none. No test predictions or refitting. 56304 validation predictions matched exactly after reload. No nonpositive validation predictions. Original full baseline reports reproduced exactly; routing diagnostics identical to Task 17 across 308400 comparisons; demo ETA 3.474 min and second-best r2 -> r3. All 21 CTest suites passed; new checkpoint/isolation suite 27/27, prior 296 math/neural checks and 203 finite differences preserved. No compiler warning lines observed; GitHub Actions emitted a Node.js runtime deprecation warning for checkout/upload-artifact v4 (not a C++ warning). Timing measured by steady_clock, total candidate fit wall time 50.666078 s on this runner; per-candidate data in docs/neural_training_runtime.csv. Excludes download, preparation, report writing and reload, not a portable performance benchmark.

### Selected checkpoints and validation-only errors

| Horizon min | Sensor | Candidate | Train n | Val n | Test n (count only) | Best / executed epoch | Standardized MSE | MAE mph | RMSE mph |
|---:|---|---|---:|---:|---:|---:|---:|---:|---:|
| 15 | 716328 | A | 22678 | 4695 | 4572 | 30 / 40 | 0.317683 | 2.8269 | 4.5318 |
| 15 | 716331 | C | 22701 | 4703 | 4572 | 51 / 61 | 0.196440 | 4.4859 | 6.5750 |
| 15 | 716337 | C | 22721 | 4727 | 4572 | 11 / 21 | 0.331283 | 3.3807 | 5.6328 |
| 15 | 717446 | C | 22702 | 4631 | 4401 | 50 / 60 | 0.198156 | 4.5425 | 6.6244 |
| 15 | 717456 | C | 22641 | 4724 | 4574 | 28 / 38 | 0.327672 | 3.4508 | 6.7018 |
| 15 | 773062 | C | 22721 | 4726 | 4572 | 31 / 41 | 0.230113 | 3.0647 | 5.3525 |
| 30 | 716328 | C | 22623 | 4676 | 4551 | 26 / 36 | 0.459907 | 3.3795 | 5.4539 |
| 30 | 716331 | C | 22650 | 4684 | 4551 | 52 / 62 | 0.279963 | 5.4933 | 7.8509 |
| 30 | 716337 | C | 22670 | 4711 | 4551 | 25 / 35 | 0.485393 | 4.1741 | 6.8195 |
| 30 | 717446 | C | 22650 | 4609 | 4380 | 31 / 41 | 0.278660 | 5.4598 | 7.8564 |
| 30 | 717456 | C | 22587 | 4708 | 4553 | 12 / 22 | 0.489978 | 4.4206 | 8.1953 |
| 30 | 773062 | C | 22670 | 4710 | 4551 | 51 / 61 | 0.316072 | 3.6738 | 6.2723 |

Pooled validation metrics:

| Horizon min | n | MAE mph | RMSE mph |
|---:|---:|---:|---:|
| 15 | 28206 | 3.6223 | 5.9558 |
| 30 | 28098 | 4.4301 | 7.1411 |

These are selected validation results, not unbiased test results or evidence of superiority. Candidate losses, complete learning curves (all epochs including zero), termination and update counts are in the committed CSVs. Task 19 must use the frozen checkpoint files and the same shared eligibility rules, not retrain or choose candidates using test labels.
