# Continuous prediction session (Task 24)

## Motivation and architecture

PredictionSession combines Task 22 TrafficSimulation or Task 23
ManualTrafficInput with the existing forecastStep and WindowForecaster.
The caller constructs either a historical or manual session with a fixed
method, horizon and clock interval. No production routing code changes.

SessionModels owns a WindowForecaster and prepares it exactly once in its
constructor using the verified full METR-LA series. It exposes only a const
reference, so ordinary sessions cannot refit or reload it. Multiple sessions
can borrow the same immutable prepared model owner. That owner and any
borrowed historical series must outlive the sessions and remain unchanged.
Unprepared persistence is supported solely to enable isolated unit tests;
learned methods reject unprepared models. Application demos prepare all models
once with the full dataset, never with fixture or manually entered data.

## Snapshot and state

PredictionSnapshot contains source, method, horizon, origin and target,
one-based accepted frame count, the synchronized SimulationStep (events and
windows), and six WindowForecast results in canonical order. Each successful
frame publishes one snapshot, even during warmup or complete unavailability.
latest() exposes the last accepted snapshot by const reference, valid until
the next successful update/reset. Returned snapshots are value copies.
An old snapshot remains associated with its original timestamp, never a newer
or rejected frame. Session state is Empty before a frame, WarmingUp if fewer
than six accepted frames and no forecasts, Active if at least one prediction
is available, Unavailable after six frames without available forecasts, and
Ended when historical replay is exhausted. Ended takes precedence over Active:
the final snapshot remains accessible and can have available predictions.

## Source processing, timing and resets

Historical advance() consumes one frame. advanceElapsed(ms) delegates to the
deterministic Task 22 clock, returning a vector with every due snapshot in
order, capped by the remaining feed length. No intermediate frame is lost.
Pause/resume apply to elapsed playback, not manual single steps. The caller
provides elapsed milliseconds, with no background thread or wall-clock reads.
Reset by row or exact timestamp clears history, clock progress and latest
snapshot, and does not reprepare models. Invalid resets leave state unchanged.
Manual submitText validates via Task 23; rejection returns a reason and no
snapshot, leaving the accepted-frame counter, timestamp and latest forecasts
unchanged. Manual reset clears state. Wrong-source operations reject explicitly.
No automatically imported warmup history, no skipped frames or automatic wrap.

## Forecast semantics

Each frame uses the unchanged Task 20/21/22 inference path for persistence,
LR or frozen NN at 15/30 minutes. Models are not trained on manual input.
The learned training cutoff and retrospective validation semantics are
preserved. Missing sensors remain independent; no fallback or silent
substitution. Ready windows and forecast availability differ: a learned
forecast can be unavailable before the training cutoff even with six readings.
Forecasting needs no future target or evaluation eligibility flag.

## Demonstration

From repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/prediction_session_demo

The bounded demo shares one model owner between eight historical NN
15-minute updates (rows 34264..34271, virtual 100 ms intervals, two per
elapsed call) and fourteen illustrative manual LR 30-minute updates
starting 2026-12-04 10:00:00. It prints every snapshot and readiness,
including warmup, missing R4 at manual row 6, invalid input rejection at
row 7, recovery after six new valid readings, resets and historical end.
Manual speeds are user-supplied examples, not measured traffic.
The test harness also exercises persistence and all six configurations.

## Verification protocol

Unit tests exercise configuration, invalid sources, model readiness,
warmup, eviction, unavailable states, duplicate/old frame rejection,
clock batching, pause/resume, reset, timestamp and source equivalence.
Full test creates one immutable SessionModels owner and twelve sessions
(six method/horizon configurations for each source), replays all 34,272
frames in each, and compares forecasts including unavailable states at
every origin across sources. Manual text uses max_digits10 precision.
A direct source-window oracle and unchanged inference verify all forecasts
and the held-out subsets (evaluation only); original event provenance,
readiness and recovery counts and final-origin predictions are asserted.
All twelve checkpoint bytes are compared before/after, including resets.
The constructor is the only preparation path in SessionModels; all twelve
sessions and their resets use the same const model reference.
Fixture data is only for isolated tests, not learned preparation.

## Verified execution results

Corrected implementation revision 43f2d19d6df3719fe4821edfee3775b546f458e9
passed both required workflows:
- C++ regression: https://github.com/jawad-48/SPL1/actions/runs/47389792933
- Full METR-LA: https://github.com/jawad-48/SPL1/actions/runs/47389792895

Fixture CI registered 32 suites: 27 passed and five full-data-only suites
were skipped as intended. Full CI passed all 27 regression suites and
explicitly executed the five full-data suites and all demonstrations.
An initial compiler warning about an unchecked fixture timestamp parse was
corrected; the corrected logs contain no compiler warnings or errors.

| Metric | Actual result |
|---|---:|
| Historical frames per configuration | 34,272 |
| Sensor-origin events per configuration | 205,632 |
| Ready sensor-origins | 193,165 |
| Not-ready sensor-origins | 12,467 |
| Missing events | 11,287 |
| Recoveries | 230 |
| Eligible held-out windows | 110,704 |
| Exact held-out forecast comparisons | 332,112 |
| Historical/manual forecast-result comparisons (including unavailable) | 1,233,792 |
| Maximum absolute prediction difference (mph) | 0 |
| Final-origin predictions | 30 |
| Unchanged frozen checkpoints | 12 |

The source comparison count is 34,272 frames times six sensors times
six method/horizon configurations, comparing the historical session
against the manual session. It includes unavailable results; it does
not represent 1,233,792 available numerical forecasts.

Actual demo: historical NN 15-minute final origin 2012-06-27 23:55:00,
target 2012-06-28 00:10:00: R1 65.2682 mph, R2 64.7832, R3 64.5328,
R4 unavailable, R5 68.4117, R6 63.5624. Historical replay terminated
after eight accepted frames; reset published a fresh first frame.
Illustrative manual LR 30-minute forecasts: R4 was 48.8914 mph at
origin 10:25; became unavailable after missing frame 7 (10:30);
malformed R6 input was rejected with accepted count unchanged at seven;
R4 recovered to 54.9261 mph at origin 11:00 (frame 13), target 11:30.
The demo ended with 14 manual frames and reset without model reloading.
All values above are computed forecasts, not measured future speeds.

Task 20, 21, 22 and 23 each separately reproduced 332,112 exact
held-out predictions. All 203 gradient comparisons passed. Both original
full LR reports and Task 19 comparison reports reproduced exactly, with
prediction-file SHA-256
`7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7`.
All 118 historical routing diagnostic lines matched Task 23 after
stripping log timestamps. Second-best waypoint functionality remained
available. Full CI used checksum-verified data; the existing neural
training CI step verifies reproduction of frozen models, not changes to
deployed checkpoints. Execution evidence is from GitHub Actions, not a
separate local build or human-operated terminal session.

## Complexity and limitations

For S sensors, d history observations, method prediction cost P per sensor
and text length L, a historical update costs O(S*(S+d)+S*P), manual update
adds O(L+S^2), a snapshot stores O(S*d), and a batch of K elapsed updates
stores O(K*S*d) in returned snapshots; only the latest is retained by the
session. Model fitting is a one-time cost, not included in update complexity.
Session is single-threaded, in-memory, fixed source/method/horizon and
does not provide live service, final interactive CLI, congestion labels,
dynamic routing or GUI. Future Task 25 should consume the immutable
PredictionSnapshot with matching origin/target and unavailable reasons;
routing::ForecastSnapshot is a separate existing type, so an explicit
adapter should preserve routing semantics instead of duplicating inference.
