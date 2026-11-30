# Task 01–10 follow-up audit

Reviewed main 6cc48a016968cb15eab95bcaa8da5a8bd2649621 and full-data-defaults ba440293f69974715b857079112b97c7165a6ec7 against docs/technical_audit.md. Original tasks 01–10 are implemented, with actual full-data results and 13 suites passing. Full-data-defaults experiment 46521300365 passed; sample CI 46521300229 failed only because a diagnostic omitted explicit fixture paths. Corrected this command. No claim of calendar delay: no dated per-task schedule in the audited roadmap.

## Readability decisions

- Keep C++17 and existing algorithms. No external ML libraries.
- Extract held-out prediction eligibility into predictHeldOut; the main baseline function reads as train, predict, score.
- Simplify SpeedForecaster prediction control flow, isolate the existing missing-window case with an early continue, correct indentation and move finished models.
- Expand nested one-line LR loops and explain variables. Avoid int overflow at maximum epoch count without changing normal iteration or arithmetic order.
- Simplify Graph implementation namespace usage and path reconstruction; retain Dijkstra's priority queue, tie behavior and validation.
- Preserve the specialized HDF5 reader as infrastructure, not a model algorithm. Do not rewrite binary parsing for cosmetic reasons.
- README demo uses full-data setup and default application paths.

## Remaining gaps and priority

1. Finish full-data defaults and verify both CI workflows. Full data is downloaded with a pinned checksum and prepared locally; offline distribution and Windows remain unverified.
2. Investigate route diversity across all 119 days (Task 09 examined only two days), missing origins and invalid predictions. Current complete pairwise-distance graph is not physical adjacency. Evaluate verified segment topology before selecting more sensors, and rebaseline if selection changes. No forced diversity. Treat this as a corrective 10B gate before committing to neural model integration.
3. Task 11 shared numeric helpers, Task 12–19 MLP and fair evaluation; validation tuning needs an explicit common test-origin boundary policy. Keep existing full-data baseline reports as references.
4. Task 20–29 window inference, simulated/manual feed, continuous session, congestion labels and modular CLI. Current CLI about 396 lines mixes parsing, orchestration and output; split when session contract is established, not with a disruptive rewrite now. Invalid model output currently aborts a snapshot; isolate per-sensor failures with explicit tests in streaming work. firstRows assumes valid input dimensions; validate before slicing in future hardening.
5. Task 30–35 GUI and packaging pending supervisor approval, Windows verification and actual measurements.

Full data identity verified exactly for 119232 overlapping speeds after legacy +6-hour timestamp offset. Six-sensor full training missing rates exceed the old sample 1% rule; retain for current baseline only, reassess on training data for topology changes. Full-data results are not live traffic. Do not claim completion of NN, manual stream or GUI. No runtime or peak memory benchmark. Task count 10/35 is not effort-weighted; remaining integration work is substantial.
