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
