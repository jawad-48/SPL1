# Full dataset routing evaluation

Verified full-data experiment 46667209120 and regression 46667209161 at 12761af66ba526077113dbcac95e4f49e3a2d41d. Full 119-day METR-LA source and chronological training partition retained. All 308400 Dijkstra comparisons agreed with independent exhaustive enumeration. 10280 eligible origins, 282905 successful and 25495 unavailable ordered recommendations. 204447 direct and 49756 via R1 among successful recommendations (72.27% and 17.59%); 11/30 pairs had only one successful path sequence. R2->R6: 8715/9461 through R1, 746 direct, mean predicted saving 0.4186 min. No actual journey savings measured.

## Connectivity and selection

DCRNN (https://github.com/liyaguang/DCRNN) uses precomputed directed road-network distances, not verified adjacent segments. Fifteen of 30 current pairs admit a two-leg distance decomposition within one metre, including R2->R6 (3319.3 versus 3319.1 m). This suggests overlap or redundant representation but does not prove identical geometry. Upstream speed pricing can reward subdivision. Current public road maps would require historical direction, geometry and sensor matching before use; these have not been verified. Do not delete edges solely to force route changes.

Training-only audit: 23990 rows, 207 sensors, zero at <=1% missing, 114 at <=6%, 181 at <=10%; 46 candidates within 5 km of the existing geographic center. The thresholds and radius are exploratory, not a final optimized selection. No verified wider physical network established. Keep six sensors and the existing forecasting baseline rather than invent adjacency.

## Production correction

Show the optimal waypoint sequence and the second-best distinct sequence (when available) using the same forecast and costs. Exclude each edge of the best simple path in turn, rerun Dijkstra and retain the cheapest reachable candidate. Every distinct simple source-destination path omits at least one edge of the best path; positive edge costs permit a simple optimum. This does not guarantee disjoint physical roads. No weights or optimal routes are changed, so before/after best-route frequency is expected unchanged, not a claim of improved route diversity. Synthetic diamond tests verify speed changes and alternate route availability. Actual physical routing redesign remains a limitation, not completed. Full dataset forecasting reports remain unchanged.

## Reproduce

From repository root, configure/build CMake, run cmake --build build --target setup_full_data, then build/sensor_topology_audit and build/route_diagnostics. Run build/routing --from r2 --to r6 --row 34271 to inspect best and alternate waypoint sequences. CTest regression fixtures remain two days; application defaults use full data.

## Actual full routing output

```text
ROUTE DIAGNOSTICS
origins=10280 exhaustive_checks=308400
pair,successful,unavailable,unique,direct,via_R1,comparisons,mean_predicted_saving_min
R1->R2,9456,824,1,9456,0,9456,-0.0000
  R1-R2,9456
R1->R3,9456,824,2,9449,0,9456,0.0003
  R1-R3,9449
  R1-R6-R3,7
R1->R4,9456,824,2,9451,0,9456,0.0001
  R1-R4,9451
  R1-R6-R4,5
R1->R5,9456,824,3,6108,0,9456,0.0338
  R1-R3-R5,3337
  R1-R5,6108
  R1-R6-R5,11
R1->R6,9456,824,1,9456,0,9456,-0.0000
  R1-R6,9456
R2->R1,9461,819,1,9461,0,9461,-0.0000
  R2-R1,9461
R2->R3,9461,819,3,750,8711,9461,0.8869
  R2-R1-R3,8704
  R2-R1-R6-R3,7
  R2-R3,750
R2->R4,9461,819,3,750,8711,9461,0.8710
  R2-R1-R4,8706
  R2-R1-R6-R4,5
  R2-R4,750
R2->R5,9461,819,5,718,8712,9461,1.1156
  R2-R1-R3-R5,3274
  R2-R1-R5,5427
  R2-R1-R6-R5,11
  R2-R3-R5,31
  R2-R5,718
R2->R6,9461,819,2,746,8715,9461,0.4186
  R2-R1-R6,8715
  R2-R6,746
R3->R1,9474,806,7,5383,0,9474,0.0367
  R3-R1,5383
  R3-R2-R1,236
  R3-R4-R1,1426
  R3-R4-R2-R1,2212
  R3-R5-R1,214
  R3-R5-R4-R1,1
  R3-R5-R4-R2-R1,2
R3->R2,9474,806,4,5674,0,9474,0.0135
  R3-R2,5674
  R3-R4-R2,3649
  R3-R5-R2,148
  R3-R5-R4-R2,3
R3->R4,9474,806,2,9353,0,9474,0.0058
  R3-R4,9353
  R3-R5-R4,121
R3->R5,9474,806,1,9474,0,9474,-0.0000
  R3-R5,9474
R3->R6,9474,806,12,3256,4964,9474,0.1590
  R3-R1-R6,1935
  R3-R2-R1-R6,206
  R3-R2-R6,29
  R3-R4-R1-R6,1144
  R3-R4-R2-R1-R6,1659
  R3-R4-R2-R6,553
  R3-R4-R6,281
  R3-R5-R1-R6,17
  R3-R5-R4-R1-R6,1
  R3-R5-R4-R2-R1-R6,2
  R3-R5-R6,391
  R3-R6,3256
R4->R1,9242,1038,2,3974,0,9242,0.0226
  R4-R1,3974
  R4-R2-R1,5268
R4->R2,9242,1038,1,9242,0,9242,-0.0000
  R4-R2,9242
R4->R3,9242,1038,2,9235,7,9242,0.0003
  R4-R2-R1-R3,7
  R4-R3,9235
R4->R5,9242,1038,4,3719,7,9242,0.2061
  R4-R2-R1-R3-R5,1
  R4-R2-R1-R5,6
  R4-R3-R5,5516
  R4-R5,3719
R4->R6,9242,1038,4,298,8348,9242,0.4634
  R4-R1-R6,3675
  R4-R2-R1-R6,4673
  R4-R2-R6,596
  R4-R6,298
R5->R1,9474,806,4,8462,0,9474,0.0162
  R5-R1,8462
  R5-R2-R1,220
  R5-R4-R1,365
  R5-R4-R2-R1,427
R5->R2,9474,806,2,8680,0,9474,0.0040
  R5-R2,8680
  R5-R4-R2,794
R5->R3,9474,806,1,9474,0,9474,-0.0000
  R5-R3,9474
R5->R4,9474,806,1,9474,0,9474,-0.0000
  R5-R4,9474
R5->R6,9474,806,8,7663,1581,9474,0.0998
  R5-R1-R6,799
  R5-R2-R1-R6,162
  R5-R2-R6,58
  R5-R4-R1-R6,297
  R5-R4-R2-R1-R6,323
  R5-R4-R2-R6,104
  R5-R4-R6,68
  R5-R6,7663
R6->R1,9474,806,1,9474,0,9474,-0.0000
  R6-R1,9474
R6->R2,9474,806,1,9474,0,9474,-0.0000
  R6-R2,9474
R6->R3,9474,806,1,9474,0,9474,-0.0000
  R6-R3,9474
R6->R4,9474,806,1,9474,0,9474,-0.0000
  R6-R4,9474
R6->R5,9474,806,2,6845,0,9474,0.0594
  R6-R3-R5,2629
  R6-R5,6845
END ROUTE DIAGNOSTICS
```

## Actual training-only sensor audit

```text
SENSOR TOPOLOGY AUDIT
training_rows=23990 total_sensors=207 missing_le_1pct=0 missing_le_6pct=114 missing_le_10pct=181
local_candidate,training_missing_pct,latitude,longitude,km_from_center
717447,5.4773,34.07248,-118.26772,0.3610
717446,5.6690,34.07142,-118.26572,0.1637
717445,5.4773,34.06913,-118.25932,0.5469
773062,5.4815,34.05368,-118.23369,3.4213
716339,5.5607,34.07821,-118.28795,2.2883
716331,5.6524,34.07006,-118.26246,0.2486
771667,5.4815,34.07314,-118.23388,2.9019
716337,5.4689,34.07732,-118.28186,1.7393
716941,7.6115,34.05767,-118.21435,4.8775
773012,5.7399,34.08390,-118.22086,4.3625
773013,7.6240,34.08374,-118.22076,4.3648
716328,5.7482,34.06664,-118.25397,1.0971
718045,9.0204,34.06712,-118.23973,2.3644
760650,8.9746,34.07505,-118.23256,3.0543
716956,6.6653,34.10658,-118.25544,4.1625
716955,8.9412,34.09579,-118.24427,3.4513
765164,5.4815,34.07898,-118.28911,2.4207
773023,5.4481,34.05773,-118.24348,2.4200
773024,5.4606,34.05759,-118.24357,2.4220
718371,7.8408,34.09017,-118.23849,3.3247
716942,7.6115,34.05930,-118.21451,4.8153
716953,8.9287,34.09458,-118.24279,3.4208
716951,7.0696,34.08581,-118.23182,3.5372
767509,5.5607,34.11059,-118.24819,4.7741
765182,5.7149,34.06491,-118.25126,1.4008
772513,5.7274,34.06871,-118.23661,2.6337
716958,7.7366,34.11167,-118.26501,4.6311
764853,5.4856,34.06461,-118.25102,1.4347
717465,5.5023,34.09373,-118.30907,4.8281
717466,5.4606,34.09359,-118.30918,4.8281
717461,5.4564,34.08558,-118.30174,3.7878
717460,5.4523,34.08571,-118.30161,3.7837
717463,5.4481,34.09004,-118.30590,4.3633
717462,5.5273,34.08993,-118.30607,4.3705
716943,7.6282,34.05987,-118.21492,4.7633
772669,8.1784,34.07828,-118.22834,3.5135
716949,7.5782,34.08406,-118.22974,3.6166
767495,9.0246,34.10377,-118.24992,4.0066
767494,5.5523,34.10377,-118.24962,4.0163
717458,5.4773,34.08265,-118.29755,3.2976
717459,5.4564,34.08294,-118.29729,3.2899
717450,5.9817,34.07488,-118.27362,0.9482
717452,5.4773,34.07502,-118.27356,0.9527
717453,5.5940,34.07696,-118.28093,1.6449
717456,5.8233,34.08102,-118.29325,2.8620
771673,5.5481,34.07787,-118.22871,3.4689
local_candidates=46
current_pair,possible_intermediate,direct_m,via_m
716328->717456,716337,6319.5000,6319.5000
716331->716337,716328,6054.2000,6054.1000
716331->717446,716328,5962.1000,5962.0000
716331->717456,716328,7194.2000,7194.0000
716331->717456,716337,7194.2000,7194.1000
716331->773062,716328,3319.3000,3319.1000
716337->716328,716331,5082.2000,5082.2000
716337->716328,717446,5082.2000,5082.1000
716337->716331,717446,4207.7000,4207.6000
716337->773062,716328,7527.1000,7526.8000
716337->773062,716331,7527.1000,7527.0000
716337->773062,717446,7527.1000,7527.0000
717446->716328,716331,1211.0000,1211.0000
717446->717456,716337,3855.9000,3855.8000
717446->773062,716328,3655.9000,3655.6000
717446->773062,716331,3655.9000,3655.8000
717456->716328,716331,5191.9000,5191.9000
717456->716328,717446,5191.9000,5191.8000
717456->716331,717446,4317.4000,4317.3000
717456->773062,716328,7636.8000,7636.5000
717456->773062,716331,7636.8000,7636.7000
717456->773062,717446,7636.8000,7636.7000
773062->717456,716337,7819.8000,7819.7000
current_pairs=30 approximately_additive_pairs=15
END SENSOR TOPOLOGY AUDIT
```
