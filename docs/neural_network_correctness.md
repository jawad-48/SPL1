# Neural correctness and chronological evaluation — Task 17

## Numerical and lifecycle audit

Reviewed math_utils, neural_network, neural_backpropagation, neural_training and the six previous math/neural suites. Existing checks cover He/Glorot bounds and deterministic seeds, shape/finite validation, zero ReLU subgradient, full MSE (not LR half-MSE), gradient shapes and hand results, atomic parameter updates, partial batches, failure rollback, training-only scaling, validation replay and exact checkpoint ties. No production neural arithmetic rewrite justified. Remaining numerical limitations: variance sums can overflow even when the final mathematical variance would fit; very small quantities can underflow; fixed-order mean and variance preserve legacy reports; near-zero scales below 1e-12 use one; repeated shape checks and allocations cost time. Reject nonfinite arithmetic instead of silently clipping. Standalone Standardizer failed fit invalidates that scaler by documented contract; NeuralRegressor trains local objects and preserves a prior fitted pair. applyGradient requires the caller to supply a gradient from current parameters; the trainer computes and applies it immediately. No cross-library bitwise guarantee.

Extended the existing independent central-difference checker (epsilon=1e-6, absolute tolerance=1e-6 unchanged) with 2–2–1 tiny inputs seed 7, 3–4–1 moderately large inputs seed 17, 3–5–1 standardized constant feature/target seed 123, and 1–1–1 all inactive seed 999. Biases deliberately keep activations away from kinks; these are mathematical fixtures, not training initializations. Existing 143 comparisons retained; new 60 expected (9+21+26+4). Test zero gradient for a standardized constant feature. Added cumulative improvement/patience test, constant-feature/target validation fitting and deterministic refit. Actual execution evidence appended after CI.

## Shared chronological eligibility

partitionSamples builds valid samples once using existing buildSamples, then partitions by target row using chronologicalBoundaries (70/15/15). Training retains usable imputed targets. Validation origin >= trainEnd-1; test origin >= validationEnd-1. Held-out targets must be Measured, even when provenance is absent. Grid/missing exclusions precede origin exclusions, then provenance, so counts are disjoint. Preserve row IDs and complete sample vectors; future NN/LR/persistence must score identical rows. Inputs at origin or earlier, including legitimate previous-partition history. Six lags cover six five-minute observations (25 minutes first to last); H=3/6. No change to original baseline or routing cutoff.

Synthetic 60-row fixture verifies exact target ranges for both horizons, measured-only policy, missing and irregular windows, accounting, causal inputs and future-data mutation not affecting scaling. Full eligibility_audit defaults to full path, requires 34272 rows, selected sensors and provenance, independently enumerates valid rows and compares counts, including legacy measured test rows and additional measured exclusions. CI setup verifies actual HDF5 checksum and cleaned provenance. No neural fitting or test scoring in the audit.

## Frozen comparison plan for Tasks 18–19

Use six approved sensors and both 15/30 minute horizons (one model per sensor/horizon). Fixed ordered candidate list per sensor/horizon: A 6–8–1 rate .02; B 6–8–1 rate .005; C 6–16–1 rate .02. All batch 128, max 80 epochs, patience 10, minImprovement 1e-6 standardized MSE, initialization/shuffle seeds 42, shuffle training indices only. These are engineering choices balancing compute and modest capacity, not tuned results. No candidate revisions after neural test scoring. Fit shared scaler and gradients only on partition.train; use partition.validation measured targets to select lowest restored standardized MSE, first exact tie wins, epoch zero eligible. Report all candidates, training/validation histories, best and executed epochs, numerical failures. Keep selected models frozen; no refit on validation. Task 18 must not score test predictions: persist exact selected parameters, scaler, configuration and provenance for Task 19; verify reload reproduces predictions. Test rows may be counted but not used for choices. If every candidate fails for a sensor/horizon, mark experiment failed/incomplete, do not silently drop rows. Invalid/nonfinite predictions fail the comparison rather than silently filtering or clipping; finite negative raw predictions remain in evaluation and separately report physical invalidity. Routing policy later separate. Task 19 evaluate LR trained on identical training rows, persistence last observed and selected NN on identical validation/test rows; no test-driven decisions. Per sensor and pooled MAE/RMSE in mph, pooled sum of errors/squares divided by total observations, no simple average of sensor RMSE. Keep original full baseline reports unchanged, new protocol results separately named. Report coverage, failure counts, training runtime if measured, candidate configuration and reproducibility. Validation is selected performance, not unbiased generalization.

## Complexity and limitations

For N rows and d lags/H horizon, buildSamples time O(N(d+H)) and partition O(N) with O(Nd) sample storage; moving samples avoids duplicating feature vectors. Audit repeats an independent linear enumeration. Finite differences cost O(P*n*hd) for P parameters, n batch rows; only small fixtures. No measured performance benchmark, cross-platform verification, real road connectivity or neural traffic accuracy yet. Future pipeline must enforce the frozen protocol and test isolation; this task does not implement training/persistence of traffic models.

## Audit strengthening before execution

The independent full-data reference now checks exact target/origin row identities, all six feature values, actual targets, persistence input and every disjoint exclusion count, not merely totals. Gradient logs additionally report maximum scale-normalized discrepancy |g_num-g_analytic|/max(1,|g_num|,|g_analytic|), a relative-style diagnostic robust near zero; the original absolute tolerance remains the sole gradient threshold. Synthetic partition tests also verify the exact retained imputed sample and invalid sensor/horizon rejection.

## Executed verification of the original implementation

Commit 7b6fe3c29056b756b8fbe4326fabe9d8c947fe75 passed Linux [regression 46948531984](https://github.com/jawad-48/SPL1/actions/runs/46948531984) and [full experiment 46948531931](https://github.com/jawad-48/SPL1/actions/runs/46948531931). All 20 CTest suites passed in both workflows. No compiler warning/error lines observed in either log. Math, initialization, forward, backpropagation, training, validation and partition suites reported 46/31/49/47/54/41/26 checks, respectively (294 total, zero failed). All 203 numerical comparisons passed, including all original 143. Actual maximum absolute discrepancy 2.865651715922e-09, with unchanged epsilon=1e-6 and tolerance=1e-6. Both full baseline report diffs were empty. Full route diagnostics matched Task 16 final run 46940672744 exactly (10280 origins, 308400 checks; default demo ETA 3.474 min and direct second-best waypoint). Full-data setup verified the same 119 days and six sensors. No traffic neural fit or test scoring.

Actual gradient evidence:

```text
GRADIENT_CHECK small_single count=13 max_abs_error=2.096669504681e-09 epsilon=1e-6 tolerance=1e-6 away_from_kinks=1
GRADIENT_CHECK default_single count=65 max_abs_error=2.857598185857e-11 epsilon=1e-6 tolerance=1e-6 away_from_kinks=1
GRADIENT_CHECK default_batch count=65 max_abs_error=1.287611683942e-11 epsilon=1e-6 tolerance=1e-6 away_from_kinks=1
GRADIENT_CHECK tiny_batch count=9 max_abs_error=7.241304869899e-12 epsilon=1e-6 tolerance=1e-6 away_from_kinks=1
GRADIENT_CHECK moderate_batch count=21 max_abs_error=3.424016625786e-11 epsilon=1e-6 tolerance=1e-6 away_from_kinks=1
GRADIENT_CHECK constant_feature_target count=26 max_abs_error=2.865651715922e-09 epsilon=1e-6 tolerance=1e-6 away_from_kinks=1
GRADIENT_CHECK inactive_batch count=4 max_abs_error=4.951061782776e-11 epsilon=1e-6 tolerance=1e-6 away_from_kinks=1
```

Actual per-sensor eligibility evidence (disjoint exclusion categories):

```text
ELIGIBILITY rows=34272 trainEnd=23990 validationEnd=29131
ELIGIBILITY_COLUMNS horizon,sensor,candidates,train,validation,test,val_early,test_early,val_nonmeasured,test_nonmeasured,missing,irregular,legacy_test,additional_measured_test_excluded
ELIGIBILITY_ROW 15,716328,34264,22678,4695,4572,2,2,86,54,2175,0,4574,2
ELIGIBILITY_ROW 15,716331,34264,22701,4703,4572,2,2,83,54,2147,0,4574,2
ELIGIBILITY_ROW 15,716337,34264,22721,4727,4572,2,2,75,54,2111,0,4574,2
ELIGIBILITY_ROW 15,717446,34264,22702,4631,4401,2,2,88,64,2374,0,4403,2
ELIGIBILITY_ROW 15,717456,34264,22641,4724,4574,2,2,78,52,2191,0,4576,2
ELIGIBILITY_ROW 15,773062,34264,22721,4726,4572,2,2,76,54,2111,0,4574,2
ELIGIBILITY_ROW 30,716328,34261,22623,4676,4551,5,5,86,54,2261,0,4556,5
ELIGIBILITY_ROW 30,716331,34261,22650,4684,4551,5,5,83,54,2229,0,4556,5
ELIGIBILITY_ROW 30,716337,34261,22670,4711,4551,5,5,75,54,2190,0,4556,5
ELIGIBILITY_ROW 30,717446,34261,22650,4609,4380,5,5,88,64,2460,0,4385,5
ELIGIBILITY_ROW 30,717456,34261,22587,4708,4553,5,5,78,52,2273,0,4558,5
ELIGIBILITY_ROW 30,773062,34261,22670,4710,4551,5,5,76,54,2190,0,4556,5
ELIGIBILITY independent counts agree
```

Totals across six sensors for 15 minutes: 205584 candidates, 136164 training, 28206 validation, 27263 test, 12 early validation, 12 early test, 486 non-measured validation, 332 non-measured test, 13109 missing, 0 irregular. Legacy test 27275, extra measured test exclusions 12. For 30 minutes: 205566 candidates, 135850 training, 28098 validation, 27137 test, 30 early validation, 30 early test, 486 non-measured validation, 332 non-measured test, 13603 missing, 0 irregular. Legacy test 27167, extra measured test exclusions 30. Training/validation counts remain unchanged from the original baseline. All excluded rows at the new test boundary were otherwise eligible measured targets.

The audit-strengthening commit 9d595662e320a514987729572c27fc71b9b937b7 adds row-identity and exact value/exclusion verification and scaled gradient diagnostics. It changes no model arithmetic or sample partitioning policy. The results above are from the original implementation CI, not a claim that the strengthened audit already ran. Integration requires both workflows to succeed on the final revision. Initial workflow publication was delayed; no test failure was observed in the completed original runs.
