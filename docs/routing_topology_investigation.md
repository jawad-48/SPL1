# Routing topology investigation

The DCRNN source repository (https://github.com/liyaguang/DCRNN) describes precomputed road-network distances; the original distance table is not a road-segment adjacency list. The benchmark is described in Li et al., ICLR 2018 (https://arxiv.org/abs/1707.01926). Our six selected sensors form a complete directed waypoint graph, not verified physical alternate roads. Keep the graph unchanged pending directed segment geometry, sensor-to-segment mapping, turn restrictions and segment travel times. The nearly equal R2-R6 and R2-R1-R6 distances suggest possible overlap, not proof of overlap. Upstream speed weighting can change costs merely by subdividing an otherwise similar corridor. ETA is a predicted snapshot, not observed journey savings.

The sample-based selection favors low missing rate, all 30 available distances <= 8000 m and spread >= 3000 m. Full-data quality remains unverified. The full-data preparation command now writes to ignored data/full/processed, and validation uses the matching directory. The HDF5 reader is specialized; the private full file is not present in CI. Run prepare_data --h5-info before preparation. Raw speeds alone occupy roughly 57 MB for 34272 x 207 doubles; actual peak memory and runtime are not benchmarked.

Run route_diagnostics from the repository root. It trains once, evaluates all held-out origins with target rows in the sample, and compares each Dijkstra result against independent exhaustive simple-path enumeration. Actual results from successful Linux CI run 46490740037 (https://github.com/jawad-48/SPL1/actions/runs/46490740037): 171 eligible origins, 5130 ordered-pair comparisons, all successful and all matching exhaustive minimum costs. All 13 CTest suites passed.

## Observed route frequencies

Direct routes: 3742/5130. R1 intermediate: 899/5130 (20 eligible ordered pairs exclude R1 endpoints, so 899/3420 among those pairs). 15 of 30 pairs have only one recommended path. R2->R6 uses R1 166/171 times and direct 5/171 times; mean model-predicted saving relative to direct is 0.6911 minutes. R2->R3, R2->R4 and R2->R5 also use R1 166 times each. The results confirm a strong source/corridor effect under upstream speed weighting, not a Dijkstra failure. No actual road overlap or observed journey savings are established. Retain the waypoint approximation; do not force variety.

## Actual executable output

```text
ROUTE DIAGNOSTICS
origins=171 exhaustive_checks=5130
pair,successful,unavailable,unique,direct,via_R1,comparisons,mean_predicted_saving_min
R1->R2,171,0,1,171,0,171,-0.0000
  R1-R2,171
R1->R3,171,0,1,171,0,171,-0.0000
  R1-R3,171
R1->R4,171,0,1,171,0,171,-0.0000
  R1-R4,171
R1->R5,171,0,2,53,0,171,0.0375
  R1-R3-R5,118
  R1-R5,53
R1->R6,171,0,1,171,0,171,-0.0000
  R1-R6,171
R2->R1,171,0,1,171,0,171,-0.0000
  R2-R1,171
R2->R3,171,0,2,5,166,171,1.4640
  R2-R1-R3,166
  R2-R3,5
R2->R4,171,0,2,5,166,171,1.4380
  R2-R1-R4,166
  R2-R4,5
R2->R5,171,0,4,3,166,171,1.8232
  R2-R1-R3-R5,115
  R2-R1-R5,51
  R2-R3-R5,2
  R2-R5,3
R2->R6,171,0,2,5,166,171,0.6911
  R2-R1-R6,166
  R2-R6,5
R3->R1,171,0,4,152,0,171,0.0096
  R3-R1,152
  R3-R2-R1,3
  R3-R4-R1,12
  R3-R4-R2-R1,4
R3->R2,171,0,2,155,0,171,0.0026
  R3-R2,155
  R3-R4-R2,16
R3->R4,171,0,1,171,0,171,-0.0000
  R3-R4,171
R3->R5,171,0,1,171,0,171,-0.0000
  R3-R5,171
R3->R6,171,0,8,109,46,171,0.0871
  R3-R1-R6,30
  R3-R2-R1-R6,2
  R3-R2-R6,1
  R3-R4-R1-R6,12
  R3-R4-R2-R1-R6,2
  R3-R4-R2-R6,2
  R3-R5-R6,13
  R3-R6,109
R4->R1,171,0,2,116,0,171,0.0165
  R4-R1,116
  R4-R2-R1,55
R4->R2,171,0,1,171,0,171,-0.0000
  R4-R2,171
R4->R3,171,0,1,171,0,171,-0.0000
  R4-R3,171
R4->R5,171,0,2,16,0,171,0.3085
  R4-R3-R5,155
  R4-R5,16
R4->R6,171,0,4,5,163,171,0.6544
  R4-R1-R6,111
  R4-R2-R1-R6,52
  R4-R2-R6,3
  R4-R6,5
R5->R1,171,0,3,158,0,171,0.0251
  R5-R1,158
  R5-R4-R1,10
  R5-R4-R2-R1,3
R5->R2,171,0,2,158,0,171,0.0069
  R5-R2,158
  R5-R4-R2,13
R5->R3,171,0,1,171,0,171,-0.0000
  R5-R3,171
R5->R4,171,0,1,171,0,171,-0.0000
  R5-R4,171
R5->R6,171,0,4,145,26,171,0.1370
  R5-R1-R6,13
  R5-R4-R1-R6,10
  R5-R4-R2-R1-R6,3
  R5-R6,145
R6->R1,171,0,1,171,0,171,-0.0000
  R6-R1,171
R6->R2,171,0,1,171,0,171,-0.0000
  R6-R2,171
R6->R3,171,0,1,171,0,171,-0.0000
  R6-R3,171
R6->R4,171,0,1,171,0,171,-0.0000
  R6-R4,171
R6->R5,171,0,2,92,0,171,0.1314
  R6-R3-R5,79
  R6-R5,92
END ROUTE DIAGNOSTICS
```
