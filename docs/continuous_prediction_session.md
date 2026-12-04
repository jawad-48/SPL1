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

Actual verification results pending.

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
