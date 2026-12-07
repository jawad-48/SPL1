# Realistic simulation scenarios — Task 31

## Predeclared selection protocol
Task 30 base f0790fe7f650c74698c2586ac8054cf88dae6a0d; both required
workflows passed. GUI remains deferred. Use the checksum-verified full
119-day METR-LA dataset, static directed distances and frozen models.
This is a descriptive scenario search, not an independent accuracy test.

Existing demonstrations: traffic_feed_demo covers cursor/clock/end;
manual_traffic_demo covers synchronized input; prediction_session_demo
covers repeated predictions/reset; dynamic_routing_demo covers illustrative
direct/via/direct and recovery; congestion_demo covers threshold labels;
application_selection_demo covers all selections in bounded runs;
continuous_routing is the production interactive CLI. These are retained.
Missing: reproducibly selected real historical transitions with their actual
input windows, common-input comparison across all six model/horizon
choices, independently verified leg and alternative costs. One focused
scenario executable fills this gap; it does not replace the production CLI.

Scan every row (0..34271) using the production ApplicationSession,
persistence 15 minutes, separately for R2->R6, R2->R3 and R1->R4.
R1->R4 provides a different origin and destination from the original
R2-centered examples. Only candidate origins >=29130 (held-out origin
period) are selected; a target beyond the final observation is permitted
for inference, not evaluation. Choose earliest matching row per pair and
criterion; no NN outcome used to select. For A-D, inspect source readings
at three consecutive origins, all measured, all source forecasts available,
and all best routes reachable. Default thresholds 30/50 mph. Conditions:
- stable: range <=2 mph over three source readings, same best waypoint
  sequence, same source congestion category, ETA difference <=10% of first.
- developing: two consecutive decreases each >=2 mph, total >=8 mph,
  last ETA > first; category change is recorded, not required.
- rapid: most recent measured decrease >=10 mph, last ETA > previous.
- recovery: first reading <50 mph, two strictly increasing readings,
  total increase >=8 mph, last ETA < first.
- missing/recovery: source measured/usable forecast was available at
  previous origin, current source observation missing, current best route
  unavailable, then first subsequent available source/route. Report any
  incomplete episode explicitly (not a recovered scenario).
- waypoint change: consecutive reachable routes with different paths.
- same path/ETA change: consecutive reachable same paths and ETA difference
  >0.01 min.
- destination missing: missing destination observation and unavailable
  destination forecast while best route remains reachable.
- intermediate missing: previous best path has an interior waypoint whose
  current forecast becomes unavailable and current source is available.
- alternative loss: previous alternative reachable, current best reachable,
  current alternative unavailable. Record NOT_FOUND rather than fabricate.
- boundary: final two origins, report target beyond dataset and termination.

For the primary pair replay every found scenario above (boundary included).
For the two additional pairs replay earliest waypoint change or stable
scenario, whichever exists (waypoint preferred), plus boundary. Supplement after initial scan: also replay the first
destination-missing case found for R1->R4; the search criteria and
earliest-match selection remain unchanged.
Replays start five rows before the first reported origin so every ready
window can be rebuilt independently, and include every frame until the
last reported origin. Scan and replay use one immutable SessionModels
owner and distance load. Repeat the selected primary stable, developing,
rapid, recovery, waypoint change and boundary cases across all six
method/horizon combinations; other cases use selection configuration.
Report exact raw speeds (max_digits10), timestamps, statuses, ready-window
readings, route and alternate sequences, leg costs, and missing reasons.
Historical status is taken from the validated series for each exposed
window timestamp; manual status is U for valid supplied readings.
Independent enumeration of all simple directed paths verifies each
reported best/second-best cost using literal 1609.344/60 conversion.
No change to the graph or model; no physical road disjointness claim.

Manual cases: one explicit illustrative sequence with six warmup frames,
gradual slowdown, R1 speed increase (potential waypoint change), valid
missing R2/R4, malformed retry, six valid recovery frames, reset and fresh
first frame. Repeat all six model/horizon choices. Separately, a persistence
15-minute illustrative outage sequence makes an initially useful intermediate
R1 unavailable, then leaves only R2 available (including an unavailable
destination R6); observe direct route, loss of alternative, and recovery
when all readings become usable again. These are supplied missing values,
not altered historical data or edges. Actual labels and routes
are reported, not forced. Use the existing production CLI for playback
control and separate reproducible manual input. Historical source labels
and manual sequence indices are distinct; no manual dataset rows.
No live traffic or actual trip-time accuracy claims. Task 32 handles
comparative evaluation, Task 33 final examiner presentation.

## Execution evidence
First implementation 1518d58bb373f53d782d79b166c51e39c406e555 passed
regression 47918857015 and full METR-LA 47918856956. 34 fixture-compatible
suites passed; 11 full-only skipped there and passed in the full workflow.
All 102,816 scan frames, 25 pair/criterion matches, 42 replays,
134 historical report frames, 102 illustrative manual report frames
(including six fresh first frames after reset) and 236 independent route
views verified. Existing 204 diagnostic/statistical lines reproduced in
order; the only two new matching CLI markers were
CLI_COMPLETE frames=16 session_frames=16 ended=false reason=eof and
CLI_REJECT unchanged_frames=10 reason=invalid speed for R1.
All 118 legacy routing diagnostic lines matched exactly, no compiler
warnings/errors observed. The new supplementary destination/outage
replays and strengthened reporting checks require verification on the
updated revision before integration.

## Verified supplemented implementation

Revision 4f3df897b8dc5641e8d2798d576a076016892fac passed
[regression](https://github.com/jawad-48/SPL1/actions/runs/47919970321)
and [full METR-LA](https://github.com/jawad-48/SPL1/actions/runs/47919970330).
34 fixture-compatible and 11 full-only suites passed across the two
workflows, 45 registered in total. The full-data artifact
realistic-traffic-scenarios contains the complete raw-precision plain-text
report and actual CLI output/error stream. No compiler warnings or errors
observed. The scan ran all 34,272 rows for each of three endpoint pairs.
Of 33 criterion/pair combinations, 25 were found (some refer to the same
event). Eight not-found cases are retained, not manufactured.

```text
SCENARIO_UNIT selection=true earliest=true measured_only=true
SCENARIO_REJECT model=persistence horizon=15 unchanged_frames=10 reason="invalid speed for R1"
SCENARIO_MANUAL_COMPLETE model=persistence horizon=15 frames=16 reset=true recovered=true
SCENARIO_REJECT model=lr horizon=15 unchanged_frames=10 reason="invalid speed for R1"
SCENARIO_MANUAL_COMPLETE model=lr horizon=15 frames=16 reset=true recovered=true
SCENARIO_REJECT model=nn horizon=15 unchanged_frames=10 reason="invalid speed for R1"
SCENARIO_MANUAL_COMPLETE model=nn horizon=15 frames=16 reset=true recovered=true
SCENARIO_REJECT model=persistence horizon=30 unchanged_frames=10 reason="invalid speed for R1"
SCENARIO_MANUAL_COMPLETE model=persistence horizon=30 frames=16 reset=true recovered=true
SCENARIO_REJECT model=lr horizon=30 unchanged_frames=10 reason="invalid speed for R1"
SCENARIO_MANUAL_COMPLETE model=lr horizon=30 frames=16 reset=true recovered=true
SCENARIO_REJECT model=nn horizon=30 unchanged_frames=10 reason="invalid speed for R1"
SCENARIO_MANUAL_COMPLETE model=nn horizon=30 frames=16 reset=true recovered=true
SCENARIO_OUTAGES_COMPLETE frames=14 intermediate_missing=true destination_missing=true alternative_loss=true recovered=true
SCENARIO_COMPLETE scanned=102816 found=25 replays=43 historical_frames=136 manual_frames=116 oracle_views=252 models_ready=true
```

43 historical replay configurations produced 136 reported historical frames
(excluding replay warmup); 116 manual report frames comprise six runs of
16 accepted frames and one reset-first frame each, plus a 14-frame outage
sequence. The 252 reported views independently check best and alternate
costs, route-leg distances, upstream speeds and ETA sums, direct cost,
raw forecast pricing and congestion classification. Ready windows are
checked against direct inference and actual historical timestamps, values
and provenance; no future observation is used. Selected replays verify
their original selection predicates. One model owner and one distance
table load are shared across scans/replays. Existing tests verify frozen
checkpoint bytes; full CI also uses git diff on the checkpoint directory.

### Actual selection results
| Criterion | Pair | First row | Last row |
|---|---|---:|---:|
| stable | R2->R6 | 29146 | 29148 |
| developing | R2->R6 | 29225 | 29227 |
| rapid | R2->R6 | 29225 | 29227 |
| recovery | R2->R6 | 29283 | 29285 |
| missing_recovery | R2->R6 | 29254 | 29281 |
| waypoint_change | R2->R6 | 29130 | 29131 |
| same_path_eta | R2->R6 | 29132 | 29133 |
| destination_missing | R2->R6 | Not found | — |
| intermediate_missing | R2->R6 | Not found | — |
| alternative_loss | R2->R6 | Not found | — |
| boundary | R2->R6 | 34270 | 34271 |
| stable | R2->R3 | 29146 | 29148 |
| developing | R2->R3 | 29225 | 29227 |
| rapid | R2->R3 | 29225 | 29227 |
| recovery | R2->R3 | 29283 | 29285 |
| missing_recovery | R2->R3 | 29254 | 29281 |
| waypoint_change | R2->R3 | 29130 | 29131 |
| same_path_eta | R2->R3 | 29132 | 29133 |
| destination_missing | R2->R3 | Not found | — |
| intermediate_missing | R2->R3 | Not found | — |
| alternative_loss | R2->R3 | Not found | — |
| boundary | R2->R3 | 34270 | 34271 |
| stable | R1->R4 | 29133 | 29135 |
| developing | R1->R4 | 29240 | 29242 |
| rapid | R1->R4 | 29572 | 29574 |
| recovery | R1->R4 | 29574 | 29576 |
| missing_recovery | R1->R4 | 29254 | 29281 |
| waypoint_change | R1->R4 | 29597 | 29598 |
| same_path_eta | R1->R4 | 29130 | 29131 |
| destination_missing | R1->R4 | 33140 | 33141 |
| intermediate_missing | R1->R4 | Not found | — |
| alternative_loss | R1->R4 | Not found | — |
| boundary | R1->R4 | 34270 | 34271 |

### Historical examples (2012, primary pair R2->R6, persistence 15 min)
| Case | Origin(s) | Best path | ETA minutes |
|---|---|---|---|
| stable | Jun 10 04:50, 04:55, 05:00 | direct throughout | 1.836750, 1.806585, 1.796386 |
| developing / rapid | Jun 10 11:25, 11:30, 11:35 | R2-R1-R6 throughout | 1.890153, 2.003319, 2.178875 |
| recovery | Jun 10 16:15, 16:20, 16:25 | R2-R1-R6 throughout | 2.390060, 2.393829, 2.093025 |
| missing/recovery | Jun 10 13:50 to 16:05 | via R1, unavailable, via R1 | 2.412301, NA (26 origins), 2.217129 |
| waypoint change | Jun 10 03:30 to 03:35 | via R1 then direct | 1.840994, 1.796748 |
| boundary | Jun 27 23:50, 23:55 | direct then via R1 | 1.885730, 1.864208 |

The developing and rapid rules select the same episode; recovery criteria
require a lower final ETA, not monotonic ETA improvement. The actual final
origin 2012-06-27 23:55 permits 15/30 min predictions targeting June 28
00:10/00:25; these targets are beyond recorded data and are not scored.
Historical R1->R4 destination outage: rows 33140/33141, Jun 24 01:40/01:45;
best route stays direct, ETA 2.775712/2.840368 min although destination
forecast becomes unavailable. Additional pairs' first waypoint changes are
R2->R3 rows 29130/29131 and R1->R4 rows 29597/29598.
No qualifying historical intermediate outage or alternative disappearance
found for these endpoint pairs in the selected period/configuration.

### Actual rolling window, R2 (oldest first)
At 04:50 all six measured speeds are 68.3333, 68.125, 65.2222, 68.5,
67.7778, 67.375 mph (04:25 to 04:50). At 04:55 the oldest is discarded,
68.5 appended; the six readings are 68.125, 65.2222, 68.5, 67.7778,
67.375, 68.5. Forecasts 67.375 and 68.5 mph for 05:05/05:10.
Raw window timestamps, values, status and leg cost records:
```text
SCENARIO_FRAME stable source=historical model=persistence horizon=15 frame=6 row=29146 origin="2012-06-10 04:50:00" target="2012-06-10 05:05:00" from=716331 to=773062 best=R2-R6 eta=1.8367501878085786 alternative=R2-R1-R6 alt_eta=1.8493055360637924 direct_eta=1.8367501878085786 reason="" alt_reason="" ended=0
SCENARIO_FRAME stable source=historical model=persistence horizon=15 frame=7 row=29147 origin="2012-06-10 04:55:00" target="2012-06-10 05:10:00" from=716331 to=773062 best=R2-R6 eta=1.8065845825343498 alternative=R2-R1-R6 alt_eta=1.8388059872645408 direct_eta=1.8065845825343498 reason="" alt_reason="" ended=0
  SENSOR 716331 observed=67.375 status=M window_count=6 state=ready forecast=67.375 label=free-flowing reason=""
    WINDOW 716331 "2012-06-10 04:25:00" mph=68.333299999999994 status=M
    WINDOW 716331 "2012-06-10 04:30:00" mph=68.125 status=M
    WINDOW 716331 "2012-06-10 04:35:00" mph=65.222200000000001 status=M
    WINDOW 716331 "2012-06-10 04:40:00" mph=68.5 status=M
    WINDOW 716331 "2012-06-10 04:45:00" mph=67.777799999999999 status=M
    WINDOW 716331 "2012-06-10 04:50:00" mph=67.375 status=M
  SENSOR 716331 observed=68.5 status=M window_count=6 state=ready forecast=68.5 label=free-flowing reason=""
    WINDOW 716331 "2012-06-10 04:55:00" mph=68.5 status=M
```

### Six-model comparison at row 29227, June 10 11:35
Observed R2 47.8571 mph; all six configurations choose R2-R1-R6.
| Model | Horizon | R2 forecast mph | Label | Best ETA min | Direct ETA min |
|---|---:|---:|---|---:|---:|
| persistence | 15 | 47.857100 | moderate | 2.178875 | 2.585845 |
| LR | 15 | 53.250901 | free-flowing | 2.079406 | 2.323924 |
| NN | 15 | 50.908330 | free-flowing | 2.096277 | 2.430860 |
| persistence | 30 | 47.857100 | moderate | 2.178875 | 2.585845 |
| LR | 30 | 53.763464 | free-flowing | 2.080787 | 2.301768 |
| NN | 30 | 50.951728 | free-flowing | 2.082871 | 2.428790 |
This is descriptive; neither the lower ETA nor the predicted class is
proof of better accuracy. Task 32 will use common eligible measured targets.

### Independent waypoint calculation
At 03:30 R2 forecast 66.8889 mph, R1 67.3333 mph. Via costs:
874.5/(66.8889*26.8224)=0.487425 min and
2444.6/(67.3333*26.8224)=1.353569 min, sum 1.840994.
Direct cost 3319.3/(66.8889*26.8224)=1.850098.
At 03:35 R2 68.875 mph, R1 66.75 mph, direct 1.796748 vs via
0.473370+1.365397=1.838767 min. The initial advantage is about
0.55 seconds under this mathematical model, not measured road savings.
The exhaustive simple-path check verifies both choices and second cost.

### Illustrative manual demonstration
| Time (2026-12-04) | R2 speed mph | Persistence label | Best path | ETA min |
|---|---:|---|---|---:|
| 10:25 | 55 | free-flowing | R2-R6 | 2.250019 |
| 10:30 | 45 | moderate | R2-R6 | 2.750023 |
| 10:35 | 35 | moderate | R2-R6 | 3.535744 |
| 10:40 | 25 | heavy | R2-R1-R6 | 2.443387 |
| 10:45 | missing | unavailable | unavailable | NA |
| 11:15 | 55 | free-flowing | R2-R6 | 2.250019 |
R1 becomes 80 mph at 10:40; direct costs 4.950042 minutes.
R2/R4 missing at 10:45; malformed retry rejected at accepted count ten;
recovery after six valid frames. All six configurations recovered/reset,
and the actual CLI consumed the same fixture with 16 accepted frames and
clean EOF. Supplementary manual outage at 12:25 via R1 1.954337, at 12:30
R1 unavailable and direct 3.093776, alternative R2-R3-R6 10.745174;
at 12:35 R2 alone available, direct 3.093776, no distinct alternative;
at 13:05 all windows recovered and via R1 1.954337 again. Destination
availability is not required because its outgoing speed is not used.
The illustrative timestamp and speeds are not measured live traffic.

### Reproduce
From repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/scenario_demo --unit
    ./build/scenario_demo > build/realistic_scenarios.txt
    ./build/continuous_routing --mode historical --model persistence --horizon 15 --from R2 --to R6 --row 29141 --frames 8
    ./build/continuous_routing --mode manual --model persistence --horizon 15 --from R2 --to R6 --noninteractive < tests/realistic_scenario_input.txt
The stable CLI replay starts five rows before the first selected origin.
For playback controls use the existing CLI interactive mode (no --frames):
step 2, pause, step 3, resume, elapsed 200, reset, step 8, quit
at row 34264 with --interval-ms 100. Full CI reproduced the earlier
control demonstration (12 published frames across reset, final session
eight frames, ended=true, reason=quit). Virtual interval is not the
five-minute observation spacing or measured wall-clock performance.
The scenario artifact preserves exact numeric data without committing
large output files to the repository.

### Backend regression and limitations
All 204 previously selected result lines reproduced in order, with only
two additional CLI markers specific to this scenario fixture. All 118
legacy route diagnostics identical. Preserved 203 gradient checks,
Tasks 20-24 five sets of 332,112 exact held-out forecast comparisons,
1,233,792 Task 24 source comparisons, Task 25 411,264 updates and 34,434
route oracle checks, Task 26 1,233,792 labels, 205,632 route views and
307,090 leg labels, Task 27 all 12 configurations, 411,264 frames,
1,233,792 source and reference comparisons each, 411,264 route comparisons,
Task 28 138 frames, 828 sensor rows and 276 route presentations,
Task 29 6,236 fixture and 8,836 full-data assertions, future isolation,
Task 30 malformed-data and shifted timeline rejection with prepared
models preserved. Both LR reports, Task 19 comparison reports, 12 frozen
checkpoints and prediction hash
7bf752568e0c6565a296e6b6a470032706daa627cfc5b43e42f4dfd931301bc7
reproduced. No production defect identified by these scenarios; no
production algorithm was modified. Verification in GitHub Actions, not
a separate local build. Some criteria not found and some selected
episodes overlap. Waypoint routing, upstream pricing, snapshot ETA,
heuristic speed categories, six sensors and historical/manual inputs
remain limitations. These cases do not establish generalizability,
real measured trip-time accuracy or physical route disjointness.
Task 32: compare common eligible held-out origins using measured future
speed targets and an explicitly labeled same-topology routing-cost
proxy, report coverage, regret, ties and unavailable denominators;
do not reuse selected examples as independent accuracy evidence.
Final documentation revision must pass both workflows before integration.
