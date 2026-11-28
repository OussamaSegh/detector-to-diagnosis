# MiniDAQ 1.0 acceptance specification, version 3: NOT ACCEPTED

Candidate commit `3f2a9c41d7e0`; evidence from `OUT`.

| Criterion | Requirements | Target | Found | Verdict |
|---|---|---|---|---|
| ACC-01: Throughput | SRS-PERF-020 | median at least 20 M singles/s | median 34.1 M singles/s | PASS |
| ACC-04: End-to-end latency | SRS-PERF-022 | p99 at most 10 ms in 99% of 600 intervals | 592 of 600 intervals, highest 26.08 ms | FAIL |
| ACC-07: The system test plan | SRS-SYS-001 | every test case passed, none skipped | no report | MISSING |
| ACC-08: Every part of the release checks | (process) | all five parts pass on the commit of part 1 | parts passed: 1, 2, 3, 4, 5 | PASS |
