# Rolling historical observation window (Task 21)

## Purpose and architecture

TrafficWindow is a source-independent, bounded in-memory history manager. A future
feed will call insert(sensorId, observation); get(sensorId, origin) and
getAll(origin) expose ready HistoricalWindow objects to Task 20 WindowForecaster.
No model fitting, checkpoint loading, routing or feed execution occurs here.

## State and insertion

Each approved sensor has a vector of at most six SpeedObservation records, an
optional last consumed timestamp, and an interruption reason. The existing
Task 20 structures are reused. Observations are oldest first; the forecaster
converts them to newest-first features. Inserting a seventh reading erases the
first element before appending the newest. For six entries this is simple and
bounded.

The four states are Empty (no consumed timestamp), WarmingUp (initial run of
one to five valid readings), Ready (six valid contiguous readings ending at
the requested origin), and Unavailable (interruption, stale or future history,
or unknown sensor). The result reports retained count, latest timestamp,
reason, and only exposes the full window when ready.

Unknown sensors, duplicate/out-of-order timestamps, and timestamps outside the
safe Task 20 arithmetic range are rejected without state mutation. Any forward
timestamp not exactly 300 seconds after the last event is a gap; discard the
old history and restart with the new reading if valid. A non-finite or
nonpositive speed consumes its timestamp but clears the history; it is not
stored as a speed. InsertionResult.accepted means the timestamp was consumed,
not that the reading was valid; usable indicates a valid speed. A correction
at the same timestamp is rejected. No missing reading is synthesized. The
source may supply already causally imputed readings from the existing cleaned
dataset, but the manager does not impute anything itself.

After a gap or missing reading, the sensor remains Unavailable until six
consecutive valid readings arrive. A gap may establish a new five-minute phase;
absolute clock alignment is the responsibility of the source. Timestamp
arithmetic is range checked.

getAll returns six independent results in approved sensor order. A request
must match each sensor's latest timestamp exactly; no stale or future history
is exposed. There is no batch insertion API or implicit fallback. reset(id)
clears one sensor; resetAll clears every sensor. Unknown reset returns false.

## Worked example

At 10:00 through 10:25, insert 30,32,34,36,38,40 mph. After five readings the
sensor is warming up; after six it is ready. At 10:30 insert 42 mph; the
10:00 reading is evicted, leaving [32,34,36,38,40,42] chronologically.
Persistence predicts 42 mph for 10:45 or 11:00. If 10:35 is missing, history
is cleared; valid readings at 10:40 through 11:05 restore readiness at 11:05.
A second sensor can remain ready independently throughout.

## Integration

Prepare WindowForecaster once with checksum-verified full data. Call
TrafficWindow::insert for each observation, then TrafficWindow::get or getAll
at the origin. Pass each Ready result's window into the existing predict
function for persistence, LR or frozen NN, with horizon steps 3 or 6.
Unavailable states must remain explicit. Task 20 training cutoff and raw
prediction semantics are unchanged.

## Verification protocol

The unit suite exercises ordering, repeated eviction, warmup, interruptions,
missing/non-finite/nonpositive values, resets, stale/future history, sensor
isolation, timestamp overflow and persistence. The full suite sequentially
inserts every sensor reading at every one of the 34,272 timestamps, including
missing events. At each origin, an independent direct six-row oracle checks
readiness and every retained ready value and timestamp. Shared eligibility
flags are used only by the evaluator to select held-out comparisons; no future
target is passed to the manager or predictor. Both horizons and all three
methods must match direct-window Task 20 predictions exactly on all 110,704
eligible validation/test windows (332,112 predictions). Actual final-origin
predictions are checked without future targets, as are the original twelve
checkpoint bytes. Full CI explicitly executes both Task 20 and Task 21
full-data suites; fixture-only CI skips those two suites.

## Verified execution results

Implementation revision 9642c3b6a09f08de3bbbc94953cd9218eb0727fe passed:
- C++ regression: https://github.com/jawad-48/SPL1/actions/runs/47160999061
- Full METR-LA: https://github.com/jawad-48/SPL1/actions/runs/47160998963

Fixture CI registered 26 suites: 24 passed, two full-data-only suites skipped
as intended. Full CI passed all 24 regression suites and explicitly ran both
full-data executables. No compiler warnings or errors appeared in the reviewed
logs.

Actual full historical rolling results:

| Metric | Result |
|---|---:|
| Timestamps | 34,272 |
| Sensor-origin checks | 205,632 |
| Ready sensor-origins | 193,165 |
| Not-ready sensor-origins | 12,467 |
| Missing events | 11,287 |
| Recoveries | 230 |
| Eligible held-out windows | 110,704 |
| Forecast comparisons | 332,112 |
| Maximum absolute prediction difference (mph) | 0 |
| Final-origin predictions without future targets | 30 |
| Unchanged frozen checkpoints | 12 |

The final-origin prediction count is five ready sensors times two horizons
times three methods. These predictions use actual final historical observations;
the sixth sensor is not ready. Held-out counts are unchanged: 28,206 validation
and 27,263 test windows at 15 minutes; 28,098 validation and 27,137 test windows
at 30 minutes. Task 20 separately reproduced all 332,112 predictions with zero
maximum difference. All 203 numerical gradient comparisons passed. Both original
full LR reports and Task 19 comparison reports were reproduced exactly; the
prediction file SHA-256 remained
`7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7`.
All 118 lines of historical route diagnostics matched the Task 20 log after
removing log timestamps, and the second-best waypoint sequence remained
available. Full-data setup used the existing checksum-verified pipeline, with
no sample fallback. The pre-existing CI neural training step reproduces models
for verification only; Task 21 neither changes nor refits deployed checkpoints.
Execution evidence is from GitHub Actions, not a separate local build.

## Complexity and limitations

For S sensors and window size d, lookup O(S), insertion O(S+d) with vector
eviction, retrieval O(S+d), all-sensor retrieval O(S*(S+d)), storage O(S*d).
S=6 and d=6, so costs are bounded; at most 36 speed observations are retained.
This is single-threaded, in-memory state; no clock, replay application, manual
input, live connection, batch transaction, persistence, model switching,
congestion classification, GUI or production routing changes. The next task
adds a simulated timestamped feed.
