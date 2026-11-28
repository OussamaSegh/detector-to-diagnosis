# Chapter 44: the run-records tool server on this repository

`measure.sh`, run from the repository's root, calls `tools/run_records_server.py` with `--call`
(the same functions an agent reaches over JSON-RPC) and writes `run-records.txt`:

- `list_runs`: the run records kept under `measurements/` and the releases whose folders hold them;
- `run_integrity` for every run: the recorded verdict against the one recomputed from the
  record's loss counters, `agree` or `DISAGREE`;
- `runs_affected_by MDQ-PR-064`: the runs recorded by the releases the report lists in
  `affects`, and the number of runs whose release no folder states.

Chapter 44 quotes the file: 28 run records, 24 in a release folder, 11 releases; all 28 verdicts
agree with their counters; MDQ-PR-064 affects eight releases, 0.8.0 to 2.0.1, which recorded 18 of
the runs, and four runs (Chapter 33's) have no release. The join is by folder: a run belongs to the
release whose `measurements/release-X.Y.Z/` folder holds it; whether the defect touched a given
run is a person's judgment.
