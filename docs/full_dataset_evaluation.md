# Full METR-LA baseline evaluation

## Dataset identity and provenance

Verified by successful experiment https://github.com/jawad-48/SPL1/actions/runs/46517552374 at commit 3ab10c93c3b570a26888df8aa1d281aae4f868e8. Candidate mirror: https://raw.githubusercontent.com/leilin-research/GCGRNN/master/data/METR-LA_traffic_speed/metr-la.h5 . SHA-256: 64784b76d6fb8ec9bff4b6decafb354da2bb37840468fdccee5044e511277c05. Original benchmark reference: https://github.com/liyaguang/DCRNN .

The full HDF5 has 34272 timestamps and 207 sensors, a regular 300-second grid from 2012-03-01 00:00:00 to 2012-06-27 23:55:00. All 207 IDs match the original sample. Comparing the original sample timestamps minus 21600 seconds gives exact equality for all 119232 overlapping speeds (maximum difference zero). The first unshifted comparison failed (66.5 versus 64.375 mph for sensor 773869); the constant offset was then tested over the entire sample. The cause of the historic offset is unknown; a local-time conversion is plausible, not proven. Preserve the legacy sample timestamps for existing regression tests; full experiments use original HDF5 timestamps. Do not interpret legacy sample clock labels as original dataset time. The full dataset is not committed.

## Quality

Original missing cells: 575302 / 7094304 (8.11%). Six selected sensors: 13564 raw missing, 2277 causally imputed, 11287 left missing. All 205632 cleaned cells and provenance independently verified; all 26 validation checks passed. No grid gaps. Raw missing runs reach 381 steps (31 hours 45 minutes) for each selected sensor. No claim of continuous live availability.

Actual verifier output (mean/min/max and population SD use measured observations only):
```text
sensor,total,measured,imputed,empty,raw_missing_pct,mean,min,max,population_sd,longest_raw_missing_steps,training_missing_pct
716328,34272,32009,411,1852,6.603058,58.841292,7.444444,70.000000,8.669555,381,5.748228
716331,34272,32040,394,1838,6.512605,49.719472,2.750000,70.000000,14.974141,381,5.652355
716337,34272,32100,347,1825,6.337535,56.816621,4.500000,70.000000,9.844826,381,5.468945
717446,34272,31809,413,2050,7.186625,49.647798,3.000000,70.000000,15.042393,381,5.669029
717456,34272,32014,361,1897,6.588469,62.523281,4.555556,70.000000,12.015612,381,5.823260
773062,34272,32096,351,1825,6.349206,58.164679,5.000000,70.000000,11.426661,381,5.481451
```

Retain existing six sensors for reproducible model comparisons: training missing rates 5.47–5.82%, about 22600–22700 eligible training samples per sensor and comparable availability; the original sample-only 1% threshold does not hold on full training data. This is an explicit revised suitability decision, not evidence that these sensors are optimal. No reselection using test outcomes. If stricter coverage is required, rerun selection using training rows only before any new experiment. R4 has the highest full-period missing rate (7.19%); no replacement solely for favorable results. Routing remains a waypoint approximation.

## Protocol and results

Training rows [0,23990), validation [23990,29131), test [29131,34272). Six lags, 15/30-minute horizons, training-only scaling, fixed GD options, no tuning, measured-only held-out targets, early origin exclusions. Training retains usable imputed values. All twelve fits converged and GD training RMSE matches OLS to four printed decimals. See exact executable reports full_baseline_report_15min.txt and full_baseline_report_30min.txt for sensor counts, coefficients and metrics.

| Horizon | Split | n | LR MAE | LR RMSE | Persistence MAE | Persistence RMSE |
|---|---|---:|---:|---:|---:|---:|
| 15 min | validation | 28206 | 3.7084 | 6.0108 | 3.8324 | 6.4280 |
| 15 min | test | 27275 | 3.9172 | 6.3416 | 4.0806 | 6.7754 |
| 30 min | validation | 28098 | 4.5519 | 7.2412 | 4.5590 | 7.7642 |
| 30 min | test | 27167 | 4.8031 | 7.6743 | 4.8812 | 8.2678 |

LR test RMSE improvement 6.4% and 7.2%, respectively. Horizon-specific eligible sets differ; compare models within each horizon. No generalization claim beyond these sensors and historical split. No measured peak memory or dedicated timing benchmark. All 13 regression suites passed, including strict sample reports. Full experiment checks the pinned dataset and committed reports; ordinary CI does not require the dataset. Future NN comparison must match eligible targets and account for validation tuning/chronological boundary policy.

## Reproduce

Place the checksum-verified HDF5 at data/full/metr-la.h5. Build C++ programs and data_tools with CMake, then run verify_full_dataset, prepare_data --source h5, validate_data --source h5, and linear_baseline --data data/full/processed/traffic_data.csv for each horizon (default and --horizon-steps 6). The full-experiment workflow executes these commands. Raw and processed full files remain ignored.
