# Congestion classification (Task 26)

## Motivation and policy
Congestion labels interpret forecast speeds for presentation only. The default
policy is deliberately fixed before evaluation: heavy for 0 < mph < 30,
moderate for 30 <= mph < 50, free-flowing for mph >= 50. Unavailable forecasts
or nonpositive/nonfinite speeds are unavailable, never free-flowing. Both
thresholds are configurable, finite, positive and strictly increasing.
These absolute-speed labels are illustrative heuristics, not validated
traffic-engineering standards or observed congestion ground truth.
Sensor-specific free-flow references could improve interpretation, but
would require training-only reference estimation and separate validation.
No thresholds were fitted or tuned on held-out data.

## API and integration
CongestionPolicy, CongestionLevel, SensorCongestion, CongestionSnapshot,
LegCongestion and ClassifiedRouteSnapshot provide machine-readable results.
classifyForecast preserves the entire raw WindowForecast, including its
availability flag, speed, model reason and timestamps; classification adds
an independent label and reason. classifySnapshot validates metadata using
the existing Task 25 adapter, then classifies original raw predictions
in canonical sensor order, not routing-filtered speeds.
classifyLatest reads the session's current accepted snapshot or returns
nullopt before initialization/reset. Classification is stateless: every
accepted frame is classified afresh, a rejected frame publishes no new
labels, and resetting the source session removes its latest snapshot.
Previously returned value copies remain historical results and are not
implicitly current.

classifyRouteSnapshot validates source/method/horizon/origin/target/frame
sequence, historical-row provenance, canonical sensor IDs and original
speeds against the route snapshot, then attaches labels to best and
alternative legs by the upstream sensor's forecast. It preserves the
complete original route snapshot, including graph-derived leg costs,
waypoint paths, ETA, reasons and direct ETA, without recalculating any
route. A routing speed floor can disable a route while a positive raw
forecast still has a valid congestion label. An unavailable route and
an unavailable sensor classification are independent concepts.
Labels apply to the forecast target, not present-day observations.

## Demonstration
From repository root:
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --parallel 2
    cmake --build build --target setup_full_data
    ./build/congestion_demo

Eight historical NN 15-minute frames and fifteen illustrative manual
persistence 15-minute frames share the full-data prepared model owner.
The manual R1 sequence crosses 29.99, 30, 49.99 and 50 mph, R4 becomes
unavailable and recovers after six valid frames, malformed input leaves
the latest timestamp unchanged, and reset clears the latest results.
Both best and alternative route legs display their upstream label.
Manual speeds are illustrative, not measured traffic.

## Verification protocol
Unit tests cover default/custom thresholds, nextafter boundary neighbors,
invalid policies, missing/nonfinite/nonpositive speeds, raw speed and
metadata preservation, canonical ordering, stale/mismatched route
snapshots, independent routing availability, manual transitions, rejected
input and reset. The full test processes all 34,272 synchronized frames
for each of six model/horizon combinations, compares all six labels per
frame against independent literal conditions, compares per-sensor totals,
and checks the unchanged original route and every leg in the classification
view. All configurations use R2->R6 for route integration. Task 25's
separate full verification preserves both endpoint-pair statistics.
Per-configuration distribution denominator is 205,632 sensor-origins;
per-sensor denominator is 34,272. Available count is heavy+moderate+free.
Unavailable categories use the original reason and rolling window state:
cutoff (ready but learned origin before training cutoff), warming-up,
interrupted/missing history, or other invalid/unavailable forecast.
Transitions count consecutive different labels including unavailable;
representative available-to-available transitions are printed. No measured
future-target comparison or claim of classification accuracy is made.
All twelve checkpoint bytes are compared before/after.

## Actual full-data results

Implementation 4a4bc96edc2d1056696fd903db4d47394346b55c passed [C++ regression](https://github.com/jawad-48/SPL1/actions/runs/47433780768) and [full METR-LA](https://github.com/jawad-48/SPL1/actions/runs/47433780889). No compiler warnings/errors were found. 29 fixture-compatible and seven full-only suites passed across both workflows. All 203 gradient checks, five sets of 332,112 held-out predictions, twelve frozen checkpoint bytes, both original LR reports, comparison reports and prediction SHA-256 were preserved. All 118 original routing diagnostic lines and all Task 25 dynamic routing statistics/sequence/example/oracle lines matched exactly after stripping CI timestamps.

The full classifier processed 205,632 frames across six configurations, checked 1,233,792 sensor classifications, preserved 205,632 route views and labeled 307,090 best/alternative route legs. Every independent label and aggregate comparison passed. Counts and percentages below use 205,632 sensor-origins per configuration, including unavailable forecasts. They are heuristic forecast-label distributions, not real-world congestion prevalence or classification accuracy.

| Method | Horizon (min) | Heavy | Moderate | Free-flowing | Unavailable |
|---|---:|---:|---:|---:|---:|
| P | 15 | 10490 (5.10%) | 37696 (18.33%) | 144979 (70.50%) | 12467 (6.06%) |
| LR | 15 | 2162 (1.05%) | 12606 (6.13%) | 41828 (20.34%) | 149036 (72.48%) |
| NN | 15 | 1963 (0.95%) | 13231 (6.43%) | 41402 (20.13%) | 149036 (72.48%) |
| P | 30 | 10490 (5.10%) | 37696 (18.33%) | 144979 (70.50%) | 12467 (6.06%) |
| LR | 30 | 1487 (0.72%) | 13112 (6.38%) | 41997 (20.42%) | 149036 (72.48%) |
| NN | 30 | 1098 (0.53%) | 14153 (6.88%) | 41345 (20.11%) | 149036 (72.48%) |

Persistence availability is 193,165 per horizon; learned availability is 56,596 per configuration. Each has 30 warmup and 12,437 interrupted/missing unavailable results; learned methods add 136,569 ready-but-before-cutoff results. No other unavailable result was observed. Direct cross-method distribution comparisons should account for unequal temporal coverage; persistence includes the pre-training-cutoff period. Persistence horizons have identical speed predictions by definition.

The per-sensor denominator is 34,272. Each consecutive-label transition count includes changes to/from unavailable; example transitions below use two available forecasts. Actual CI output:

```text
CONGESTION_TRANSITION method=P horizon=15 sensor=716328 row=77 before=free-flowing before_mph=59.875000 after=moderate after_mph=48.250000
CONGESTION_SENSOR method=P horizon=15 sensor=716328 heavy=595 moderate=2217 free=29398 unavailable=2062 transitions=1831
CONGESTION_SENSOR method=P horizon=15 sensor=716331 heavy=2612 moderate=13382 free=16240 unavailable=2038 transitions=3688
CONGESTION_SENSOR method=P horizon=15 sensor=716337 heavy=1306 moderate=2835 free=28121 unavailable=2010 transitions=2194
CONGESTION_SENSOR method=P horizon=15 sensor=717446 heavy=2987 moderate=13725 free=15300 unavailable=2260 transitions=3614
CONGESTION_SENSOR method=P horizon=15 sensor=717456 heavy=1613 moderate=1838 free=28734 unavailable=2087 transitions=1575
CONGESTION_SENSOR method=P horizon=15 sensor=773062 heavy=1377 moderate=3699 free=27186 unavailable=2010 transitions=2202
CONGESTION_STATS method=P horizon=15 total=205632 available=193165 heavy=10490 moderate=37696 free=144979 unavailable=12467 warmup=30 missing=12437 cutoff=0 other=0 transitions=15104 routeable=32234
CONGESTION_TRANSITION method=LR horizon=15 sensor=716337 row=23993 before=free-flowing before_mph=50.984805 after=moderate after_mph=49.325569
CONGESTION_SENSOR method=LR horizon=15 sensor=716328 heavy=65 moderate=990 free=8404 unavailable=24813 transitions=215
CONGESTION_SENSOR method=LR horizon=15 sensor=716331 heavy=740 moderate=4156 free=4568 unavailable=24808 transitions=631
CONGESTION_SENSOR method=LR horizon=15 sensor=716337 heavy=171 moderate=1026 free=8280 unavailable=24795 transitions=364
CONGESTION_SENSOR method=LR horizon=15 sensor=717446 heavy=738 moderate=4225 free=4279 unavailable=25030 transitions=551
CONGESTION_SENSOR method=LR horizon=15 sensor=717456 heavy=322 moderate=704 free=8451 unavailable=24795 transitions=380
CONGESTION_SENSOR method=LR horizon=15 sensor=773062 heavy=126 moderate=1505 free=7846 unavailable=24795 transitions=312
CONGESTION_STATS method=LR horizon=15 total=205632 available=56596 heavy=2162 moderate=12606 free=41828 unavailable=149036 warmup=30 missing=12437 cutoff=136569 other=0 transitions=2453 routeable=9464
CONGESTION_TRANSITION method=NN horizon=15 sensor=716337 row=23991 before=free-flowing before_mph=50.939617 after=moderate after_mph=48.701443
CONGESTION_SENSOR method=NN horizon=15 sensor=716328 heavy=81 moderate=984 free=8394 unavailable=24813 transitions=245
CONGESTION_SENSOR method=NN horizon=15 sensor=716331 heavy=591 moderate=4582 free=4291 unavailable=24808 transitions=604
CONGESTION_SENSOR method=NN horizon=15 sensor=716337 heavy=212 moderate=1022 free=8243 unavailable=24795 transitions=388
CONGESTION_SENSOR method=NN horizon=15 sensor=717446 heavy=570 moderate=4497 free=4175 unavailable=25030 transitions=508
CONGESTION_SENSOR method=NN horizon=15 sensor=717456 heavy=402 moderate=630 free=8445 unavailable=24795 transitions=400
CONGESTION_SENSOR method=NN horizon=15 sensor=773062 heavy=107 moderate=1516 free=7854 unavailable=24795 transitions=321
CONGESTION_STATS method=NN horizon=15 total=205632 available=56596 heavy=1963 moderate=13231 free=41402 unavailable=149036 warmup=30 missing=12437 cutoff=136569 other=0 transitions=2466 routeable=9464
CONGESTION_TRANSITION method=P horizon=30 sensor=716328 row=77 before=free-flowing before_mph=59.875000 after=moderate after_mph=48.250000
CONGESTION_SENSOR method=P horizon=30 sensor=716328 heavy=595 moderate=2217 free=29398 unavailable=2062 transitions=1831
CONGESTION_SENSOR method=P horizon=30 sensor=716331 heavy=2612 moderate=13382 free=16240 unavailable=2038 transitions=3688
CONGESTION_SENSOR method=P horizon=30 sensor=716337 heavy=1306 moderate=2835 free=28121 unavailable=2010 transitions=2194
CONGESTION_SENSOR method=P horizon=30 sensor=717446 heavy=2987 moderate=13725 free=15300 unavailable=2260 transitions=3614
CONGESTION_SENSOR method=P horizon=30 sensor=717456 heavy=1613 moderate=1838 free=28734 unavailable=2087 transitions=1575
CONGESTION_SENSOR method=P horizon=30 sensor=773062 heavy=1377 moderate=3699 free=27186 unavailable=2010 transitions=2202
CONGESTION_STATS method=P horizon=30 total=205632 available=193165 heavy=10490 moderate=37696 free=144979 unavailable=12467 warmup=30 missing=12437 cutoff=0 other=0 transitions=15104 routeable=32234
CONGESTION_TRANSITION method=LR horizon=30 sensor=716337 row=23994 before=free-flowing before_mph=50.405729 after=moderate after_mph=49.981323
CONGESTION_SENSOR method=LR horizon=30 sensor=716328 heavy=22 moderate=993 free=8444 unavailable=24813 transitions=213
CONGESTION_SENSOR method=LR horizon=30 sensor=716331 heavy=622 moderate=4280 free=4562 unavailable=24808 transitions=577
CONGESTION_SENSOR method=LR horizon=30 sensor=716337 heavy=49 moderate=1085 free=8343 unavailable=24795 transitions=320
CONGESTION_SENSOR method=LR horizon=30 sensor=717446 heavy=631 moderate=4333 free=4278 unavailable=25030 transitions=469
CONGESTION_SENSOR method=LR horizon=30 sensor=717456 heavy=115 moderate=856 free=8506 unavailable=24795 transitions=324
CONGESTION_SENSOR method=LR horizon=30 sensor=773062 heavy=48 moderate=1565 free=7864 unavailable=24795 transitions=219
CONGESTION_STATS method=LR horizon=30 total=205632 available=56596 heavy=1487 moderate=13112 free=41997 unavailable=149036 warmup=30 missing=12437 cutoff=136569 other=0 transitions=2122 routeable=9464
CONGESTION_TRANSITION method=NN horizon=30 sensor=716337 row=23991 before=free-flowing before_mph=50.282085 after=moderate after_mph=48.364248
CONGESTION_SENSOR method=NN horizon=30 sensor=716328 heavy=28 moderate=980 free=8451 unavailable=24813 transitions=253
CONGESTION_SENSOR method=NN horizon=30 sensor=716331 heavy=262 moderate=5007 free=4195 unavailable=24808 transitions=474
CONGESTION_SENSOR method=NN horizon=30 sensor=716337 heavy=104 moderate=1105 free=8268 unavailable=24795 transitions=388
CONGESTION_SENSOR method=NN horizon=30 sensor=717446 heavy=384 moderate=4726 free=4132 unavailable=25030 transitions=439
CONGESTION_SENSOR method=NN horizon=30 sensor=717456 heavy=274 moderate=726 free=8477 unavailable=24795 transitions=369
CONGESTION_SENSOR method=NN horizon=30 sensor=773062 heavy=46 moderate=1609 free=7822 unavailable=24795 transitions=279
CONGESTION_STATS method=NN horizon=30 total=205632 available=56596 heavy=1098 moderate=14153 free=41345 unavailable=149036 warmup=30 missing=12437 cutoff=136569 other=0 transitions=2202 routeable=9464
CONGESTION_EQUIVALENCE frames=205632 classifications=1233792 route_views=205632 leg_labels=307090 checkpoints_unchanged=12
CONGESTION_BOUNDARY speed=29.9900 label=heavy
CONGESTION_BOUNDARY speed=30.0000 label=moderate
CONGESTION_BOUNDARY speed=49.9900 label=moderate
CONGESTION_BOUNDARY speed=50.0000 label=free-flowing
CONGESTION_REJECT unchanged_frame=9
CONGESTION_DEMO_COMPLETE historical=8 manual=15 recovered=true reset=true
CONGESTION_DEMO_COMPLETE historical=8 manual=15 recovered=true reset=true
```

The demo verified exact boundary labels, rejected malformed manual input with frame count unchanged at nine, recovered the missing sensor and reset both session and router. The demo is illustrative, and verification was performed in GitHub Actions rather than a separate local build.


## Complexity and limitations
One speed classification is O(1). Canonical snapshot validation and
ordering is O(S^2) for S=6 sensors; labeling L route legs is O(S*L).
The view copies only the current forecast metadata and route/leg results;
storage is O(S+L). No model training, data loading or Dijkstra is performed
by classification. The static distance table contains directed shortest
road distances, not physical adjacent road segments. A point speed label
does not establish congestion on a whole physical leg; ETA is still a
snapshot estimate. No actual live traffic, final mode selection, final CLI
or GUI is implemented here.
