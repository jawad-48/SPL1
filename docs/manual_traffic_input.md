# Manual traffic observation input (Task 23)

## Motivation and architecture

A second source supplies observations to the same Task 21 TrafficWindow
and Task 20 WindowForecaster. ManualTrafficInput validates synchronized
frames, normalizes sensor identifiers, and commits all six observations
atomically. It returns SimulationStep, reusing TrafficFrame, SensorEvent,
SpeedObservation and RollingWindowResult; forecastStep from Task 22 handles
all methods and both horizons. No forecasting mathematics is duplicated.

## Input and provenance

A ManualReading has a sensor label/ID and optional speed. nullopt means
explicitly missing. Text frame syntax is six whitespace-separated
sensor=speed tokens, in any order; R1..R6 (case-insensitive R) or the six
canonical IDs. Exactly one of each sensor is required. Omissions and
duplicate aliases are rejected; X, x or missing explicitly records a
missing observation. Numeric text accepts decimal and scientific notation,
including an optional sign, but must convert to a finite positive number.
NaN, infinity, zero, negative, hex and trailing characters are rejected.
No automatic conversion or rounding of speed occurs.

Valid manual speeds use Unknown provenance, not METR-LA Measured or
Imputed; explicit missing uses Missing. The manual session/API and demo
identify the source as user-supplied. Its frame row counts accepted frames
within that session, not dataset row IDs. Original historical status files
are never modified, even in historical replay tests.

## Timestamp and atomicity

Each frame requires an explicit YYYY-MM-DD HH:MM:SS civil timestamp via
existing dp::parseTimestamp. No timezone conversion or wall-clock reading.
The timestamp must be a multiple of 300 seconds, within year 0001..9999
with room for a 30-minute target. Every later frame must be exactly 300
seconds after the previous accepted frame. Duplicates, reversed times and
gaps are rejected; enter the omitted frame (using explicit missing where
needed) or reset. No synthetic reading or silent rounding.

Validate six sensor entries and normalize to canonical order before
insertion. Stage the six insertions in a bounded copy of TrafficWindow,
retrieve windows and commit only on success. Validation rejection leaves
all histories, latest timestamp and frame count unchanged. An explicit
missing value is valid input and clears only that sensor's history.

## Rolling windows and prediction

First five consecutive valid observations warm up; sixth becomes ready;
seventh evicts the oldest. A missing value clears history and requires six
new consecutive valid readings. windowsAt(origin) delegates to Task 21
exact-origin checks, so stale or future windows cannot be used. reset()
clears all history and session counters. Prepare WindowForecaster once
using checksum-verified full METR-LA. Pass the accepted step into
forecastStep(step, forecaster, 3 or 6, method). The same chronological
training cutoff and frozen model parameters apply. Manual speeds never
become training targets. No fallback occurs.

## Demonstration

From the repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/manual_traffic_demo
    ./build/manual_traffic_demo < tests/manual_demo_input.txt

Enter method persistence, lr or nn on the first line, then 15 or 30 on
the next line. Enter timestamp and six sensor=speed tokens on separate
lines for each of six frames. Invalid frames are rejected and may be
re-entered; EOF before six accepted frames is an explicit failure.
Example line:
    R1=30 R2=40 R3=50 R4=X R5=60 R6=70
The provided example is illustrative user-supplied input, not measured
traffic. It contains six frames ending 2026-12-04 10:25:00, one missing
R4 reading, and requests NN 15-minute forecasts. The output includes
each sensor's origin, target, speed or reason for unavailability.
With six R1 speeds 30,32,34,36,38,40, persistence returns 40 mph for
10:40 or 10:55. R4 needs one additional valid reading to recover.
The demo is intentionally bounded at six accepted frames.

## Verification protocol

Unit tests cover text and typed validation, aliases, timestamps, gap and
duplicate rejection, atomicity, warmup, eviction, missing recovery, stale
and future retrieval, reset, persistence, both horizons and unprepared
model unavailability. Full tests re-enter all 34,272 source frames through
submitText, formatting each double at max_digits10 to preserve its value.
Compare all 205,632 events, each window against independent direct history
and Task 22 state, and 332,112 held-out predictions against direct Task 20
inference. Source provenance counts are audited separately from manual
Unknown/Missing provenance. Eligibility flags are evaluator-only.
Check final-origin forecasts without future targets and all twelve
checkpoint bytes. No two-day fixture fallback.

Actual verification results pending.

## Complexity and limitations

For S sensors, d history readings, input text length L: parsing O(L),
normalization O(S^2), stage/copy O(Sd), all insertions/retrieval
O(S(S+d)), bounded storage O(Sd) plus O(L) parsing. S=d=6 in this project.
The API can accept indefinitely many frames but the demo is bounded.
No independent dataset hash inside the application; use setup_full_data.
No live service, complete continuous CLI session, dynamic routing,
automatic model selection, congestion classification or GUI. Manual
inputs are not verified real-world observations.
