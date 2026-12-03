# Simulated timestamped traffic feed (Task 22)

## Motivation and architecture

This is historical simulation, not an actual live traffic service. The full
cleaned METR-LA series supplies timestamped frames to HistoricalFeed.
TrafficSimulation consumes exactly one frame per step, inserts its six events
into the Task 21 TrafficWindow, and returns the frame and synchronized window
results. forecastStep delegates to the unchanged Task 20 WindowForecaster.
The caller prepares models once; no per-step fitting or checkpoint loading.

## Frames and cursor

SensorEvent reuses SpeedObservation and adds sensor ID, availability and
ObservationStatus (M measured, I causally imputed, X missing, U unknown).
TrafficFrame has a zero-based row, original timestamp and six events in the
approved order. Missing events retain the source NaN; no new imputation.
The cursor borrows a const TrafficSeries, which must outlive it and remain
unchanged. Construction validates dimensions and the complete timestamp grid
(metadata only), not future speed values. current() peeks the next undelivered
frame; next() returns it and increments the cursor once. At end, both return
nullopt without wrapping. position() then equals the row count. reset(row)
and resetAt(timestamp) require an exact existing position; failed resets
leave state unchanged. The grid is strictly 300 seconds; invalid grid is
rejected. Provenance is validated when its frame is read.

## Clock and playback

SimulationClock accepts a positive interval in real/virtual milliseconds.
elapsed(ms) returns the number of whole intervals due and retains the
remainder. A caller consumes one frame per due step, stopping at end.
The clock never reads wall time, so tests can inject elapsed time directly.
pause() ignores new elapsed time; resume() preserves partial progress.
reset() clears progress and unpauses. Manual simulation.step() advances one
frame independently of the clock. A caller must reset its clock when it
resets the simulation. No threads are launched. Example: interval 1000,
elapsed(999)=0, elapsed(1)=1; elapsed(2500)=2 with 500 ms retained.
One delivered frame represents five historical minutes regardless of pacing.

## Warmup, reset and forecasting

TrafficSimulation owns its cursor and rolling manager. A successful reset
clears all windows; start from the chosen row with no preceding observations
automatically imported. First five valid events per sensor warm up, sixth is
ready; missing events invalidate only that sensor. No speeds after the
current frame are used to construct the returned window. The existing
forecaster's chronological preparation and retrospective validation rules
are unchanged. forecastStep returns six results with explicit unavailability
and no model substitution. Both horizons 3/6 (15/30 minutes) and persistence,
LR and NN are supported. For example, six readings 30,32,34,36,38,40 ending
10:25 predict 40 mph at 10:40 or 10:55 under persistence. If the next frame
contains a missing reading, that sensor needs six new valid readings.

## Demonstration

From repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/traffic_feed_demo
    ./build/traffic_feed_demo --paced 1000

Default mode injects virtual elapsed time with no sleeping. Optional paced mode
sleeps once per frame (positive interval 1..60000 ms), then advances one step;
processing overhead is additional, not compensated. It is a bounded eight-frame
demo, not a continuous interactive CLI. Rows 34264..34271 start with empty
history, print sensor speeds/provenance, readiness, all three methods and
both horizons, and stop at end. Full data is mandatory; never substitutes
the fixture. Use checksum-verified setup_full_data before running.

## Verification protocol

The unit suite uses an independent synthetic series with a missing and an
imputed reading. It tests cursor peek/delivery, end, exact reset, invalid
positions/grid/provenance, elapsed-time accumulation, pause/resume, accelerated
intervals, warmup, isolation, persistence and both horizons. The full suite
consumes all 34,272 frames and compares every event to its source row, every
window to a direct six-row oracle, and all 110,704 eligible validation/test
windows to direct Task 20 inference. Expected Task 21 readiness/recovery
counts, final-origin prediction count and twelve checkpoint bytes are
asserted. Eligibility is evaluator-only; no future target enters the feed.
Full CI explicitly runs Task 20, 21, 22 full tests and the bounded demo.
Fixture CI skips full-only suites if the full file is absent.

## Verified execution results

Implementation revision 6c7ca536367de49209ad4b7151fe168366c2fc54 passed:
- C++ regression: https://github.com/jawad-48/SPL1/actions/runs/47164002710
- Full METR-LA: https://github.com/jawad-48/SPL1/actions/runs/47164002810

Fixture CI registered 28 suites: 25 passed and three full-data suites
were skipped as intended. Full CI passed all 25 regression suites and
explicitly ran all three full suites and the demo. No compiler warnings
or errors appeared in the reviewed logs.

| Metric | Actual result |
|---|---:|
| Frames | 34,272 |
| Sensor events | 205,632 |
| Measured | 192,068 |
| Imputed | 2,277 |
| Missing | 11,287 |
| Unknown provenance | 0 |
| Ready sensor-origins | 193,165 |
| Not ready | 12,467 |
| Recoveries | 230 |
| Held-out windows | 110,704 |
| Prediction comparisons | 332,112 |
| Maximum absolute difference (mph) | 0 |
| Final-origin predictions | 30 |
| Unchanged checkpoints | 12 |

Actual final frame: row 34271, 2012-06-27 23:55:00. Sensor 716328
observed 66.5556 mph; 15-minute persistence/LR/NN predictions were
66.5556/65.1484/65.2682 mph; 30-minute predictions were
66.5556/64.7465/65.4416 mph (display precision). Sensor 717446 was
unavailable; five sensors had ready windows. The demonstration terminated
with FEED_DEMO_COMPLETE end_of_dataset=true next_row=34272.
These are forecasts without future targets, not measured future speeds.

Task 20 and 21 each separately reproduced 332,112 comparisons with zero
difference. All 203 numerical gradient comparisons passed. Both original
full LR reports and Task 19 comparison reports reproduced exactly,
including prediction-file SHA-256
`7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7`.
All 118 historical routing diagnostics lines matched Task 21 after
removing log timestamps. Second-best waypoint output remained available.
The existing full-data setup verified the full data; no sample fallback
occurred. Existing CI neural training reproduces frozen checkpoints for
verification only; Task 22 does not refit or tune deployed neural models.
Execution evidence is GitHub Actions, not an independent local build.
The paced demonstration option is implemented; CI runs virtual playback
and unit tests exercise the clock without real-time delays.

## Complexity and limitations

For N rows, S sensors and d history readings, cursor initialization checks
O(N+S) metadata, timestamp reset O(log N), row reset O(1) in the cursor,
frame delivery O(S), rolling insertion/retrieval O(S*(S+d)), and clock
arithmetic O(1). The borrowed source stores O(NS), while additional live
history and returned frame/window storage are O(Sd); no duplicate dataset
is stored. No automatic warmup, real traffic service, continuous CLI, manual
input, routing changes, congestion classification, model switching or GUI.
The clock provides due-step counts, not an asynchronous scheduler. Application
data must be checksum-verified externally by the existing setup pipeline.
