# GUI readiness (Task 29)

## Integration boundary

The future GUI should directly consume ApplicationSession and
ApplicationSnapshot, not parse terminal output or call separate prediction
and routing algorithms. Framework choice requires supervisor approval;
this task implements no GUI and makes no framework dependency decision.

| GUI requirement | Existing public API |
|---|---|
| Source, method, horizon, endpoints and optional policies | ApplicationConfig, validateApplicationConfig |
| Initialize/reconfigure | ApplicationSession constructor, configure |
| Historical one-frame action | advance |
| Virtual elapsed playback | advanceElapsed(milliseconds) |
| Pause/resume playback | pause, resume (historical only) |
| Manual observation pair | submitText(timestamp, readings) |
| Reset | reset |
| Current state | state, framesAccepted, latest, modelsReady, config |
| Current and forecast traffic | ApplicationSnapshot.prediction |
| Best/alternative route and ETA | ApplicationSnapshot.classified.route |
| Sensor and route-leg labels | classified.traffic.sensors, bestLegs, alternativeLegs |
| End-of-data | historicalEnded on each snapshot, SessionState::Ended |
| Error display | ApplicationUpdate.accepted/reason and exceptions for invalid configuration |

## Resource ownership and lifetime

Load the verified full 119-day TrafficSeries and construct SessionModels
once. Keep both alive and unchanged for every ApplicationSession that
borrows them. Keep the model owner in stable storage; obtain its const
WindowForecaster reference through forecaster(). The application owns a
copy of validated distance records and owns its prediction/router state.
Multiple sessions may share those immutable resources but not mutable
session state. Use straightforward owner lifetime ordering: data and
models first, application session afterward, destroy sessions first.
Avoid moving/replacing borrowed resources while sessions are alive.

latest() and config() return references to session-owned storage.
Do not retain references to latest results across update, reset or
configure; make a value copy if needed for presentation or history.
Returned update/snapshot values are independent copies. A reset clears
latest and accepted count; configure always starts a new session and
validates replacements before committing. Invalid configuration leaves
the old session available. Failed manual input returns no new snapshot
and keeps previous state. A valid unavailable result is current and must
replace the prior displayed ETA. Historical application initialization
now checks absolute time grid and supported date bounds.

## Playback and interaction

Use the GUI event loop on one thread. The backend is single-threaded,
not a background worker or live network service. Feed elapsed milliseconds
to advanceElapsed; it returns every due frame in chronological order,
including intermediate results and per-frame end flags. For manual
step controls, advance is explicit one-frame advancement and does not
consult the elapsed clock; disable the GUI step button while paused if
that is the chosen UI semantics. Pause/resume control virtual elapsed
playback only. Track the GUI's playback control state explicitly, reset
it when configure/reset succeeds, and never start a second advancement
while another call is processing. On end, stop the timer and allow reset.
No automatic wrap, and no automatic source/model substitution.

Manual readings should use the verified timestamp and sensor=value parser.
At a rejected frame display its reason and permit corrected retry at the
same timestamp. Display unavailable reasons independently per sensor.
Keep observed values and provenance distinct from predicted target speeds.
Use canonical IDs for matching and R1-R6 aliases for readable labels.

## Performance and unresolved risks

Full-data setup and initial model preparation are the expensive one-time
operations. A configuration change rebuilds small session/router objects
and validates timeline/distances without rereading data or fitting models.
Per-frame update runs existing inference, routing and classification.
Large elapsed batches may allocate many snapshots (bounded by remaining
dataset); keep GUI timer increments small, and do not block rendering by
requesting an entire dataset batch. Do not claim measured GUI performance
until it exists and has been tested. If UI resource lifetime changes or
worker threads are introduced later, re-evaluate ownership and synchronization.

Use structured routes and labels, not inferred geographic paths.
Sensor-to-sensor directed shortest-road distances are not an adjacent
road map. Route ETAs are predicted snapshot estimates; congestion labels
are heuristic speed bands. No live traffic, measured trip accuracy,
physical road-disjointness, map geometry or validated congestion accuracy
has been established. GUI foundation should be optional and leave headless
build/test paths operational. Confirm the supervisor-approved framework,
platform and C++17 compatibility before adding GUI dependencies.
