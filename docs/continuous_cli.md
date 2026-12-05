# Continuous predictive routing CLI (Task 28)

## Architecture and audit
The original routing command is a single-origin Linear Regression application
with legacy origin selection (row/time/latest/clock) and exit codes 0/1/2/3.
Its source, arguments and tests are unchanged. The new continuous_routing
executable calls runContinuousCli(args,in,out,err), which delegates existing
configuration options to parseApplicationSelection and adds only --frames and
--noninteractive. It builds ApplicationSession using the full-data model
owner. runContinuousSession handles commands/streams and passes each new
snapshot to renderApplicationSnapshot. No model, graph, Dijkstra, rolling
window or classification logic is duplicated. The Task 27 bounded executable
now uses this same renderer; its selection and completion markers, bounds and
reset checks remain unchanged. Its old duplicate display functions were removed.

## Build and configuration
From repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/continuous_routing --help
    ./build/continuous_routing --mode historical --model nn --horizon 15 --from R2 --to R6 --row 34264 --frames 8
    ./build/continuous_routing --mode manual --model persistence --horizon 15 --from R2 --to R6 --noninteractive < tests/application_selection_input.txt

Required options: --mode historical|manual, --model persistence|lr|nn,
--horizon 15|30 (minutes), --from and --to (R1..R6 or canonical IDs).
Historical only: --row N or --time "YYYY-MM-DD HH:MM:SS" (not both),
--interval-ms N. Defaults are row 0 and virtual interval 1000 ms.
Both sources accept --moderate-at MPH, --free-flow-at MPH, --speed-floor MPH
(defaults 30, 50, 0). The positive integer --frames N counts total published
frames, including across manual resets. --noninteractive suppresses prompts
and automatically advances historical playback until the limit or dataset
end. Historical --frames also selects automatic playback, even without
--noninteractive. With neither flag historical mode reads commands. Manual
mode normally reads until quit/EOF, or the optional frame limit.
Help alone succeeds before loading data. Selection mistakes are rejected
before loading data. Dataset-dependent invalid starting positions are setup
errors. No fallback to the two-day fixture.

## Historical controls
In command mode:
- step [N]: advance one or N frames using the configured virtual interval.
- elapsed MS: inject nonnegative elapsed milliseconds into the deterministic
  clock, publishing every due frame and retaining fractional interval remainder.
- pause / resume: no frames advance while paused, and paused elapsed time is
  discarded. reset resumes playback and clears history, clock and latest result.
- reset: restore the configured starting row/timestamp.
- quit / help: terminate normally or print controls.

Every frame still represents a five-minute observation; the interval controls
only virtual playback. No sleep, threads or wall-clock dependence are added.
At exhaustion no wrapping occurs; command mode permits reset or quit,
automatic mode terminates. A large elapsed batch is bounded by remaining
dataset frames. No intermediate snapshot is silently skipped.

## Manual controls
Enter a timestamp, then a line of all six sensor readings:
    2026-12-04 10:00:00
    R1=30 R2=40 R3=50 R4=X R5=60 R6=70
The existing manual parser enforces exact consecutive timestamps, canonical
IDs and finite positive speeds or missing tokens. reset, quit and help are
recognized only at the timestamp prompt; a readings line is always input data.
Rejected pairs emit CLI_REJECT with unchanged accepted count and reason,
then allow retry; they render no replacement snapshot. Missing input is not
imputed by the manual parser. A complete valid missing-value frame is accepted
and may make routes unavailable. Clean EOF between frames succeeds; EOF
inside a pair is an error and the incomplete pair is never submitted.

## Presentation and lifecycle
Each FRAME displays source/model/horizon, origin and target, frame sequence,
historical end flag, R aliases and IDs, observed mph and M/I/U/X provenance,
window count/state, forecast mph or reason, congestion label, best and
alternative waypoint sequences, ETA and leg distance/speed/time/upstream
label, plus routing-unavailable sensors. The renderer uses only const
ApplicationSnapshot data, formats finite positive speeds and finite nonnegative
ETAs, and never prints an unavailable NaN or infinity as a valid number.
Output stream formatting is local. Invalid input emits errors, not stale route
output. Valid unavailable snapshots replace earlier available results.
Startup loads the full processed data once, prepares SessionModels once and
loads distances once per process. Reset delegates to ApplicationSession, not
model preparation. Model/source/horizon are fixed per CLI invocation; to
select new settings, explicitly restart the executable. The reusable API
still supports explicit configuration changes.

Exit codes: 0 normal completion (including EOF, quit, unavailable routes and
frame limit), 1 setup/stream/internal failure, 2 invalid selection or incomplete
manual pair. Bad historical commands and rejected complete manual frames are
recoverable. Input/output failure is reported explicitly. Legacy routing exit
codes remain distinct. CLI_COMPLETE reports total rendered frames, current
session frames, historical end and termination reason.

## Verification protocol
Unit tests use an isolated in-memory persistence fixture and independent
expected output for selection/help, clock commands, pause/resume/reset,
route switch, missing/recovery, rejection/retry, stale ETA protection,
invalid-number guards, EOF/incomplete input, bad streams and legacy help.
Full tests prepare a single full-data model owner, run all twelve selections
through the stream controller, and verify every output frame against a
separate direct ApplicationSession reference, including all sensor rows,
route sequences, ETA, leg details and labels. Each historical selection
starts at 34264 and displays eight frames; each manual selection uses the
15 accepted illustrative input frames and one rejection. This is a bounded
terminal verification, not a claim that 119 days of terminal text were emitted.
Task 27's separate complete 119-day harness remains the full pipeline
equivalence test. CI also invokes the actual continuous_routing executable
in historical and manual modes.

Actual verification results pending.

## Complexity and limits
Each rendered frame adds O(S+L) output work and storage to the existing
application update, with S sensors and L best/alternative route legs.
The CLI retains no independent forecast history. Single-step playback
streams each snapshot; elapsed batches use existing bounded batch storage.
The same upstream speed, directed waypoint distance, snapshot ETA and
illustrative congestion assumptions remain. No live API, GUI, asynchronous
playback or automatic switching is implemented. Task 29 should test the
complete integration and public contracts across the already verified modules;
future GUI should consume ApplicationSession directly, not parse terminal text.
