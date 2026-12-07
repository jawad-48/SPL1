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

Pending final implementation CI results.
