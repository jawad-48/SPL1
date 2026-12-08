# Routing model comparison — Task 32

## Predeclared protocol (before new evaluation)
Task 31 base 9b216385a99760b34d3a1eefb5c439739014815e; final regression
47921242873 and full 47921242955 passed. C++17 only, no GUI or model tuning.
Preserve Task 19 speed metrics and frozen checkpoints. This new experiment
tests route decisions under a measured-target-speed proxy, not actual trips.

For each horizon (3 or 6 five-minute steps), candidate origins run from
29130 through 34271-horizon inclusive. All targets belong to test partition.
Disjoint exclusions, in order: any incomplete/invalid six-sensor history,
any target not measured finite positive, any of three models without all six
finite positive predictions. Also count each model's all-six availability
among ALL candidate origins, and among complete-input measured-target
origins, even if another model fails. Report both denominators. Common
route cohort is the intersection; report omissions, no silent clipping.
Use shared partitioner as independent cross-check of history/target eligibility.
For each origin, predict from six past readings first, with frozen models;
only then inspect target measurements for eligibility/reference scoring.
Prepare one owner and load one distance table. No model sees future speeds.
All 30 ordered distinct endpoint pairs are scored at every retained origin.
The strict cohort excludes partial sensor coverage even if a particular
route could be evaluated; conclusions conditional on complete cases.

Reference graph uses actual measured speeds at target, same 30 directed
distances, upstream pricing metres/(mph*26.8224), positive finite costs.
Reference-optimal route from existing Dijkstra, predicted routes from
existing planner, alternative from existing alternate planner. Reprice
the selected paths using reference graph legs, not model forecasts.
No actual road geometry, trajectory, journey time or actual congestion
ground truth. No changing routing behavior. Direct route repriced using
same reference. Reference-optimal route diversity counts distinct sequences
per pair, with deterministic Dijkstra tie representative.

Metrics: exact sequence agreement; cost-optimal within tolerance
1e-10*max(1,abs(reference cost)) minutes; regret=max(0,repriced-optimal)
with tiny tolerance-level residuals normalized to zero; relative regret
100*regret/optimal; mean, median, RMSE, nearest-rank p95, max in minutes
(and mean seconds). ETA error = predicted ETA - selected repriced cost,
MAE/RMSE/bias. Direct comparison selected reference cost vs direct
reference cost with same tolerance, improve/tie/worse; alternative
availability and mean alternative reference cost/regret. A practical
descriptive threshold of regret > 1 second reported separately from
floating-point ties. Report pooled, per ordered pair, and by measured
target SOURCE speed: heavy <30, moderate [30,50), free >=50 mph.
Speed MAE/RMSE/bias on the common six-sensor cohort, pooled and per
sensor; optional class agreement uses these same illustrative bands.
Paired regret comparison P/LR, P/NN, LR/NN: first-model win/tie/loss
against second using 1e-10*max(1,abs(cost optimal)) tolerance,
mean first minus second regret. No significance claims: correlated
overlapping windows and 30 pairs per timestamp. No bootstrap in this
scope. Examples first retained origin for each horizon and pair
R2->R6, R2->R3, R1->R4, plus first strictly different regret between
LR and NN for each horizon (not cherry-picked minimum/maximum).
All rows in full artifact, summary CSV files deterministic and precise.

Independent exhaustive simple-path oracle for all 30 pairs at first/last
retained origin and every retained origin with row divisible by 997;
check reference and three predicted fastest and second costs. Unit cases
verify known wrong-under-reference path, equal-cost distinct paths,
zero/positive regret, metrics, eligibility, paired counts and timestamps.
Existing future-isolation tests remain; evaluation code passes only past
window into model. No additional live/API or GUI features.
Final model recommendation is engineering interpretation of retrospective
results, not a new independently tested selection policy.

## Execution evidence
Pending.
