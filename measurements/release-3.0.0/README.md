# Release 3.0.0 measurements

The evidence of the release record (`docs/regulatory/releases/3.0.0.md`). Each text file starts
with the time, the commit and the command, except the JSON files, whose `context` has the time.

`tools/release_checks.sh OUT 600 resume` ran the five parts, in order, on the clean commit
`48ee09d` in one worktree, in a container of Ubuntu 26.04 (the platform of CR-0043);
`commit.txt` and `commit-part-2.txt` to `commit-part-5.txt` name it. Every part passed at its
first verdict. Part 2 started twice, because the machine restarted while it ran, before its
verdict (not a failure under SDP section 8, MDQ-PR-077). The acceptance criteria all passed,
ACC-04 among them.

- Part 1: `run_all.txt`, `product.txt`, `static-analysis.txt`, `starters.txt`.
- Part 2: `stress-tsan.txt`, `properties-wide.txt`, `coverage.txt` with `coverage/`,
  `coverage-exercise.txt`, `perf-pipeline.txt`, `perf-writer.txt`.
- Part 3: `perf-suite.txt`, `perf-ab/` and `perf-gate.txt` (against book-v2.3.0, interleaved),
  `perf-trend.txt`, `system-tests.txt`, `system-test-report.md` and `.log`, `e2e.txt` with
  `e2e/`.
- Part 4: `fuzz/`, nine targets of 600 s each.
- Part 5: `soak-ab.txt` and `soak-ab/` (the blocks `base-1` to `base-5` of book-v2.3.0's
  programs and `head-1` to `head-5` of the candidate's, each side merged in `base/` and `head/`),
  `soak.txt` (the candidate's soak, ACC-03 and ACC-04) and `soak-compare.txt` (ACC-10).

`release-checks.txt` is the script's list of checks. `acceptance.md` is `tools/acceptance.py`
run on this directory with `--commit 48ee09dff034`.

The paths of the machine that wrote the evidence are removed by `tools/evidence_paths.py fix`
(CAPA-0008): a home directory reads `~` and the session's scratch directory `$SCRATCH`.

Added by hand:

- `repro/repro.txt`: `tools/repro_check.sh` on 48ee09d: two builds of the shipped programs in
  two checkouts, identical archives. The archive carries the candidate's version, 3.0.0-dev.
- `lock-audit.json`: `tools/lock_audit.py analysis/requirements.lock --json`, 2026-12-04.
- `coverage-review.md`: the review of the class B lines changed since 2.3.0, and the tests added
  after the checks; `coverage-after-review.txt`, the coverage report of the commit with those
  tests.
- `ci-run.txt`: the GitHub Actions runs of the candidate.
