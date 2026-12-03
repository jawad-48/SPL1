# Unified window forecasting interface (Task 20)

## Purpose and scope

Historical replay, simulation, manual entry and a future live feed can all supply
the same timestamped observation window. The interface does not know which
source produced it. Task 20 does not change the production routing forecaster,
implement rolling windows or run a continuous session.

## Data and API

`HistoricalWindow` contains a sensor ID and six `SpeedObservation` records
(timestamp in seconds and speed in mph). Supply observations oldest first.
`extractWindow` returns newest first, so x[0] is the origin reading and x[5]
is 25 minutes earlier. Six samples at five-minute intervals represent the
latest six five-minute observations, not 30 minutes of elapsed timestamp span.

`WindowForecaster::prepare(series)` fits the twelve LR models using
`partitionSamples` and `fitComparisonLinear`, and loads the twelve Task 18
checkpoints. The existing parser checks protocol, dataset SHA metadata,
sensor, horizon, checksum and model configuration; preparation additionally
checks partition counts and exact training scaler statistics. The caller must
provide the checksum-verified cleaned full series (use setup_full_data).
No NN fitting takes place in this component. Preparation is transactional.

`predict(window, origin, horizonSteps, method)` needs only history and cached
models. Horizons 3 and 6 mean 15 and 30 minutes. Persistence needs no model
preparation; LR and NN require it. The earliest learned-model origin is
the final training timestamp. Frozen NN validation predictions are retrospective
because candidate selection used that validation period; only origins after
the validation period are appropriate for an untouched prospective test.
This interface intentionally permits Task 19 validation equivalence.

The result records sensor, origin, target, horizon, method, raw mph, availability
and reason. The target timestamp is origin + 300 * horizonSteps. The input
policy follows existing cleaned data: non-finite and nonpositive readings are
unavailable. Raw finite model outputs, including zero or negative values,
are returned unchanged. Operational routing bounds are a separate policy.

Missing readings, malformed windows, invalid IDs, unsupported methods/horizons
and unavailable learned models produce explicit failure reasons. No fallback
or imputation occurs. The window order is never silently changed.

`predictAll` returns approved sensors in their established order, even if a
sensor window is absent or duplicated. Extra unknown IDs are reported as
unavailable. The same origin and horizon apply to every request; an invalid
window does not affect the other sensor results.

## Worked example (illustrative, not measured METR-LA results)

At 10:25, the oldest-first speeds [30,32,34,36,38,40] at
10:00, 10:05, 10:10, 10:15, 10:20, 10:25 produce features
[40,38,36,34,32,30]. Persistence predicts 40 mph at 10:40
(15-minute horizon) or 10:55 (30-minute horizon).
LR calls its fitted raw-unit predictor on these features. NN calls its
frozen predictor using the stored training means, standard deviations and
weights. Neither requires an actual speed at the target timestamp.
If the 10:10 value is missing, all methods report that sensor unavailable.

## Equivalence and regression protocol

`test_window_forecaster` checks the API and independent persistence examples.
`test_window_forecaster_full` reads the full 34,272-row data, prepares the
models once and independently compares each eligible validation/test input
against `compareSample`, including exact numeric equality, timestamps,
deterministic repetitions and all twelve checkpoint file contents.
The expected coverage from Task 19 is 110,704 rows and 332,112 predictions.
A separate final-origin example uses synthetic 45 mph inputs at the final
recorded timestamp, with one missing sensor, to prove no future target is needed.
The full test skips with code 77 only when full data is absent; it never uses
the fixture instead. Full experiment CI must run it after dataset setup.

## Verified execution results

Implementation revision b5fc694f92c8d25072923c4a00a5179200588528 passed both
GitHub Actions runs:
- Regression: https://github.com/jawad-48/SPL1/actions/runs/47127320295
- Full METR-LA: https://github.com/jawad-48/SPL1/actions/runs/47127320251

The regression runner passed 23 suites with one expected full-data-only skip.
The full workflow passed the 23 regression suites and the required full
inference executable separately. The latter reported:

```
WINDOW_EQUIVALENCE rows=110704 predictions=332112 max_abs_difference=0 checkpoints_unchanged=12
```

All 12 frozen checkpoints and Task 19 reports reproduced exactly, including
the full predictions.csv SHA-256:
`7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7`.
Both original full LR reports reproduced exactly. The 118-line historical
route diagnostics block matched the Task 19 log exactly after stripping log
timestamps, and the second-best waypoint sequence was still printed.
All 203 numerical gradient comparisons remained successful. No compiler
warnings or errors were found in the two completed job logs.
The first full workflow configuration failed before job execution because
a replacement accidentally malformed a YAML command; the corrected
revision above passed both required workflows. The local sandbox could
not resolve github.com for an independent clone, so execution evidence
is from GitHub Actions, not a claimed local run.
Original reports, checkpoint files, routing code and comparison code are not
modified by this task.

## Complexity and limitations

For d=6 and hidden width H (8 or 16), feature validation is O(d), persistence
O(d) including validation, LR O(d), NN O(dH). The model lookup scans at most
12 entries. Batch lookup scans the supplied windows for each of six sensors.
Model storage is O(S * K * dH), with S=6 and K=2 horizons. Preparation
fits LR using the existing batch training configuration, O(S*K*E*N*d)
for E epochs and N training samples per model, plus existing diagnostic and
partitioning work. No disk reads or fitting occur in prediction.

No live feed, rolling state, GUI, routing integration or automatic switching.
The input source must supply valid, already cleaned readings; the preparation
API checks metadata and training statistics, not an independent cryptographic
hash of the in-memory series. Use checksum-verified setup_full_data.
