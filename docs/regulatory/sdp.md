# MiniDAQ software development plan

Version 26 (MiniDAQ 3.0.0-dev). Status: approved for release 3.0.0, 2026-11-30, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-11-30 at 07:00 UTC; written for CR-0043. Version 25 was approved for release 2.3.0, 2026-11-26, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-11-26 at 07:33 UTC. Version 24 was written by the review of 2.2.0 and not released. Version 23 was approved for release 2.2.0, 2026-11-24, given by the author (software lead) in writing on 2026-11-24 at 08:25 UTC. Version 22 was approved for release 2.1.0, 2026-11-23, given by the author (software lead) in writing on 2026-11-23 at 00:25 UTC. Version 21 was approved for release 2.0.1, 2026-11-16, given by the author (software lead) in writing on 2026-11-16 at 23:53 UTC.

This plan says how MiniDAQ is developed, verified, released and maintained. It covers the
topics that IEC 62304 expects a software development plan to address, for a teaching
project; it is not a document of any manufacturer's quality management system and does not
reproduce the standard. In a real organization most of this plan points to the quality
system's procedures (document control, change control, training, supplier control) instead
of restating them; MiniDAQ has no quality system, so the plan says what it does itself and
marks what a real one would add.

## 1. Scope and safety class

- **Software system:** MiniDAQ, the acquisition software in this repository: the libraries
  `minidaq_core` and `minidaq_control`, the server `minidaq_server` and the client
  `minidaq_ctl`. Its intended use, and why it is not a medical device, are in
  [intended-use.md](intended-use.md).
- **Safety class:** B, from the classification of its software items in the
  [architecture description](../architecture/architecture.md#4-software-items-and-layers).
  The class decides which activities of this plan apply; section 9 lists what would be added
  for class C.
- **Not in scope:** the development and verification tools in `minidaq/apps/` that are not
  shipped (`minidaq_jitter`, `minidaq_latency`, `minidaq_send`, `minidaq_sim`,
  `minidaq_listmode`), the benchmarks, the fuzz targets and the exercises. They are
  controlled as tools: the [tool list](verification/tools.md) says why each is trusted.

## 2. Life cycle model

MiniDAQ is developed incrementally. Each increment (one book chapter, a few days of work)
adds or changes requirements, design, code and tests together, and ends with every
verification of section 6 passing on the main branch. A release groups several increments.
Within an increment the work is small changes, each reviewed and merged on its own.

This is compatible with IEC 62304, which does not prescribe a sequence of phases: each
activity's output must exist and be consistent before the release, not before the next
activity starts. AAMI TIR45 describes how agile practices map to the standard's activities.

| Activity | Output | Where |
|---|---|---|
| Planning | This plan | `docs/regulatory/sdp.md` |
| Requirements analysis | Software requirements, testable, with IDs | [srs.md](srs.md), checked by `tools/req_lint.py` |
| Architectural design | Architecture description, software items and classes, decision records | `docs/architecture/`, `docs/adr/` |
| Detailed design | Interface comments in the headers; the format specifications | `minidaq/include/`, `docs/formats/` |
| Unit implementation and verification | Code, unit tests, static analysis, the coding standard | `minidaq/src/`, `minidaq/tests/`, [coding-standard.md](../coding-standard.md) |
| Integration and integration testing | Service, protocol and pipeline tests with simulated and real ports | `test_acquisition_service.cpp`, `test_control_protocol.cpp`, `test_udp_detector.cpp`, `test_listmode_sink.cpp` |
| System testing | Measurements of the whole program against the performance requirements | `measurements/`, [performance budget](../performance-budget.md) |
| Release | Release record, known anomalies, archived release | section 8 |

## 3. Requirements and traceability

- Every software requirement is a row of [srs.md](srs.md) with a permanent ID, the software
  item that implements it, and its verification method. The test `docs.srs` checks the form
  of every requirement.
- A test names the requirements it verifies with a `REQ:` comment. The
  [trace matrix](trace-matrix.md) is generated from the SRS and these tags by
  `tools/trace_matrix.py`; the test `docs.trace` fails if a requirement verified by test has
  no test, if a test names an unknown requirement, or if the committed matrix is out of
  date. The trace from requirement to design is the item column of the SRS and the item's
  files in `software-items.json`.
- Requirements that implement risk controls are named by the controls of the
  [hazard analysis](risk/hazards.json), and the trace matrix lists the controls of each
  requirement. The [risk management plan](risk/risk-management-plan.md) describes the risk
  management activities; `tools/check_risk.py` (test `docs.risk`) checks the risk file
  against the SRS, the tests and the classification's preliminary hazards.
- A change to a requirement is a change like any other (section 5): the pull request changes
  the SRS, the tests and the code together.

## 4. Standards, methods and tools

- **Language and coding standard:** C++23, as GCC 15 and Clang 21 with libstdc++ 15 on Ubuntu 26.04 accept it (ADR 0046), the
  [coding standard](../coding-standard.md) with its rule rationale.
- **Build:** CMake presets, dependencies pinned by commit or hash (`cmake/Dependencies.cmake`).
- **Static analysis:** clang-tidy 21 and cppcheck 2.19 with zero findings
  (`tools/static_analysis.sh`); compiler warnings are errors.
- **Dynamic analysis:** AddressSanitizer, UndefinedBehaviorSanitizer and ThreadSanitizer
  presets; libFuzzer targets for every parser.
- **Tests:** GoogleTest and Python `unittest`, run by CTest.
- **Version control and review:** git; the main branch only receives reviewed changes.
- **Tool confidence:** every tool whose output is in the product or is evidence is in the
  [tool list](verification/tools.md): its class (T3 makes part of the product, T2 can fail to
  reveal a defect, T1 neither), what a defect in it would do, the reasons for confidence and
  what shows it can report a failure. Off-the-shelf tools are trusted from their use, diverse
  redundancy and checks of their output; in-house tools are tested like code and shown to fail
  by `tools/gate_selftest.py` or their own tests. `tools/check_tools.py` checks the list, and the
  installed versions against it in every CI run. The SOUP list's section 2 names the pinned test
  frameworks.
- **AI-assisted development** (Chapter 37, ADR 0032): an AI coding assistant may write code,
  tests and documents, under the same review, tests and change control as any change; it is a
  tool of class T3 in the tool list (TL-48), because what it writes becomes part of the product.
  Every commit it helped make names it in a `Co-Authored-By:` trailer; an assisted change of a
  product item's code changes a test or names in a `Tests:` trailer the tests that cover it (the
  commit policy's rule `assisted`); `tools/ai_provenance.py` lists the assisted changes per item
  for each release record. No patient data, credentials or confidential documents go into an
  assistant's context; the repository holds synthetic data only. The person who commits is
  responsible for the change, whoever wrote it.

## 5. Configuration management and change control

- **Configuration items:** everything in this repository, identified by the git commit;
  releases by an annotated tag `book-vX.Y.Z` and the version in `VERSION`. SOUP by the pins
  in `cmake/Dependencies.cmake`, mirrored in the [SOUP list](soup-list.md) and the SBOM
  (`tools/make_sbom.py`). The compilers and analyzers are recorded with their
  versions in the tool list, checked against each CI runner, and written into each release
  package (`BUILDINFO.json`).
- **Changes:** every change is reviewed before it is merged, against the
  [code review checklist](../code-review-checklist.md) and the checklist of the
  [change control procedure](changes/README.md): the requirements, the design documents, the
  tests and the trace still agree; the documentation tests (`docs.*`, `architecture.*`) make most
  of this mechanical. A change to a requirement, a risk control, a class, a SOUP item, an
  interface or a data format needs an approved change request first. MiniDAQ has one
  developer, so the review of each change is the author's own, recorded in the commit, and the
  review by a second person is the Part review at the end of each Part, recorded in the release
  notes. That is weaker than ISO 13485 and IEC 62304 expect of a team, and is accepted only for
  this teaching project (internal audit finding A-1, CAPA-0002); a team protects the main
  branch and requires a reviewer who did not write the change (assumption: confirm with team
  how your scanner's reviews are recorded). A change that touches a risk control, the safety class
  of an item or a SOUP item also updates the risk file (Chapter 15) and, for SOUP, repeats the
  known-anomaly review.
- **Commit policy** (Chapter 36, ADR 0031): every commit since the policy's first commit has a
  no-reply identity, a message of the form the policy gives, a `Review:` trailer that git parses
  and, when it changes a requirement, a hazard or a software item, a trace to its change request
  or problem report (`tools/commit_policy.json`, checked by `tools/check_commits.py` in CI and by
  the commit-msg hook). A published history is not rewritten without a change request.
- **Before and after a push** (CAPA-0006, MDQ-PR-085): a change to a test, a tool or a
  controlled document is pushed only after the whole unit suite (`ctest -L unit`) passes
  locally, not only the tests named for the change; a change to C++ code also passes the
  static analysis of `tools/static_analysis.sh` (or `tools/agent_gate.py --full`), which the
  unit suite does not run (MDQ-PR-094). The CI result of the last pushed commit is
  read before the next push, and at the latest on the day of the push; a failed run on `main`
  gets a problem report the same day, and nothing but its fix is pushed until it is green
  again, except work that cannot affect the failing job.
- **What a real quality system adds:** a change control board for changes after release,
  the regulatory assessment of each change (Chapter 13, Exercise 13.2), and approval
  records with signatures.

## 6. Verification

| Check | When | Pass criterion |
|---|---|---|
| Build with warnings as errors | every change, every preset | no warning |
| Unit, integration, system and documentation tests (`ctest`; the system tests as the [system test plan](verification/stp.md) says) | every change: `debug`, `clang-release`, `release`, `hardened`, `asan-ubsan`, `tsan` (`ci/run_all.sh`, GitHub Actions), and `product`, the shipped build without the simulator, with its own tests (CR-0029) | all pass, no sanitizer report |
| Static analysis | every change | zero findings |
| Formatting | every change: the pre-commit hook on the staged lines, the CI job `format` on the lines a push or pull request touches (`tools/check_format.py`) | no touched C++ line that clang-format with `.clang-format` would rewrite (coding standard, rule 1.4) |
| Tool versions | every change (`tools/check_tools.py --environment`) | every tool with a version check matches the tool list |
| Reproducible build | every change, `tools/repro_check.sh` (GitHub Actions) | two builds of the shipped programs (preset `product`) from two checkouts in different directories give the same product archive |
| Companion zip | every change, CI job `companion` (`tools/companion_zip.py`, `tools/companion_check.sh`); each release, made from the tag by the job `release-package` | made twice from two clones, the same bytes; unpacked in an empty directory it builds with the `debug` preset and passes every test but the starters, the system tests and those labeled `repository`, and each starter of its sample fails at least one test, none hangs (SRS-BLD-006, SRS-BLD-007); the release record names the zip's SHA-256 |
| Gate self-test | when the tools, the CI or the regulatory files change, every week and for each release tag (`tools/gate_selftest.py`, workflow `gates`) | every gate passes on the unchanged commit and catches its planted fault for the planted reason |
| Performance A/B | every change to the code or the build (workflow `perf`, `tools/perf_ab.sh`) | the gated benchmarks of the change are not slower than those of its parent, both run interleaved on one runner |
| Exercise solutions | every change (part of `ctest`) | all pass |
| Property-based tests, wide search | each release, every property with 100 times its cases (`MINIDAQ_PROP_CASES=100`, `tools/release_checks.sh`) | all pass |
| Structural coverage | each release, the `coverage` preset and `tools/coverage.py` (`tools/release_checks.sh`) | the report per software item is recorded; no class B item's branch coverage is lower than in the previous release without a reason; every branch of a class B file changed since the previous release that the tests do not take both ways is reached by a new test or accepted with a reason in the release record's coverage review |
| Exercise starters | each new exercise and each release, `ctest -L starter` on a `Release` build (`tools/release_checks.sh`) | every starter fails at least one test, none hangs |
| System test report | each release, `tools/test_report.py` on the `release` build (`tools/release_checks.sh`) | every test case of the system test plan passes on the clean release commit; the report is signed by the tester |
| Soak | each release, `tools/soak.py`, 100 minutes at 1 M singles/s on the reference machine (`tools/release_checks.sh`, the length in `tools/release_facts.json`, CAPA-0007; 30 minutes until 2.1.0, CR-0035). Since 2.3.0 part 5 of the release checks: the candidate's 100 minutes in 5 blocks of 20, interleaved with the same of the previous release's programs built from its tag (`tools/soak_ab.py`, CR-0038); a run stopped by a time limit continues at its block | the criteria of SRS-SYS-003 over 100 minutes: no loss, no fault, the run complete, resident memory growing by no more than 1 MiB per hour after a 10-minute warm-up of each block, the slope pooled within the blocks (the 8-hour run belongs to the system test on the acquisition PC, SRS section 3); SRS-PERF-022 judged absolutely (ACC-04) and against the previous release on the same machine (ACC-10: Fisher's exact test, one-sided, alpha 0.05), the two verdicts kept apart |
| End to end | every change, without the image (test `system.e2e`); each release, with the image (`tools/e2e.py`, `tools/release_checks.sh` part 3) | the server's records equal the offline reference's over a clean link, every count balances between the stages, the daily QC report passes, the phantom's image meets SRS-SYS-008 (Chapter 33) |
| Fuzzing | each release, 10 minutes per target from the seed corpus | no crash, coverage recorded in `measurements/` |
| Performance requirements and regression | each release, on the reference machine (`tools/release_checks.sh`) | SRS-PERF-020, SRS-PERF-021 and SRS-PERF-022 met (acceptance criteria ACC-01, ACC-02 and ACC-04); `tools/perf_gate.py` finds no gated benchmark slower than in the previous release, both built on the reference machine and run interleaved in the same session (`tools/perf_ab.sh`, five rounds; CR-0025), or the budget was updated with a reason (CAPA-0004); the comparison with the recorded baseline `benchmarks/baseline/book-vm.json` is kept as the trend and explained in the release record, not judged by the script |
| Stress run of the threaded tests | each release, `tools/stress_tests.sh` on the `tsan` build, 100 repetitions | no failure, result in `measurements/` (CAPA-0001) |
| Code review | every change; every Part | the author's review against the change control checklist; a Part review of all changes of the Part (section 5) |
| Change requests and CAPA | every change (`docs.changes`, `docs.capa`) | every request complete and consistent; every implemented one names its commits and tests |
| Document control | every change, against the last release (`tools/design_file.py --since`) | every controlled document that changed has a new version and history row |
| Release package | each release (`tools/release_bundle.py make` and `verify`; CI job `release-package` on the tag) | the product archive verifies; its SHA-256 is the same from the reference machine and from CI, or the difference is explained by a recorded tool version; the evidence archive names it |
| Risk management review | each release | the risk file is complete, every hazard is closed or its open status is justified for the release's intended use, the overall residual risk is acceptable (risk management plan, section 4) |
| Requirements freeze | every change (`docs.baseline`); the baseline taken again at each release, after the review of every difference | every requirement added, changed or removed since the baseline is named by an approved or implemented change request (Chapter 33) |

The checks of a release run in order on one clean commit with `tools/release_checks.sh OUT`,
which writes one file per check into `OUT` and exits with a failure when any check fails or
cannot run. Those files, copied to `measurements/release-X.Y.Z/`, are the evidence that the
release record cites (section 8). A check that is wired only into a workflow is not evidence until
the run that produced it is cited. When the machine cannot hold the whole run, the script runs in four
parts (`tools/release_checks.sh OUT 600 1` to `4`), in order, on the same commit and into the
same `OUT`; each part refuses another commit, and the record cites each part's summary line
(MDQ-PR-041).

Unit acceptance criteria: a unit (a class or a function with its header) is accepted when its
tests pass under every preset, it has no static analysis finding, its interface is documented
in its header, and every requirement it implements is traced.

## 7. Problem resolution

- A problem found after a change has been merged (by a test, a measurement, fuzzing, a
  review or a user) is recorded in [problem-reports.json](problem-reports.json) with the item
  it concerns.
- Every report is evaluated for its relevance to safety, with the reason. An open report
  records the decision taken about it; a closed one names the change and the test that
  verifies it. `tools/anomalies.py` checks this (test `docs.anomalies`) and generates the
  [known anomalies](known-anomalies.md) that a release states.
- From MDQ-PR-019 on, a closed report also records its root cause analysis: the chain of whys
  from the symptom to the cause, the cause's category (requirements, design, code, test, tool,
  environment or process), and why the defect escaped the checks that should have caught it
  (Chapter 21). The categories over many reports show where the process leaks; a CAPA starts
  from them (Chapter 16).
- The server's flight recorder, its crash report and `tools/postmortem.sh` are the first
  evidence of a failure in the field (ADR 0016); a report quotes them.
- A failed CI run is investigated job by job: every failed test of every job gets its cause
  before the run counts as understood, also when one cause explains most of them (MDQ-PR-045).
- Problems found during development of a change, before it is merged, are fixed in the
  change and need no report.
- A real quality system links problem reports to complaints, CAPA and vigilance
  (Chapter 13, section on post-market surveillance; Chapter 16).

## 8. Release

A release is made when every check of section 6 passes on the commit to be released, or a
check that failed is released with a deviation (below), and its release record shows:

1. the version and the commit, with the tag `book-vX.Y.Z`;
2. the results of every verification of section 6 for that commit;
3. the known anomalies, generated from the problem reports, each evaluated;
4. the open hazards of the risk file, each with the justification for releasing with it for
   this release's intended use, and the evaluation of the overall residual risk;
5. the SOUP list's known-anomaly review dated for this minor version (test `docs.soup`);
6. how the release was built: the preset, the commands and the tool versions, as the product
   archive's `BUILDINFO.json` records them, and the check that a second build gives the same
   archive (`tools/repro_check.sh`);
7. the acceptance report: `tools/acceptance.py OUT` on the output of the release checks, every
   criterion of the [acceptance specification](verification/acceptance.json) PASS for the commit
   (MISSING and STALE are not a pass);
8. where the release is archived: the product archive and the evidence archive with their
   SHA-256, the source zip with its git history, the book files and the SBOM, kept for the
   lifetime of the product plus the retention period of the quality system (assumption: confirm
   with team);
9. the internal audit held for this minor release, before its release checks (a report in
   `docs/regulatory/qms/`), and every CAPA that is not closed with the state of its
   effectiveness check (test `docs.capa` fails on a check that is overdue, and on a newest
   record that leaves out a CAPA that is not closed; MDQ-PR-065, CAPA-0002).

The release record is committed with the release, and that commit adds files the checks of
section 6 have not seen. The tag is set and the release is packaged only after CI on the release
commit itself is green (MDQ-PR-016).

A check of the release checks that fails is not run again until its failure is investigated and
the cause recorded. It may be run again, and its new result recorded, only when the
investigation shows that the failure is not in the commit: the code the check measures is the
same as in the previous release (for the regression gate, the benchmark's machine code compared),
or the failure is of the machine or the tool and has its own problem report. The release record
keeps the first result next to the one recorded, with the investigation, and a check is run again
at most once for a release: a second failure is a problem report against the commit (review of
release 2.0.0, where the gate's first verdict on `BM_HistogramRecord` was handled so; MDQ-PR-077).
`tools/release_checks.sh resume` enforces the rule: it runs a failed part again only when
`OUT/rerun-part-N.md` holds the investigation, and never a third time (test `tools.release_checks`).

A release with a check that failed, at its first run or at its one run again, is made only by a
deviation that the software lead decides in writing, after reading the investigation. The
release record's section Deviation then names each row of its table released so, as `row`, and
states: the check and its result, the criterion as it was set before the checks ran, the
evidence that the failure is not in the commit (a comparison with the previous release's
programs on the same machine, with its statistics), what the evidence does not show (whether
the requirement itself is met), the safety evaluation, and the problem report that stays open
until the check passes again. A row marked `fail (deviation)` that the section does not name is
refused by `tools/release_record.py check` (MDQ-PR-098, MDQ-PR-099). Releases 1.0.0 and 2.2.0
were made so for ACC-04.

The release record for each version is part of its release notes in `CHANGELOG.md`
and the release report. Exercise 14.5 builds a tool that checks such a record.

## 9. What class C would add

If the risk analysis (Chapter 15) classifies an item as C, this plan adds, for that item and
any item not segregated from it: a detailed design of each unit, documented before or with
the code and verified against the architecture; additional unit acceptance criteria (for
example boundary conditions, fault handling, initialization, timing and memory use, as the
standard lists them); and verification that the detailed design implements the architecture
without contradicting it. The rest of this plan already applies to all items.

## 10. Maintenance

After a release, changes follow the same process (sections 3 to 8). What only exists after a
release is in the [software maintenance plan](maintenance-plan.md) (Chapter 40, CR-0033): the
sources of feedback and their evaluation, which releases are supported and for how long, what a
patch release may contain and how a fix reaches a maintenance branch, each SOUP item's end of
support, and the analysis of the problem reports for trends at each minor release. A real
quality system adds the plan's link to post-market surveillance, vigilance and the change
assessment of Chapter 13.

## 11. Changes to this plan

| Version | Change |
|---|---|
| 1 | First version (Chapter 14). |
| 2 | Risk management (Chapter 15): requirements traced to risk controls, the test `docs.risk`, and the risk file's review before release. |
| 3 | Chapter 16: change requests, CAPA and document control as verification activities; how changes are reviewed with one developer (internal audit finding A-1, CAPA-0002). |
| 4 | Release 0.3.0: the release checks are one script, `tools/release_checks.sh`, which fails when a check cannot run; the performance row includes the regression gate and the starters row a `Release` build (MDQ-PR-014, CAPA-0004). |
| 5 | Chapter 18: the wide search of the property-based tests and the structural coverage review of class B items as verification activities of each release; section 8: tag only after CI on the release commit is green (MDQ-PR-016). |
| 6 | Chapter 19: system tests of the shipped programs in every change's `ctest`, under the new system test plan; the system test report and the soak as checks of each release. |
| 7 | Chapter 20: the tool list and its checks replace the tool row of section 4; tool versions, the reproducible build, the gate self-test and the performance A/B comparison as checks of the pipeline; the release package and its evidence archive in sections 6 and 8. |
| 8 | Chapter 21: the code review checklist in section 5; root cause analysis of problem reports and the diagnostic evidence in section 7. |
| 9 | Release 0.5.0: the release checks run in four parts when the machine cannot hold the whole run (MDQ-PR-041). |
| 10 | Release 0.6.0: a failed CI run is investigated job by job (section 7, MDQ-PR-045, CAPA-0001). |
| 11 | The formatting check of changed lines in section 6 (Chapter 32, ADR 0027, CR-0018). |
| 12 | Chapter 33: the end-to-end run and the requirements freeze in section 6, the acceptance report in section 8 (ADR 0028, CR-0020). |
| 13 | Chapter 36: the commit policy in section 5 (ADR 0031, CR-0023); Chapter 37: AI-assisted development in section 4 (ADR 0032, CR-0024). |
| 14 | Release 1.0.0: the release checks' regression gate compares the candidate with the previous release run interleaved on the reference machine, and the recorded baseline becomes the trend (CR-0025). |
| 15 | After release 1.0.0: section 8, item 9, the internal audit before each minor release and the state of every CAPA that is not closed (internal audit of 2026-11-09, MDQ-PR-065, CAPA-0002). |
| 16 | Approved by the software lead for release 1.1.0; the content is that of version 15 (MDQ-PR-066). |
| 17 | Section 4: C++23 is the language standard (CR-0028, ADR 0035). Section 6: the `release` preset replaces `gcc-cxx23`, and the `product` preset, the shipped build without the simulator, is built and tested on every change and packaged (CR-0029). |
| 18 | Section 10 points to the software maintenance plan (Chapter 40, CR-0033, ADR 0039). |
| 19 | Approved for release 2.0.0, given by the coordinator under the software lead's standing delegation of 2026-11-15; the content is that of version 18. |
| 20 | Review of release 2.0.0: section 8, when a failed check of the release checks may run again, and the tool that enforces it (MDQ-PR-077). |
| 21 | Approved for release 2.0.1 by the author (software lead), in writing on 2026-11-16; the content is that of version 20. |
| 22 | The release soak lasts 100 minutes (CR-0035, MDQ-PR-064). Section 5: the whole unit suite before a push, and the CI result read after it (CAPA-0006, MDQ-PR-085). Approved for release 2.1.0 by the author (software lead), in writing on 2026-11-23. |
| 23 | Section 5: a change to C++ code passes the static analysis before a push (internal audit before release 2.2.0, MDQ-PR-094). The release checks read their shared facts from `tools/release_facts.json` (CAPA-0007). Approved for release 2.2.0 by the author (software lead), in writing on 2026-11-24. |
| 24 | Review of release 2.2.0: section 8, the release with a deviation, which the plan did not provide for although releases 1.0.0 and 2.2.0 used it: who decides, what the section Deviation of the record states, and the check that it names each row released so (MDQ-PR-099). |
| 25 | Section 6: the release soak interleaves the candidate's blocks with the previous release's, as part 5 of the release checks, and ACC-10 compares them (CR-0038, MDQ-PR-096). Approved for release 2.3.0 by the coordinator under the software lead's standing delegation, in writing on 2026-11-26. |
| 26 | Section 4: Ubuntu 26.04, C++23 as GCC 15 and Clang 21 accept it, clang-tidy 21 and cppcheck 2.19 (CR-0043, ADR 0046). Section 6: the companion zip and its CI job (CR-0049). |
