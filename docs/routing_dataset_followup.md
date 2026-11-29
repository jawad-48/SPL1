# Routing and dataset follow-up

Observed user report: R2 to R6 frequently selects either direct or via R1.

The committed distance table has R2->R6 = 3319.3 m, R2->R1 = 874.5 m, R1->R6 = 2444.6 m. The two-hop total is 3319.1 m. With upstream forecast speed as edge speed, higher R1 speed strongly favors the two-hop route. These are pairwise shortest road distances, not verified adjacent road segments. Correct Dijkstra can exhibit this behavior. Do not force route diversity.

Before model integration, quantify route frequencies over held-out origins and all 30 ordered pairs; compare against brute-force costs; investigate sensor selection, overlapping paths, speed variation and edge topology. If needed use verified directed road-segment topology or clearly label the existing graph a waypoint approximation. Keep existing graph tests.

The committed quality report covers only two days: 576 rows, 207 sensors, six selected sensors with 0.35% missing each, all filled, and regular 300-second intervals. It does not establish full-data quality. Check the full METR-LA data and sensor selection on training data before deciding whether a replacement dataset is justified. Avoid choosing sensors to manufacture favorable routing outcomes.

Coding style: prefer short named functions and straightforward loops; using namespace std is acceptable in implementation .cpp files when it does not cause ambiguity. Avoid namespace imports in headers. No mechanical project-wide rewrite. Retain tests and measure performance before claiming optimization.
