# Changelog

All notable changes to the book and to MiniDAQ are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/): each completed Part bumps the minor version
(Part I = 0.1.0 ... Part VIII = 0.8.0, packaged release = 1.0.0); fixes after review bump
the patch version.

## [Unreleased]

Corrections after release 3.0.0, from its independent review (2026-12-04). 3.0.0 stays the final
version: no release follows. One change reaches shipped code, MDQ-PR-144 below; the 3.0.0
package does not have it.

### Fixed

- MDQ-PR-144: with `output.fsync` set to `none`, a list-mode file got its final name before it
  was durable, against SRS-OUT-003 and risk control RC-09. **Breaking for a site that set it:**
  the product build now refuses that setting at `configure`. The default, `close`, was never
  affected (CR-0058).
- MDQ-PR-142 (the fact check of 2026-12-23, asked for by the author): about 200 corrections in
  the book, the solutions manual, the figures and the store text, each against the code, a
  measurement file or an outside source; the same errors in comments, exercise notes and six
  controlled documents (CR-0057).
- MDQ-PR-143: the run-records tool server sends the two caching fields that MCP 2026-07-28
  requires.
- MDQ-PR-145: KDP prints at most 590 pages of 8.5 x 11 in on white paper, and Volume 1 had 597.
  Volume 2 of the paperback now starts at Part V, and the build checks the right limit.
- MDQ-PR-136 (the review of 2026-12-14): Chapters 50 and 51 had no tag, although "About this
  edition" and both milestones name `ch50` and `ch51`. Two lines in `.github/tags.txt`.
- Chapter 13: the index filed the second edition of IEC 81001-5-1 under IEC 62304.
- `book/docs/kdp-listing.md`: the descriptions of the eBook and of hardcover Volume 3 are
  written out in full; derived from a volume's text, they would have said "Volume 1" and
  "Volume 2". The answer to KDP's question on AI follows KDP's definition.
- MDQ-PR-132 (CR-0054): SRS-REC-011's single-precision tolerance, 2n × 2^-24, is not a worst
  case. It counts a line's additions and not the rounding of the interpolation weights; an image
  of zeros and ones exceeds it by a quarter with the released kernels
  (`measurements/mdq-pr-132/`). The requirement states the number as its tests' tolerance (SRS
  version 48); Chapters 47 and 48 say why; errata E-041.
- MDQ-PR-133 (CR-0055): the class B rationale for the partial scan (H-18) recorded a lower
  severity after external controls that do not lower the severity. The class stays; the risk
  file, the architecture description (version 34) and Chapter 42 say that the argument is one
  of probability without reader evidence, and what a manufacturer should expect; errata E-042.
- MDQ-PR-134: a test of the loss of a readout node on a scanner with boards, the path of RC-59
  that the coverage review had accepted untested
  (`AcquisitionService.ANodeLostWithBoardsDrainsTheOtherNodesBoardsBeforeTheRunIsClosed`).
- Notes of the review in the release record of 3.0.0, MDQ-PR-096 (one passing soak does not
  show SRS-PERF-022 met) and CAPA-0008 (its criterion as written was not met; the action
  worked). Chapter 13: the Parliament's committee adopted its report on the MDR reform on
  3 December 2026.
- MDQ-PR-135: `tools/check_version.py` knows the final version: a commit after release 3.0.0
  keeps 3.0.0 in `VERSION`, and no later version is accepted.

### Changed

- The book's design (2026-12-23, the author's request; book/docs/PLAN-interior-design.md,
  section 11), in the files of 3.0.0 built again; no new version. One simulated PET scan runs
  through the book, shown after more and more coincidences: the covers show it at 16, 1,000 and
  64,000,000 coincidences, by volume; the back covers show five counts in a strip and list the
  volume's Parts; each Part opener shows the scan at its own count, from one coincidence in
  Part 0 to 64 million in Part XIII. The chapter head has a ring of the book's Parts with the
  chapter's number. The title page, the contents, the boxes, the running heads and the index
  (three columns) are set again. The print volumes are 22 pages shorter (588 and 348 pages).
- The book's design, after the author's review of mockups (2026-12-06), in the files of 3.0.0
  built again; no new version (book/docs/PLAN-interior-design.md, section 10). The subtitle is
  now *The On-the-Job Guide to Medical Imaging Software in Modern C++*. The covers are the Ring:
  Volume 1 shows the detector ring with lines of response, Volume 2 and the whole book the
  reconstructed image inside the ring, the solutions manual that image on paper. The screen PDF
  is the calm book page (11 pt, 1.25 in margins, a 6 in column; a margin column was tried and
  dropped the same day). The print interiors and the Boox PDF have
  the calm column (Charis SIL, IBM Plex Sans and Mono; a 5.9 in measure in print). Every chapter
  of the book has a lookup card after "Why it matters": when to use the chapter, its sections
  and the chapters to read with it (book/filters/cards.lua, book/chapter-cards.json, test
  book.cards). The download page is built from main. The Part openers are pages of the cover
  ("Night ring"): the cover's navy and ring, the title, the stages the Part works on and its
  chapters on one page; on white with a grey ring in the black-and-white print interior.
- The book presents itself as its First Edition (the author, 2026-12-06): the edition page,
  the copyright page, the title page, the covers, the download page, the pages to read online
  and the errata page no longer name book editions or intermediate versions. The edition page
  says that the version numbers in the chapters are MiniDAQ's. The errata page lists only the
  errata of the current text. MiniDAQ's own release history, records and tags are unchanged.

## [3.0.0] - 2026-12-04

Release notes: the final release, and a major one; read `docs/migration-3.0.md` before you
upgrade. Control API 4.0 (clients must send `"api": "4.0"`; pushed events replace polling),
configuration schema 3.0 with a required topology of readout nodes (`tools/migrate_config.py`
converts 2.x files), list-mode format MDQ-L2 (MDQ-L1 files are still read), every path a client
gives confined to the server's data root, and Ubuntu 26.04 LTS as the platform. The book is the
Third Edition, in two printed volumes, with Part 0 and Parts XI to XIII, and the companion zip
carries MiniDAQ and the exercises. Support ends with this release (maintenance plan version 5).
No known anomaly is open: MDQ-PR-096 closed on this release's soak (ACC-04 passed, 598 of 600
intervals within 10 ms) and every CAPA is closed. Record: `docs/regulatory/releases/3.0.0.md`;
evidence `measurements/release-3.0.0/` (checks on 48ee09d, all five parts, acceptance 10 of 10,
reproducible).

### Added

- From the scoring reviews (2026-12-03): Chapter 15's use-related hazards (IEC 62366-1), a
  worked counter-case in Chapter 14 where H-01 is serious and the data path class C, Chapter
  13's device standards around the software (IEC 60601-1 clause 14, 60601-1-2, 82304-1) and the
  clinical evaluation, Chapter 17's ANSI/AAMI SW96:2023, IEC TR 60601-4-5, the Cyber Resilience
  Act, NIS2 and CISA's 2026 SBOM elements, Chapter 49's dated AI Act, omnibus and FDA guidance;
  the index grows from 674 to 2,319 phrases; Chapter 34 needs no prerequisite; "Find it fast"
  and "How to use" say which Parts can wait and where the model answers are; Part 0's missing
  model answers.
- Part XIII, the engineer among people (PR #42): Chapter 50, writing and speaking across
  disciplines, and Chapter 51, working in a small regulated team, eight Python exercises with
  their solutions (Exercise 50.4 is an audit), `docs/writing-guide.md`, and code review
  checklist version 5. An afterword after Chapter 49 (PR #41); Appendix B names a ninth skill.
- The companion zip (roadmap 3.0.0, The deliverable, CR-0049): `tools/companion_zip.py` makes
  `detector-to-diagnosis-companion-VERSION.zip` from a commit or tag, every tracked file but
  `book/` and `measurements/` (less the files `tools/companion/include.txt` keeps) with a
  `COMPANION.md` that says how to build and test it; the same tag gives the same bytes.
  `tools/companion_check.sh` unpacks it, builds the `debug` preset, runs its tests and checks a
  sample of starters fails. CI job `companion`; `release-package` makes the zip of the tag and
  writes `SHA256SUMS`. The `book.*` tests exist only where `book/tools` does, the repository's
  own checks (and `docs.agent_files`) carry the label `repository`, `check_agent_files.py` works without git (it checked
  no path there before), and the audit records' chapter check needs the book. SRS-BLD-006,
  SRS-BLD-007, TL-71.
- Part XI, the acquisition at scale (roadmap 3.0.0, Theme M, workstream X): the Part's page
  and Chapters 41 (specifications an agent cannot misread), 42 (verifying code you did not
  write) and 43 (interfaces an agent builds on), each with four exercises, one an audit (A),
  and their solutions. Control API 4.0 with pushed events, their order and the lock order of
  the fault path, and the ports' fault bell, which closes MDQ-PR-006 (CR-0044, ADR 0047);
  configuration schema 3.0 with a required topology of readout nodes and its conversion by
  `tools/migrate_config.py`, whose path for 1.x files is removed (CR-0045, ADR 0048); list-mode
  format MDQ-L2, whose records name each single's readout node, MDQ-L1 still read (CR-0046,
  ADR 0049); the loss of a readout node, which stops the run, keeps what is complete and then
  faults, with hazard H-18 and RC-59 to RC-61 (CR-0047, ADR 0050). `docs/migration-3.0.md`.
  SRS versions 41 to 44. The mutation test of the loss check is in `measurements/ch42/`; no
  `tc netem` measurement was made (the build machine's kernel has no netem).
- Part XII, Parallel computing, GPUs and learned reconstruction (roadmap 3.0.0, Theme G,
  CR-0040, ADR 0045): Chapters 46 (CPU parallel computing and OpenMP), 47 (CUDA from zero, with
  a SIMT emulator that tests kernels without a GPU), 48 (GPU reconstruction: `recon::GpuProjector`
  and the module `recon_cuda`) and 49 (deep learning for PET in numpy), 16 exercises,
  measurements in `measurements/part12/`. `MINIDAQ_BUILD_OPENMP` and `MINIDAQ_BUILD_CUDA`, both
  off by default; workflow `cuda.yml` compiles the CUDA path without a GPU. SRS-REC-010 to
  SRS-REC-015, TL-60 to TL-62. The device numbers were not measured (no GPU).
- Part 0, Foundations (roadmap 3.0.0, Theme F): lettered chapters F1 C++ from the ground up,
  F2 modern C++ from C++11 to C++23, F3 Linux and the toolchain, F4 Linux systems programming,
  F5 concurrency from zero, F6 design patterns in modern C++, F7 data structures and algorithms
  up to lock-free, each with four exercises and model answers (CTest label `foundations`); the book filters
  number Part 0 F1 to F7 and keep Chapter 1 numbered 1. The waits check and the index check
  read Part 0 too.
- Roadmap 3.0.0, Themes L and P (workstream A, CR-0041): Chapter 44, building your own agent
  tooling: the run-records tool server (`tools/run_records_server.py`, MCP over stdio,
  read-only, ADR 0042), the record tool (`tools/new_record.py`) and the commands
  `/change-request`, `/problem-report` and `/post-release` (ADR 0043), the release-check
  skill's eval. Chapter 45, the agent workflow under the quality system: the gate matrix and the
  provenance of the history (`measurements/ch45/`), the validation argument
  (`docs/regulatory/verification/agent-workflow-validation.md`, ADR 0044), a constructed
  incident with its postmortem and CAPA as teaching text. Appendix C, agent patterns and
  templates, each template checked (`tools.agent_templates`). Chapter 37 revised as the bridge
  to Part XI, with the audit Exercise 37.5 (A). SRS-AI-011 to SRS-AI-017, TL-65 to TL-69.
- The paperback in two volumes (roadmap 3.0.0, Theme K): `book/book.txt` marks where each
  starts, Volume 1 "The System and the Process" (front matter, Parts I to V) and Volume 2 "From
  Data to Diagnosis" (Parts VI on and the appendices); `book/build.sh kdp` makes one interior
  and one full-wrap cover per volume (`book/tools/volumes.py`, test `book.volumes`). Each
  volume has its own title page, index and page numbers; Volume 2 keeps the chapter numbers of
  the single book, and a link into the other volume names it (`book/filters/volumes.lua`). The
  EPUB, the screen and Boox PDFs, the web edition and the solutions manual stay single. At
  3.0.0-dev: 529 and 277 pages.
- Theme Q: ten audit exercises (A), one per Part I to X, each a recorded agent change with
  defects from MiniDAQ's own problem reports; Appendix B, the skills map and a self-assessment;
  a reading path by skill in How to use this book; `tools/audit_exercises.py` (TL-70) checks
  each audit's record.
- CI probes Ubuntu 26.04 (debug, clang-release, asan-ubsan) without gating (Theme N).

### Changed

- The EPUB and the web edition link every chapter, Part, appendix and exercise reference, carry
  the book's index, nest the contents by Part, and open with Find it fast, a page of sections by
  task; EPUBCheck reports no error or warning (PR #44, test `book.epub_navigation`). The Boox PDF
  also links its references and is named `-boox-10in.pdf`.
- The printed book (PR #45): running heads name the chapter and the section, the contents leave
  out the sections every chapter repeats, thumb tabs mark Parts 0 to XIII and the appendix, the
  index has letter headings, and widows and orphans are penalized more.
- Listings and exercises polished (PR #43): stale listings in Chapters 6 and 32, the gate
  self-test's faults in Chapter 20, versions in Chapters 21 and 40, F1's `Single`, F4's failed
  fork, C++23 in Exercises 1.1 and 1.5; errata E-011 to E-013.
- The review of the 3.0.0 plan and the book's structure (PR #41): Chapters F3 to F6 deepened
  (text and printed code, no exercise changed); Part I's prerequisites name Part 0; the reading
  order of Parts 0, XI and XII; the audit sessions described as written for the book; Part
  XII's opener states that the GPU code has not run on a device (MDQ-PR-121 closed as an
  accepted limitation); the roadmap's outcome (section 10).
- The review of the release candidate, Parts 0 to XII (PR #40 for Part 0 to Part III: the MDQ-L2
  writer, eighteen hazards, the tool versions and the loader's search order), the appendices,
  the front matter and the solutions (PR #38, PR #39): the platform identifier, the data root, MDQ-L2, the fault bell and
  configuration schema 3.0 where the text still named 2.x; the path by skill with Part 0, Part XI
  and Appendix C; the compiler or tag behind each measurement of 2.x; the review trailer's items
  1 to 7 in Chapters 16, 21, 34 and 36.
- The intended use excludes quantitative decisions taken from a number on the image, the
  statement the class B classification rests on; H-18's external controls are stated as
  detectability, including a node that drops out and recovers (CR-0051, after the review of the
  release candidate). SRS-CTL-011 states the bound its test verifies, 99% of signalled faults
  within 5 ms and every one within 100 ms (CR-0052, MDQ-PR-120).
- The regulatory chapters checked against late 2026 (roadmap 3.0.0, Theme O, PR #37): Chapter
  13's harmonised standards, EUDAMED dates, the MDR reform file, the EU-Switzerland agreement and
  the FDA's revised cybersecurity guidance, with its timeline figure; Chapter 14's section on the
  second edition of IEC 62304; Chapter 17's dated list of the cybersecurity documents; Chapter
  20's revised computer software assurance guidance; the guidance's title in Chapters 7 and 25.
- The Third Edition's copy: the front and solutions covers, the copyright page and "About this
  edition" (the Parts and appendices of 3.0.0, what changed for readers of the second edition,
  the companion zip and the chapter tags `f1` to `f7` and `ch01` to `ch49`); the back cover's
  list adds the foundations and the review of code an agent wrote.
- The safety classification follows each hazard's severity after the controls outside the
  software (CR-0050): the risk file names, for every hazard, the items that contribute to it and
  that severity, and `docs.risk` fails if a hazard serious after them names an item below class
  C, or if its external controls name a software risk control. H-18 refines HZ-1 instead of HZ-5;
  every item stays class B, for the reasons of the classification review of 3.0.0 (architecture
  description, section 4), which Chapter 42 teaches as a worked judgment call. Test
  `tools.check_risk`; risk management plan version 4 (draft).
- The review of 2.3.0: the evidence path check finds a home directory after a doubled slash
  (MDQ-PR-107); `docs.soup` requires the SOUP review before each release from 3.0.0 on
  (MDQ-PR-108). The SOUP list's review for 3.0 (version 34).

### Fixed

- The release's structural coverage review (`measurements/release-3.0.0/coverage-review.md`):
  tests for the refusals of malformed blocks and nodes in a configuration, an empty path and an
  output directory replaced by a link inside the data root, a node lost before it delivered
  anything, the reserved fields of a list-mode file header, a node's time marker in the merged
  detector, and the exit statuses of `minidaq_ctl wait` and `events` when a subscription is
  refused, faults, loses events or is closed. MDQ-PR-096 closed on the release soak; CAPA-0008
  closed as effective.
- The findings of the three scoring reviews of the 3.0.0 candidate (senior C++, regulatory and
  physics, reader; 2026-12-03). MDQ-PR-127: `EveryFieldOfEveryTypeIsAnswered`, CAPA-0003's
  evidence, sent API 3.0 to the 4.0 server, so every request stopped at `unsupported_api`; it
  now sends the server's version, covers the eleven commands (2,904 requests) and asserts that
  each request passes the version check; the protocol fuzz seeds say 4.0. MDQ-PR-128: the
  agent's command hook and Appendix C's hook template fail closed (exit 2) on input they cannot
  judge. MDQ-PR-129: the TOF guard of `tools/recon/chain.py` refuses a count that is not a
  count. MDQ-PR-130: `MpmcQueue` asserts a noexcept move assignment. MDQ-PR-131: SRS-REC-011's 1e-5 was
  not a worst-case bound at 128 pixels; CR-0053 makes the single-precision tolerance 2n × 2^-24
  for an image n pixels wide (SRS version 47). Exercise solutions F1.1, 3.2, 9.2 (a loss
  counter that underflowed on a stream that starts reordered), F4.1 (`execv` with the path
  resolved before `fork`; `execvp` is not async-signal-safe), F6.3, 44.1 and 47.1, each with
  a test. The text: Chapter 27's model, Chapter 32's `if($<CONFIG:Debug>)`, Chapter 41's
  slicing rule (only boundaries at gaps is correct), Chapter 42's netem on the node's side,
  Chapter 48's rounding count, FMA contraction on aarch64, stale counts across the book, and
  errata E-014 to E-040 for the errors that 2.3.0 carried.
- `minidaq_ctl wait` and `events` keep the events that the server writes before a command's
  response; `wait` missed a fault that came between the snapshot and the subscription
  (MDQ-PR-122).
- The release checks: the starter check reads CTest 4's list of failed tests (MDQ-PR-123); the
  test of a subscriber that never reads keeps its requirement, not a wall-clock bound, and runs
  with the label `long` outside the stress run (MDQ-PR-124); each side of the interleaved soak
  runs its own release's harness (MDQ-PR-125).
- Parts XI to XIII have their own color and EPUB kicker, and the figures of Chapters 38 to 49
  their Part's color (MDQ-PR-126, test `book.part_design`).
- The SBOM scan's decisions for OpenSSL's advisory of 2026-12-01: three of the four CVEs affect
  only OpenSSL 4.0 and 4.1, and the fourth is in AES-SIV, which MiniDAQ does not use.

## [2.3.0] - 2026-11-26

Release notes: nothing breaks, and no shipped program changes. The last 2.x release: the latency
is judged against the previous release's programs on the same machine (CR-0038), the book has
256 figures with its first two photos (CR-0039), and committed evidence names no path of the
machine (CAPA-0008). Released with a deviation for the latency criterion ACC-04: 8 of 600 soak
intervals above 10 ms (six allowed), against 10 of 600 for 2.2.0's programs interleaved on the
same machine (ACC-10 passes; MDQ-PR-096 open, its closing planned for 3.0.0). Open known
anomalies: MDQ-PR-006, unchanged, and MDQ-PR-096. Record: `docs/regulatory/releases/2.3.0.md`;
evidence `measurements/release-2.3.0/` (checks on 1926017, all five parts, reproducible).

### Added (roadmap 2.3.0, Theme I, CR-0039)

- Illustrations and photos: figures of the scanner, its modules and electronics, the FPGA
  fabric, the journey of a single, phantoms and reconstructions, checked for black-ink print;
  two CC0 photos with a photo credits page, fetched by the photo job and checked
  (`book/figures/photos/credits.json`). The book has 802 pages.

### Release 2.3.0

- SDP 25, system test plan 7, SOUP list 33, acceptance specification 3 and the release-checks
  skill 2 (agent files' register 2) approved for 2.3.0; the internal audit of 2026-11-26 final.
- CAPA-0007 (release facts written once) closed as effective; CAPA-0008 implemented, due at
  3.0.0.
- MDQ-PR-096 (open): ACC-04 failed again on the interleaved soak, ACC-10 passed. Released with
  a deviation under SDP version 25, section 8.

### Changed

- The release soak runs the candidate and the previous release's programs, built from its tag,
  in five blocks of 20 minutes each, interleaved on the same machine, as part 5 of the release
  checks; a run stopped by a time limit continues at its block (`tools/soak_ab.py`, CR-0038).
  ACC-04 stays absolute; the new ACC-10 compares the two counts of slow intervals with Fisher's
  exact test, one-sided, so that a failure of ACC-04 can be told to be the machine's or the
  code's (MDQ-PR-096).

### Fixed

- Review of release 2.2.0: the record's section Deviation names the rows it releases and
  corrects two of its reasons (MDQ-PR-099); `tools/release_record.py check` excuses a
  `fail (deviation)` row only when that section names it; SDP version 24 (draft) states the
  deviation path of section 8. The command hook refuses `git push origin :main` and forces
  among combined short options (MDQ-PR-100). The acceptance report names no absolute path of
  the machine (MDQ-PR-101). The agent's edit hook formats only the lines of a C++ file that
  differ from HEAD, so a small edit of an old file gives a small diff, and two lines of
  `synthetic_source.cpp` are formatted (MDQ-PR-102). The change request check reads the tests of the
  book's build tools (MDQ-PR-104). Exercise 29.4's GIL test no longer counts the solution's
  GIL-held checks against it (MDQ-PR-105).
- Internal audit before release 2.3.0: committed evidence named paths of the machines that
  wrote it in 184 files (MDQ-PR-106). `tools/evidence_paths.py` rewrites them (a home directory
  as `~`, a scratch directory as `$SCRATCH`) and its check runs in the unit suite
  (`docs.evidence_paths`, TL-53); the release-checks skill fixes a release's evidence before its
  record (CAPA-0008).

## [2.2.0] - 2026-11-24

Release notes: nothing breaks. The agent gate and the agent files under document control
(CR-0036) are development tools and change no shipped program. Configuration schema 2.2 adds the
optional `source.nodes` of the synthetic source (CR-0037); a document of schema 2.0 or 2.1 reads
as before, and one node, the default, gives the same stream. Released with a deviation for the
latency criterion ACC-04 and one verdict of the regression gate (MDQ-PR-096, open; CR-0038
proposed for 2.3.0). Open known anomalies: MDQ-PR-006, unchanged, and MDQ-PR-096. Record:
`docs/regulatory/releases/2.2.0.md`; evidence `measurements/release-2.2.0/` (checks on 5647d2e,
all four parts, reproducible).

### Added (roadmap 2.2.0, Theme P1)

- `tools/agent_gate.py` (TL-51): the gate a change passes before a person reviews it, however
  it was written. Its fast checks (requirement tags of new tests, a test with each class B
  change, whole-value validation, trace, requirements, documents, waits, layers, format) take
  seconds; `--full` adds the build, the unit tests and static analysis. One verdict, with a
  reason for each failure; a change to a check the gate runs is reported for a person.
- The known-bad library (`tools/agent_gate/known-bad/`): twelve changes, each a patch against a
  fixed commit with the defect it holds (MDQ-PR-084's validation among them), and one good
  change. `tools.agent_gate` requires each bad change to fail its own check and the good one to
  pass.

### Added (roadmap 2.2.0, Theme P2, first part)

- `tools/check_agent_files.py` (TL-52, test `docs.agent_files`): checks the agent files (context
  file, settings, subagents, skills and their register) for their fields and versions, the paths,
  commands and tests they name, the tools they allow against `tools/agent_files_policy.json`, and
  for secrets, addresses and absolute paths. The agent gate runs it (check `agents`), and the
  known-bad library has a twelfth change: a reviewing subagent given Edit and Bash.
- The agent's hooks: `tools/hooks/agent_command.py` refuses a command that writes outside the
  repository or pushes to a branch other than the session's own and `main`, or forces a push;
  `tools/hooks/agent_edit.py` formats an edited C++ file.
- The `Gate:` trailer (commit policy 3): `tools/agent_gate.py --trailer` writes the gate's
  verdict as a line a commit may carry; `tools/check_commits.py` (rule `gate`) requires it to
  start with PASS or FAIL when it is given, and `tools/ai_provenance.py` reports it for each
  assisted commit. The trailer stays optional.
- The trace-review subagent's eval (`tools/agent_evals/`): six recorded changes with their
  expected findings, and `score.py`, which scores a report against them.
- CR-0036 and CR-0037, approved on 2026-11-23: SRS version 39 (draft) adds SRS-AI-005 to
  SRS-AI-010; ADR 0040; the threat model's version 19 (draft) records the review of an agent
  with shell access.

### Added (roadmap 2.2.0, Theme S, CR-0037)

- Several readout nodes in the simulator: `sim::NodeLayout` divides the scanner's blocks among
  1 to 8 nodes (contiguous ranges, or a node for each block), each stamping its singles with its
  own clock offset of at most 1 µs (SRS-SIM-025).
- The node merge (`NodeMerge`, item merger): subtracts each node's offset and merges the
  streams with the StreamMerger, releasing a single only when every node is past it or has
  ended (SRS-MRG-006). Its coincidences equal those of the same singles sorted as one stream,
  for random divisions and offsets (SRS-MRG-007, risk control RC-56 of H-01).
- Configuration schema 2.2: an optional `source.nodes` (`count`, `clock_offsets_ps`) for the
  synthetic source (SRS-CFG-017). Without it the run takes the path of 2.1.
- `bm_node_merge`: the merge's cost per single and the pipeline's throughput with 1, 2 and 4
  nodes (performance budget, version 5); ADR 0041.
- The trace-review subagent's eval, run by hand (`measurements/agent-evals/trace-review/`): five
  of six cases pass by the scorer, and the sixth has the right verdict in a numbered form.

### Changed (internal audit before release 2.2.0)

- CAPA-0007: the presets, the soak's length and the fuzz targets and seconds of the release
  checks are in `tools/release_facts.json`, which `tools/release_checks.sh`, `ci/run_all.sh` and
  `tools/release_record.py` read; a test fails on a copy written back (MDQ-PR-081, MDQ-PR-087,
  MDQ-PR-089).
- CAPA-0006 is effective and closed. The SDP's version 23 (draft) adds static analysis before a
  push of C++ code (MDQ-PR-094).
- The internal audit of 2026-11-24 (draft); the audit before release 2.1.0 is indexed in the
  design file, which had left it out (its finding N-1).

### Fixed (roadmap 2.2.0, Theme R)

- MDQ-PR-090: `tools/release_record.py check` judged every record by today's table. It now
  reads the soak's length from the release's own evidence, and a test checks every record from
  2.0.0 on against its own evidence. The release checks keep the list of untaken branches of the
  class B files (`coverage/uncovered.txt`).
- MDQ-PR-091: `docs.version` failed on the commit that lists a release's tag; it accepts the
  release's version in that commit.
- MDQ-PR-092: the 2.2.0 roadmap is listed in the design file.
- MDQ-PR-093: `tools.agent_gate` failed on CI, where clang-format is installed without
  git-clang-format; the test now skips a case whose check the gate itself reports as skipped.
- MDQ-PR-095: Exercise 29.4's test of the GIL failed again on a loaded CI runner after five
  calls; it now tries for up to 20 s, and a solution that holds the GIL still fails it.
- MDQ-PR-094: static analysis failed on main after Theme S (clang-tidy's
  bugprone-unused-return-value on a discarded `at()` in `NodeMerge::end`); the index is checked
  explicitly, and the constructor no longer copies its offsets (cppcheck).

### Release 2.2.0

- The SOUP review before release 2.2.0 (SOUP list version 32): no item changes; the triage of
  CVE-2026-121481 records its new reading (OpenSSL 4.0 and 4.1 only).
- SDP 23, SRS 39, SOUP list 32, architecture 29, performance budget 5 and threat model 19
  approved for 2.2.0; `CLAUDE.md` and `.claude/` committed and approved (CR-0036); the internal
  audit of 2026-11-24 final. `release/2.0` is not cut: the tag `book-v2.0.1` keeps that line.
- MDQ-PR-096 (open): the release soak had 8, then 11, of 600 intervals above 10 ms (six
  allowed); a control soak of 2.1.0's programs on the same machine had 6
  (`measurements/mdq-pr-096/`). Released with a deviation; CR-0038 (proposed) judges the latency
  against the previous release, interleaved.
- MDQ-PR-097: the test of the newest release record judged it against today's problem reports;
  it reads the files of the commit that wrote the record.
- MDQ-PR-098: `tools/release_record.py check` had no path for a check released with a
  deviation; a row may say `fail (deviation)` when the record has a section Deviation.
- The coverage review of 2.2.0 added three tests: a non-array and a too-negative clock offset
  are refused, and `NodeMerge::end` of a node that does not exist throws.

### Fixed (review of release 2.1.0)

- MDQ-PR-088: the C++ projector's `out` was compared with float64 by the identity of its dtype
  object, so `forward` and `back` refused a valid float64 output that was unpickled or otherwise
  carried a dtype object of its own ("out must be float64, got float64"). The check now accepts
  any array whose dtype is equivalent to float64 in native byte order, and still refuses a
  big-endian one; Exercise 29.4's solution and hint are corrected the same way.
- MDQ-PR-089: the 2.1.0 record's table named a soak of 30 minutes next to evidence of 100. The
  row is corrected with a note, and `tools/release_record.py check` now refuses a record whose
  table lacks a row, as written, that its evidence gives.
- MDQ-PR-006 affects 2.1.0 too (`affects`, known anomalies); MDQ-PR-064's description no longer
  repeats its paragraph of 2026-11-21.

## [2.1.0] - 2026-11-23

The first minor release since 2.0. Release notes: nothing breaks. The C++ projector's `forward`
and `back` gain an optional `out` (CR-0034); every call without it behaves as before. The
release soak lasts 100 minutes (CR-0035), which closes MDQ-PR-064. Open known anomaly:
MDQ-PR-006, unchanged. Record: `docs/regulatory/releases/2.1.0.md`; evidence
`measurements/release-2.1.0/` (checks on dae4498, all four parts, acceptance 9 of 9,
reproducible).

### Added

- Exercise 26.4: a second energy line, the check that sees a wrong saturation energy.
- Exercise 27.4: the kind of dead time, and its tau, from a decaying source.
- Exercise 30.4: the integral and differential uniformity of a uniform cylinder.
- Exercise 29.4: write into the caller's array, without a copy and without the GIL
  (roadmap 2.1.0, Theme H).
- Exercise 31.4: per-crystal mean and variance in one pass over a run read in chunks.
- Exercise 28.4: when to stop OSEM, from a noise target.
- Exercise 32.4: a dependency pinned by the hash of its archive, its headers as system ones.
- Exercise 33.4: exact bounds on the fraction of soak intervals above the latency limit.
- Exercise 34.4: hotspots that follow renames, with the commits a threshold leaves out listed.
- Exercise 35.4: valid UIDs, and derived UIDs that cannot collide.
- Exercise 36.4: a bisection with untestable commits, compared with `git bisect run`.
- Exercise 37.4: a suggested dependency checked against the lock file, the SOUP list and look-alikes.
- Exercise 38.4: the overlapping Allan deviation of a clock from its time error.
- Exercise 39.4: the TOF gain estimated at every point of a cylinder and for the measured regions;
  Chapter 39 now says how little of the gap to the measured gain the regions' position explains.
- Exercise 40.4: is the shipped package affected, with OpenSSL's letters, dpkg's order and the
  distribution's advisory.
- Chapter 28, "How many subsets": OSEM with 1 to 64 subsets compared at equal updates,
  iterations and noise (`measurements/ch28/reconstruct.py`, section 6).
- CR-0034: the C++ projector's `forward` and `back` take an optional `out`, written in place
  through the buffer protocol and never converted (SRS-REC-009, SRS version 38). Chapter 29
  gains "The crossing, measured": the output without a copy, the cost of a call, a conversion and
  an allocation, the GIL measured, and the wheel (`measurements/ch29/crossing.txt`).
- `measurements/ch22/`: the numbers Chapter 22 computes from the SiPM's datasheet model,
  recomputed; they found erratum E-010 (9.5 V for 9.6 V).
- `measurements/ch01/` and `measurements/ch06/`: the cost of a throw against `std::expected`
  and of a ranges pipeline, and the duration of the out-of-order fault test. Chapter 1 now
  quotes the measured costs; one throw in a thousand singles is a quarter of the budget, not
  most of it.

### Changed

- The book's top and bottom margins are 0.7 in, not 0.85 (roadmap 2.1.0, Theme G): 784 pages
  instead of 819, 45 pages of room under KDP's 828, the same line length
  (`measurements/theme-g-layout/`).
- A figure after a long table no longer runs off the page (longtable forgot a top float's room);
  `book/build.sh` now fails a PDF with content taller than the page.

- Approved by the author for 2.1.0, in writing: SDP v22 (section 5, before and after a push,
  CAPA-0006), SRS v38, SOUP list v31 (the review of 2026-11-23: eight OpenSSL findings, none in
  a function MiniDAQ uses), system test plan v6 and coding standard v11 (rule 3.6, validate with
  `fullmatch`). `release/2.0` waits for the author's approval of the branch (roadmap 2.1.0,
  section 4).
- CAPA-0005 closed as effective: `fuzz_documents` ran 600 s in the release checks without a crash.

### Fixed

- MDQ-PR-064 closed by CR-0035: the release soak lasts 100 minutes, so ACC-04's share of 99% is
  judged over 600 intervals, not 180. Two measured soaks showed the peaks are rare (2 of 1,740
  intervals at 2.0.x) and not caused by MiniDAQ's thread scheduling; pinning made them worse.
- MDQ-PR-083: the codebase survey (`tools/survey.py`) counts the commits made before a rename
  under the file's current name; it restarted the file's history at the rename.
- MDQ-PR-084: a UID, a code string or an update's version ending in a newline passed validation
  (`$` matches before a final newline); the four checks use `fullmatch`. Safety relevant: RC-47.
- MDQ-PR-085: CI on main was red from 2026-11-17 to 2026-11-22 (Exercise 29.4's test lacked the
  tags of `tests.waits`, and eight OpenSSL findings had no triage decision) and no record noticed
  it; fixed, and CAPA-0006 adds the rule (internal audit 2026-11-23, N-1).
- MDQ-PR-086: Exercise 29.4's test of the GIL tries the call up to five times; one call could
  fail a correct solution on a loaded machine.
- MDQ-PR-087: the release record's skeleton named the soak as 30 minutes; it says 100, and a
  test reads the length from `tools/release_checks.sh`.

### Fixed (review of release 2.0.1)

- MDQ-PR-081: `tools/release_record.py` wrote a record's Build section with the `hardened`
  preset as the shipped binaries; since CR-0029 they are the `product` preset's, and the skeleton
  now names `ci/run_all.sh product` too. The 2.0.1 record, written from it, is corrected with a
  note.
- MDQ-PR-082: after a whole run (`PART all`) that failed, `tools/release_checks.sh resume`
  counted the failure against every part, so it asked for an investigation of parts that had
  passed and could refuse a run that SDP section 8 allows. A whole run now records each part's
  verdict, and `resume` counts only a part's own.
- MDQ-PR-006 and MDQ-PR-064 affect 2.0.1 too (`affects`, known anomalies).

## [2.0.1] - 2026-11-16

The first patch release of 2.0, made from the main branch (maintenance plan version 4). Release
notes: nothing breaks; every change fixes a problem report of the review of 2.0.0 (MDQ-PR-077 to
MDQ-PR-080), corrects a document or adds a record. Open known anomalies: MDQ-PR-006 and
MDQ-PR-064, unchanged. Record: `docs/regulatory/releases/2.0.1.md`.

### Fixed (review of release 2.0.0)

- MDQ-PR-078: the reader of a list-mode file's delayed window (MDQ-PR-075) is
  `control::metadata_delayed_window_ps` in the library, and `fuzz_documents` reads it as mode 5
  (seeds `metadata`, `metadata-mdq-pr-075`), as coding standard rule 3.4 asks (CAPA-0005).
- MDQ-PR-079: SRS-CTL-022's test sends a 2.x request and checks that the refusal names
  `docs/migration-2.0.md`.
- MDQ-PR-080: the download page and the web edition are built from the latest release tag
  (`.github/tags.txt`), with main's errata, instead of main's development version.

### Changed (review of release 2.0.0)

- `tools/soak.py` samples every second the steal time and each server thread's run-queue wait
  (`/proc/PID/task/*/schedstat`) and records each interval's largest one-second values, the
  finer measure that MDQ-PR-064's decision asks for.
- SDP version 21 (approved for 2.0.1): section 8 says when a failed check of the release checks may run
  again (MDQ-PR-077).
- `tools/release_checks.sh resume` enforces that rule: a part that failed runs again only when
  `OUT/rerun-part-N.md` holds its investigation, and never a third time (status 4).
- Maintenance plan version 4 (approved for 2.0.1): a patch release is made from the main branch while it
  holds only changes a patch may contain; `release/X.Y` is cut at the first change for the next
  minor release.
- `docs/ROADMAP-2.1.0.md`: the plan of the next minor release.

## [2.0.0] - 2026-11-16

The Second Edition. Release notes: two changes break what worked with 1.x, each with its
migration path in `docs/migration-2.0.md`. **CR-0029**: the shipped server is the `product`
build, without the simulator, and refuses a synthetic source or simulated boards. **CR-0030**:
control API 3.0 (every request names its API; renamed status fields) and configuration schema
2.0 (`tools/migrate_config.py` converts a 1.x file). Also new: the C++23 baseline (CR-0028), the
time base monitor and the boards' clock status (CR-0031, Chapter 38), time of flight in the
reconstruction tool (CR-0032, Chapter 39), the software maintenance plan (CR-0033, Chapter 40).
Fixed: MDQ-PR-072 and MDQ-PR-073, and three readers of files that MiniDAQ writes and reads again
that stopped with an exception on a field of another type: the update store's `state.json`
(MDQ-PR-074), `minidaq_listmode sino` on list-mode metadata (MDQ-PR-075) and the QC report
(MDQ-PR-076), found by the internal audit of 2026-11-16 (CAPA-0005). Record:
`docs/regulatory/releases/2.0.0.md`.

### Changed (2.0.0-dev, breaking)

- **Control API 3.0** (CR-0030, ADR 0036). Every request names its API: a request without
  `"api"`, or with a major version other than 3, is refused with `unsupported_api` and a message
  that names `docs/migration-2.0.md`. Renamed status fields: `sorter` is `sorter_counters`,
  `hardware.describe` is `hardware.description`, each board's `temperature` (the level) is
  `temperature_level`; the integrity loss counter `/sorter/out_of_order` is
  `/sorter_counters/out_of_order`. `minidaq_ctl` speaks 3.0.
- **Acquisition configuration schema 2.0** (CR-0030). `source` and `source.type` are required
  (1.x took a missing source to be the simulator, hazard H-06); `stop_after_s` moves into
  `source`; `pipeline.coincidence_window_ps` is `sorter.window_ps`; `output.max_file_mb` is
  `output.max_file_mib`; `rt_profile` is `rt_profile_file`. No default changes. A 1.x file is
  refused with a message that names the new `tools/migrate_config.py` (tool TL-49), which
  converts it, prints what it changed and validates the result against the schema document.
  SRS-CTL-022 and SRS-CFG-001 changed; SRS-CFG-013 to SRS-CFG-015 added. Every configuration of
  the repository, the fuzz seeds, the book's listings (re-recorded against the 3.0 server) and
  the exercises are converted; `docs.interfaces` (`tools/check_interfaces.py`) fails for a
  request older than 3.0 or a 1.x configuration left in the book or the exercises.
- `minidaq_sim --centre` and the simulator's `centre_mm` are `--center` and `center_mm`, the
  book's spelling everywhere else; `--max-file-mb` of `minidaq_sim` and `writer_throughput` is
  `--max-file-mib`.
- **The shipped server refuses the simulator** (CR-0029, closes MDQ-PR-009). The product is the
  new `product` preset: the hardened build without the simulator, the build that
  `tools/repro_check.sh` and `tools/release_bundle.py` package. Its server contains no simulator
  code and refuses a configuration with source type `synthetic` (at `configure`,
  `config_error`) and a hardware description with backend `simulated` (at start-up), with the
  reason "this is a product build: the simulator is not part of it". A site that ran the shipped
  server with the synthetic source must use a development build. The simulator and the
  simulated board are the library `minidaq_simulation` (CMake option `MINIDAQ_WITH_SIMULATOR`,
  on by default); the `hello` reply gains `"simulator"`. Hazard H-06 gains RC-52
  (SRS-PLT-012); item `sim` is no longer shipped. CI and the release checks build and test the
  product (`system.product`, `system.readout`, `build.hardening`).
- C++23 is the language standard of every build, within what GCC 13 and Clang 18 with
  libstdc++ 13 both accept (CR-0028, ADR 0035, which supersedes ADR 0006); a C++20 build is no
  longer supported. `minidaq::Expected` stays an alias of `std::expected` with GCC and the shim
  with Clang 18, whose libstdc++ 13 hides `<expected>`. The `gcc-cxx23` preset is retired and
  `release` takes its place among the six presets of `ci/run_all.sh` and CI. Enumerations stored
  as integers use `std::to_underlying`. clang-tidy's `modernize-use-std-print` is off
  (libstdc++ 13 has no `<print>`); cppcheck 2.13 parses the sources as C++20.
- Chapter 1 shows `std::expected` and a table of the C++23 features with what each replaces;
  Chapters 6, 29 and 32 and Exercise 14.5 follow the retired preset.
- VERSION is 2.0.0-dev, with the Python packages; SOUP list v28 holds the known-anomaly review
  for MiniDAQ 2.0 (no item added, no new advisory, the lock file audit clean).

### Added (2.0.0-dev)

- **Time base monitor** (CR-0031, ADR 0037, Chapter 38; risk control RC-53 of H-02). For each
  interval of acquisition time (1 s by default) the pair stage measures, per pair of detector
  blocks, the shift of the mean time difference of the true coincidences (prompts less delayeds,
  within +-2 ns) from the pair's reference of the first two intervals, and solves for one clock
  offset per block by weighted least squares with a mean of zero per group of connected blocks.
  A block above the warning (100 ps) or alarm (250 ps) limit and 5 standard deviations is named.
  Configuration schema 2.1 adds the optional `timing_monitor` object. **Control API 3.1**: the
  status gains `timing` (each block's level, offset and uncertainty, the blocks at alarm), and the
  integrity verdict counts `/timing/alarm_intervals`. The detector simulator gives each block a
  clock (offset, drift, a step at a time) and `minidaq_send --block-clock` sets it.
  SRS-TIM-001 to SRS-TIM-005, SRS-CFG-016 (SRS version 34).
- **Register map 1.3** (firmware 1.4; CR-0031, risk control RC-54 of H-02; ICD-FEB version 5).
  `clock_status` at 0x034 gives the lock of the board's sampling clock and its lock losses since
  the triggers went on. The slow control reads it every cycle, starts no run while a board's clock
  is not locked, and reports `clock_locked` and `clock_lock_losses` per board in `hardware`; a
  lock loss during a run is an audit event (`clock_lock_lost`) and counts in the integrity verdict
  (`/hardware/boards/N/clock_lock_losses`). The simulated board's firmware is 1.4.0 at reset.
  SRS-TIM-006.
- **Time of flight in the reconstruction tool** (CR-0032, ADR 0038, Chapter 39; risk control
  RC-55 of H-13). `tools/recon/project.py` `TofProjector` and the C++ projector with `recon::Tof`
  (`recon_cpp.TofProjector`) weight each step of a line by the probability of each TOF bin for a
  Gaussian timing error; `sinogram.bin_2d` bins list mode into 2D TOF sinograms as the
  histogrammer does; `chain.check_time_base_for_tof` refuses TOF for a run whose time base was at
  alarm, whose board clock lost its lock, or that has no verdict, and `chain.tof_sinograms`, the
  tool's one way to bin a run with TOF, calls it first. SRS-REC-007, SRS-REC-008 (SRS
  version 35).
- **Software maintenance plan** (CR-0033, ADR 0039): `docs/regulatory/maintenance-plan.md`
  (feedback, evaluation, supported releases, kinds of release, maintenance branches with
  `git cherry-pick -x`, SOUP over the years, trends, retirement); SDP section 10 points to it
  (SDP version 18). Every open problem report, and every one from MDQ-PR-065 on, records the
  released versions it affects (`affects`, checked by `docs.anomalies`); the known anomalies show
  them. Every shipped SOUP item records when its support ends, and one that ends within the
  support period records an end-of-support plan (`docs.soup`; SOUP list version 29, OpenSSL 3.0).
  `tools/pr_trends.py` (TL-50) analyzes the problem reports per release window with a u-chart
  (`measurements/ch40/trends.txt`). SRS-MNT-001 to SRS-MNT-003 (SRS version 36), tests
  `tools.maintenance`.
- **Chapter 40** (maintenance and post-market): field reports to decisions, affected releases,
  patch, minor and major releases and maintenance branches, SOUP end of support, problem report
  trends, MiniDAQ's history from 1.0 to 2.0, and exercises 40.1 to 40.3 with their solutions.
- **Chapter 39** (time of flight): the sign of tau and its end-to-end test, the TOF kernel and
  projector, measurements of the timing resolution, of convergence and background variability with
  and without TOF, of a clock offset in a TOF image and of the projector's cost
  (`measurements/ch39/`), and exercises 39.1 to 39.3 with their solutions.
- **Part X and Chapter 38** (clock distribution and the scanner's time base): the clock tree,
  PTP and White Rabbit, register map 1.3 and the time base monitor, with measurements of its
  detection, false alarms and cost (`measurements/ch38/`, benchmark `bm_timing_monitor`) and
  exercises 38.1 to 38.3 with their solutions. The thumb tabs divide the page edge into eleven.

### Changed (2.0.0-dev)

- The time base monitor accumulates each pair's counts and sums in whole picoseconds and looks
  the pair up in a table: it cost the pipeline benchmark 7.4% on one CPU and now about 3%.

### Fixed (2.0.0-dev)

- The coverage build compiled the reconstruction tool's projector with its counters, which the
  report never reads: `tools.recon_cpp` ran more than thirty times slower there and outran its
  timeout once the time-of-flight tests came. The projector and its module are now built without
  them in that build (found by the release checks of 2.0.0).
- Readers of files that MiniDAQ writes and reads again stopped with a library exception or a
  traceback on a field of another type, instead of naming the damaged file: `minidaq_update` on a
  `state.json` whose version is not a string (MDQ-PR-074), `minidaq_listmode sino` on metadata
  whose delayed window is not an integer (MDQ-PR-075), and the QC report on metadata whose scanner
  or records has a field of another type (MDQ-PR-076). Found by the internal audit of 2026-11-16;
  CAPA-0005 adds the fuzz target `fuzz_documents` (hardware description, update manifest, token
  file, signed run record, update state) to CI and the release checks, and coding standard
  version 9 counts every file MiniDAQ wrote earlier as untrusted input.
- CR-0028 to CR-0030 recorded as implemented, with their commits and tests; `docs.changes` reads
  the system tests' names. `Geometry.AxialPositionsAreCenterd` is spelled `...Centered`.
- `minidaq_server --signing-key` with an encrypted key asked for a passphrase on the terminal,
  where a server started by the service manager waits for nobody, or without a terminal named
  the wrong reason. It now refuses an encrypted key with "is encrypted" and the `openssl pkey`
  command that writes an unencrypted one (MDQ-PR-073).
- `minidaq_server --hardware` ended with SIGSEGV when a board of the description could not be
  opened (an mmio device that is not there): the destructor of the half-made adapter stopped a
  slow control that did not exist yet. It now prints the reason and exits with 1 (MDQ-PR-072,
  found by the product build's system test).

### Fixed (review of the 2.0.0 release candidate)

- Chapter 39: the measured timing resolution is a little more than the set value at 200 and
  300 ps only (497 ps for 500); at 500 ps the background variability with time of flight is
  higher for the first six iterations, not five, and the curves meet at the sixth; the cost of a
  projection with time of flight is about 44 times, not 45, and only the forward projection
  scales better on four cores (3.7 against 2.4; the back projection 3.3 either way); Exercise
  39.2's bin of 300 ps holds 99.96% of a centered point, as its test says, not 99.98%.
  `measurements/ch39/tof.py` and `tof.txt` say the same about the resolution.
- Chapter 40: the found-by counts add up to 73 (9 by tests and 9 during development); 0.3.0's
  window holds nine problems found in Chapters 6 to 12 and five from Part III, not thirteen;
  MDQ-PR-006's decision was made again once, for 1.3.0; the reports that reached a release are
  nine of the eleven with `affects`, seven of them closed with an escape; the release records
  that said "No CAPA is open" were those of 0.9.0 and 1.0.0.
- Chapter 38: the drift row of the time base table runs from the start of the run, which is why
  the reference already holds 50 ps of it; the alarm limit is no longer called "a sixth" of the
  trues' spread.
- About this edition: Part X's title matches the Part; `std::expected` replaces the shim with
  GCC only (the shim stays for Clang 18, Chapter 1); the control API and the schema are 3.1 and
  2.1 at this release. Chapter 6 marks ADR 0006 superseded by 0035; Appendix A's trade-off table
  names ADR 0035. `docs/migration-2.0.md` shows the 3.1 server's reply.
- Tool list: TL-31 (the reconstruction tool) names time of flight in its use, its failure and
  its confidence, with `measurements/ch39/tof.txt` as evidence (CR-0032 had left it out).
- Architecture description version 27: the external interfaces name control API 3.1,
  configuration schema 2.1 and register map 1.3. System test plan version 4: every system test
  file is in its table (the time base cases, start-up files and signed runs; Hardware,
  Diagnostics and Platform, which earlier versions left out), and CI's seven presets.
- American spelling in four places ("behavior", "traveled").

### Fixed (review of 1.3.0)

- `minidaq_listmode verify-run` refuses a signed run record whose digest has a field of the
  wrong type, instead of ending with an exception (MDQ-PR-071, closed), and refuses a file
  named "", "." or "..", which read as an empty file. The analysis package's `verify_run` makes
  the same checks and turns a signed text that is not JSON into a `SignatureError`.
- `signing::verify` reads the trust store with the error_code forms of the directory iteration,
  so an unreadable entry is a refusal, not an exception.
- The sort stage's test whether a time marker may go had a condition that no input can take (the
  cutoff is never before the marker); the code says so now. No change of behavior.

## [1.3.0] - 2026-11-15

### Added

- Time markers and register map 1.2 (CR-0026, ADR 0033, Chapter 24): boards of firmware 1.3
  put time markers into their stream, MDQ-P1 words that no single can be (crystal 32767, energy
  code 2047). The decoder reads them as a promise, the pipeline passes them to the sorter
  (moved back by the calibration's largest offset), and `CoincidenceSorter::advance` closes the
  windows before them, with the same coincidences as without markers: a silent detector no
  longer holds its last coincidences until the end of the run (MDQ-PR-007, closed). Register
  map 1.2 adds `control.marker_enable`, `marker_interval` and `datagrams_sent`; the integrity
  verdict counts the datagrams the boards sent beyond those the link accounted for
  (`/hardware/datagrams_unaccounted`). Control API 2.5: `markers` and `datagrams_sent` per board,
  `markers` in the decode stage. `minidaq_send --marker-interval-us`. SRS version 29
  (SRS-FMT-014, SRS-PIPE-013, SRS-SRT-014, SRS-HW-016, SRS-HW-017), ICD-FEB version 3,
  architecture version 21, threat model version 14.
- Signatures (CR-0027, ADR 0034, Chapter 25): `minidaq_server --signing-key` hashes every
  list-mode file as it writes it, lists the files' sizes and SHA-256 in the run record and signs
  it (`<record>.sig`); `minidaq_listmode verify-run --keys DIR` checks a run.
  `tools/calib --sign` signs a calibration table and `minidaq_server --calibration-keys DIR` uses
  only signed tables. `minidaq-qc --keys` refuses a run that does not verify and `--sign` signs
  the report. One Ed25519 implementation (`control/signing`) for the server and the update tool.
  Off unless a site installs keys. SRS version 30 (SRS-OUT-013, SRS-OUT-014, SRS-CAL-008,
  SRS-ANA-007, SRS-ANA-008), threat model version 15, SOUP list version 26, architecture
  version 22.
- `.github/labels.txt` and the workflow `labels.yml`, which creates a listed issue label that
  the repository lacks: the `erratum` label that the erratum form applies did not exist.

### Fixed

- The decoder's fuzz target accounts for time markers (MDQ-PR-069): it counted a marker as a
  single or an invalid crystal and aborted on the first all-ones word. The input is kept as a seed.
- The pre-commit hook no longer crashes on a staged file that is not UTF-8, such as a fuzz seed.
- The stream decoder is as fast as in 1.2.0 again (MDQ-PR-070): the marker test had made it 16%
  slower, which the release checks' regression gate found.

### Fixed (review of 1.2.0)

- EPUB and web edition: the appendix's figure references read ".10" to ".17" instead of A.1 to
  A.8 (erratum E-009, a regression of the appendix numbering in 1.2.0): `figures.lua` now counts
  the level-1 headings that `design.lua` numbers in the appendix. The EPUB's figure captions
  start with their number ("Figure 10.1."), as in the PDFs. Test `book.figure_numbers`.
- Web edition: each page is named after its chapter's id (`ch06.html`, `part-ii.html`,
  `app-architecture.html`, `sol-ch06.html`) instead of Pandoc's spine position (`ch010.html` was
  Chapter 6), so a chapter added in 1.3.0 does not move every later page and break links to
  them. Pages declare `color-scheme: light dark`, so form controls and scroll bars follow the
  dark styles. The search ignores words that are only `Object.prototype` keys.
- `book/tools/xrefs.py` reads a paragraph's lines joined, so a "Chapter" at the end of a line
  with its number on the next is checked too, and reports the file's own line numbers (a fenced
  code block no longer shifts them).
- `tools/post_release.py` makes every new text before it writes any, so a package without a
  version line leaves VERSION as it was.

## [1.2.0] - 2026-11-15

### Added

- Web edition (roadmap 2.0.0, Theme F): the book and the solutions manual readable in a
  browser from the download page (`read/` and `read/solutions/`), one page per chapter, made
  from the EPUB by `book/tools/web.py` (`book/build.sh web both`), so its text, figures with
  their alt text, MathML and listings are the EPUB's. A contents sidebar (a menu on a phone),
  previous and next links, light and dark themes that follow the system (the dark styles invert
  each color's lightness, and every pair of the book's colors that reads at 4.5:1 in light still
  does in dark), and a search of every section that uses no library. `web.py check` refuses a
  dead link or anchor, an image without alt text, a page without a language, title, main
  landmark or single h1; the Pages workflow runs it, ctest `book.web_tool` tests both.
- `tools/post_release.py`: sets VERSION and the Python package versions in one step, the next
  patch -dev after a release by default; ctest `docs.package_versions` checks they agree.
- `tools/release_checks.sh OUT FUZZ resume`: runs only the parts not yet recorded as passed, so
  a restarted machine continues the release checks.
- `tools/release_record.py`: a release record's skeleton from the checks' evidence, and a check
  that refuses a record with a `TODO(record):` line left (ctest `tools.release_record`).
- `book/tools/xrefs.py` (ctest `book.xrefs`): every "Chapter N", "Part X" and "Exercise N.M"
  in the book and the solutions points to what exists, and every exercise's starter directory
  matches its number.
- Errata (roadmap 2.0.0, Theme A): `book/errata.json` lists the errors of the released text
  (six so far, E-001 to E-006), `book/tools/errata.py` checks it against the release tags
  (ctest `book.errata`) and writes `errata.html` on the download page, linked from it. Readers
  report one with the issue form "Erratum in the book"; How to use this book says so.
- EPUB accessibility metadata (EPUB Accessibility 1.1, schema.org): access modes, features
  (alternative text, MathML, structural navigation, table of contents), no hazards, and a
  summary that makes no conformance claim. EPUBCheck 5.1.0 reports nothing.
- CI job `build-test-arm64`: the debug preset built and tested on arm64, as readers on Apple
  silicon build it.

### Changed

- The solutions manual cover is Inverse, on the screen PDF, the Boox PDF, the EPUB, the
  download page and the KDP wrap. The slice prints in teal and ink on paper, and the band is
  paper, with SOLUTIONS and MANUAL in EB Garamond. The spine and the back are that paper, so
  they meet without a seam. The back keeps the blurb, the four steps and an empty barcode
  area. In the KDP black-ink grays the slice and the words still separate. The book's cover
  stays the Plate design.
- The book's cover is the Plate design, on the screen PDF, the Boox PDF, the EPUB, the
  download page and the KDP wrap. The front is the MLEM reconstruction, edge to edge, above
  an ink band, with the title in EB Garamond. The spine and the back are that ink. The back
  keeps the four steps and an empty barcode area.
- Chapter openers, in the screen PDF, the Boox PDF, the black-ink interior and the EPUB. The
  head is a Part-colored kicker, the title in EB Garamond, the words after a colon as the
  subtitle, and a Part-colored rule. "Why it matters" is a sand card with a Part-colored bar
  (the label stays the text ink, so every Part clears 4.5:1). "Learning objectives" and
  "Prerequisites and estimated time" are small tracked headings. Body text, the other
  call-outs, listings, figures, tables, Part openers, covers and the download page are
  unchanged. The screen PDF stays 750 pages, with 0 overfull boxes. The Boox PDF is 1024
  pages and the black-ink interior is 749 (it has no cover page), both with 0 overfull boxes.

### Fixed

- Exercises 27.3, 28.3, 29.3, 30.1 and 30.2 were marked (S), a mark How to use this book does
  not define; they are easy exercises, marked (E). Found by the new cross-reference check.
- EPUB: the title page's copyright line showed two replacement characters for the copyright
  sign (Pandoc read its arguments in the POSIX locale; `book/build.sh` now sets C.UTF-8), and
  Appendix A was numbered 38 with sections 38.1 and on (the appendix headings are numbered A,
  A.1 as in the PDF). Errata E-007 and E-008.
- The download page no longer calls the book a work-in-progress edition released Part by Part.
- The commit policy accepts the four commits of pull request 14 as they landed on main
  (`6a69349d8c2d`, `3baf4f4c52f3`, `c93d73f781d9`, `b0134ec098fd`). A rebase-merge rewrote the
  committer. The authors were already no-reply addresses. Only the identity rule is waived.
- The commit policy accepts the four GitHub merge commits of pull requests 10, 12, 11 and 13
  (`tools/commit_policy.json`). Each was made with the merge button, so its author is not a
  no-reply address. The commits are already on main, and the history stays. The check covers
  every commit since the policy began, which is why a later branch failed on them.
- The license says what it covers (MDQ-PR-067): the code is under the MIT License; the book's
  text, figures with their sources, covers and design notes are all rights reserved
  (`book/LICENSE`, a note in `LICENSE`, a License section in the README, and the copyright
  page).
- Chapters 2, 3 and 8 have their measurements (MDQ-PR-068): `measurements/ch08/rates.py`
  reproduces Chapter 8's table of simulated rates exactly; `measurements/ch02/` and
  `measurements/ch03/` hold a rerun of the chapters' benchmarks at their tags, with the printed
  values beside it. How to use this book and Chapter 37 state the rule without an exception.
- How to use this book and the README install SciPy and Matplotlib: with the packages listed
  before, `system.e2e` failed on a fresh machine (its daily QC step needs both), so the first
  `ctest` of a new reader ended red. CI already installed them.
- Chapter 4, memory locking: with `mlockall(MCL_CURRENT | MCL_FUTURE)` in force, a new thread's
  stack is resident from the start (measured: 0 faults over 512 KiB, against 128 without the
  lock); the text said its pages still fault. What still faults is the main thread's growing
  stack, and everything when the lock is refused, which is why the stages prefault anyway. The
  mistakes box and the solutions' answer 8 follow.
- Chapter 14: class A is stated as Amendment 1 of IEC 62304 has it (no contribution to a
  hazardous situation, or no unacceptable risk after risk controls outside the software).
- Chapter 15, rating H-01: the worked example no longer uses P1 and P2 both for the standard's
  two factors and for levels of the plan's probability scale in one paragraph.
- Part III's opening and Chapter 37 no longer say the book marks claims with *verify*; four
  leftover "(verify ...)" asides that repeated their own sentence are gone (Chapters 4, 5 and
  13, solutions Chapter 7).
- How to use this book and Chapter 37 no longer say every measured number has a file under
  `measurements/`: Chapters 2, 3 and 8 quote benchmarks and seeded simulator runs that the text
  names, and have no folder there.

## [1.1.0] - 2026-11-10

### Fixed

- The workflows `kdp` and `pages` install the figures' Python environment from
  `analysis/requirements.lock`; they failed on the first commit with plots.
- Solutions, Exercises 1.2 and 1.5: the included listings start and end at the right lines
  (they began with a stray `};` and left out `EventBuffer` and `ring384`).
- Release records 0.9.0 and 1.0.0: a correction names the energy filter benchmarks by their
  kernel (branchless, AVX-512), not by a number of channels.
- VERSION 1.0.1-dev after release 1.0.0, so `docs.version` passes on main again.
- CAPA-0002's effectiveness check, due at release 0.4.0 and never made, is made and recorded
  (not effective; next check at 1.1.0), from an internal audit of releases 0.4.0 to 1.0.0
  (`docs/regulatory/qms/internal-audit-2026-11-09.md`). `tools/check_capa.py` now fails on an
  overdue check and on a newest release record that leaves out a CAPA that is not closed; the
  records of 0.9.0 and 1.0.0 get a correction; SDP version 15 holds an internal audit before
  each minor release (MDQ-PR-065). MDQ-PR-066 (open): fifteen controlled documents are released
  with the status "draft for review".
- The book and the solutions print no *verify:* marker any more (133 in 1.0.0): each claim is
  stated with its source (citations completed from PubMed, IEEE and JACoW records; clause
  numbers of the standards), worded "at the time of writing" where it may change, or says in
  the sentence what the book did not check. How to use this book explains the wording.
- README quick start installs the same packages as How to use this book (OpenSSL, NumPy and
  the Python headers were missing, so the first configure failed).

### Added

- Fifteen controlled documents approved by the software lead for release 1.1.0, each as a new
  version that records the approval (MDQ-PR-066, closed); `tools/design_file.py` refuses a
  controlled document that says draft in a release.
- Release record 1.1.0 (`docs/regulatory/releases/1.1.0.md`), the internal audit before it
  (`docs/regulatory/qms/internal-audit-2026-11-10.md`) and the evidence of the release checks
  (`measurements/release-1.1.0/`). CAPA-0002 closed: its check at 1.1.0 is effective.
- The internal audit before release 1.1.0 (`docs/regulatory/qms/internal-audit-2026-11-10.md`)
  and the SOUP review for MiniDAQ 1.1.
- `measurements/ch37/mutants.py`: which test of Exercise 37.3 catches which mutant.
- Interior design (book/docs/PLAN-interior-design.md): one color per Part from a single palette
  for the PDFs, the EPUB and the figures, with a black-and-white profile for the paperback;
  chapter heads with an emblem, Part openers with the MiniDAQ pipeline map, call-out cards with
  icons, tinted tables and code, and thumb tabs in the color PDFs.
- A figure pipeline (`book/tools/figures.py`): TikZ and matplotlib figures built per profile,
  cached, numbered and referenced in the PDF and the EPUB, each with alt text, checked by the
  ctest `book.figures`. 231 figures over every chapter and the appendix, where 1.0.0 had 25;
  plots read the measurement files they show, and diagrams are drawn in TikZ in the Part's
  color.
- A real index: about 400 main entries and 90 subentries over every chapter and the appendix,
  where 1.0.0 had 32 from Chapters 1 to 8. `book/index-terms.txt` lists the terms and
  `book/filters/index-terms.lua` indexes the first use of each in every chapter (running text
  only); the test `book.index` (`book/tools/index_terms.py`) refuses a malformed or dead entry.
- How to use this book explains the *verify:* and *assumption: confirm with team* markers.
- A PDF for 10.3 inch 4:3 color E Ink tablets (Onyx Boox Air 5C): `book/build.sh boox`
  sets the book and the solutions manual on a 6.18 x 8.24 in page with narrow margins, so a
  page fills the screen without zoom; links, bookmarks and colors are kept. The download page
  lists it next to the EPUB and the PDF.

### Changed

- New covers for the book and the solutions manual, front and full-wrap KDP paperback. The
  artwork is a PET scan simulated end to end by `book/tools/cover_art.py` (a brain phantom,
  its sinogram with Poisson noise and an MLEM image): the front shows the image forming inside
  the detector ring out of the lines of response, the back the four steps singles,
  coincidences, sinogram and image under the blurb. The EPUB cover is now a JPEG.
- The download page offers the covers of both volumes: the front as a 300 dpi JPEG and the
  paperback's full-wrap print cover as a PDF (`book/build.sh all` builds them).

## [1.0.0] - 2026-11-08

The complete, packaged book: Parts I to IX and Appendix A, with MiniDAQ and its regulatory file
verified together. Release record `docs/regulatory/releases/1.0.0.md`, evidence
`measurements/release-1.0.0/`: every part of the release checks passed, the new performance gate
against release 0.9.0 among them; released with a recorded deviation for ACC-04 (the latency
held in 178 of 180 intervals, 179 required), and MDQ-PR-064 opened for its cause.

### Changed

- VERSION is 1.0.0; the Python packages are 1.0.0. The requirements baseline is retaken at SRS
  version 27. The edition page lists the complete book.
- CR-0025, the performance gate and the latency limit: the release checks' gate compares the
  candidate with the previous release, both built and run interleaved on the reference machine
  (`tools/perf_ab.sh`, five rounds), and the recorded baseline `book-vm.json` becomes the trend
  (`perf-trend.txt`, not judged); SRS-PERF-022 holds in at least 99% of the 10 s intervals, not
  in every one (SRS version 27, acceptance specification version 2, ACC-04); the soak counts the
  intervals above the limit and records the steal time of each interval; SDP version 14.
  `measurements/cr-0025/` applies both criteria to releases 0.7.0 to 0.9.0. Chapters 33 and 34
  follow.
- SOUP list version 21: the known-anomaly review for release 1.0.0, trackers and advisories read
  again (no change).

### Fixed

- The requirements freeze let a change request accepted before the baseline authorize a later
  change of a requirement it named (MDQ-PR-063): a baseline lists the requests accepted when it
  was taken, and the check leaves them out. Chapter 33 says so.
- The independent review of Part IX: the tool list had the AI assistant twice, as TL-23 of class
  T1 and TL-48 of class T3; TL-23 is removed (MDQ-PR-062, Chapter 20's text follows). Chapter 35:
  the resend after an abort sends all 47 instances again, and the archive replaces the 20 it had;
  pydicom 3.0.1 had one vulnerability under two advisory identifiers (also in the SOUP list and
  Chapter 37). Chapter 36: the `git describe` example (7 commits after book-v0.8.0, not 23), the
  example commit subject within 72 characters and no longer citing an unrelated report, the
  independent reviews are Chapter 37's. Chapter 37: the problem report table matches
  `measurements/ch37` (12 by the author's own tests, no "other"), 260 commits in Chapter 36's
  measurement. Appendix A: the energy filter is in the item `processing`, the requirement prefixes
  SRS-SRT and SRS-MRG, the offline tools' classes, the server's size from Chapter 34's survey,
  which run found the lock-order inversion. Lines over 100 characters rewrapped. At the merge,
  `measurements/ch37/README.md` follows its own output (12 by the author's own tests).

## [0.9.0] - 2026-11-08

Part IX and Appendix A. Release record `docs/regulatory/releases/0.9.0.md`, evidence
`measurements/release-0.9.0/`; released with a recorded deviation for ACC-04 and ACC-08, as
0.8.0, and CR-0025 opened for the gate's baseline and the latency limit.

### Added

- Part IX opener and Chapter 35, DICOM and PACS (CR-0022, ADR 0030): `tools/dicom` (TL-44), the
  encoding in Explicit and Implicit VR Little Endian with a strict reader, UIDs derived from the
  content, a PET Image series with its checks, the upper layer with C-ECHO and C-STORE, a test
  archive with faults and a store-and-forward outbox; `tools/pacs.py`; the test `tools.dicom`,
  checked by pydicom 3.0.2 and pynetdicom 3.0.4 as test-only tools (TL-45, required in CI's job
  python); SRS-DCM-001 to SRS-DCM-007 (SRS version 24); H-15 to H-17 with RC-47 to RC-51 and HZ-5;
  threat model version 10, SOUP list version 19; `measurements/ch35/`; Exercises 35.1 to 35.3.
- Chapter 36, Git and the workflow of a regulated team (CR-0023, ADR 0031): the commit policy
  `tools/commit_policy.json`, checked by `tools/check_commits.py` (TL-46) in CI's job
  document-control from the policy's first commit and by the commit-msg hook; git's own rule for
  trailers; the trace to a change request at the level of a requirement, a hazard and an item;
  the test `tools.commits`; SRS-GIT-001 to SRS-GIT-007 (SRS version 25); threat model version 11;
  `measurements/ch36/`; Exercises 36.1 to 36.3.
- Chapter 37, AI-assisted coding for medical-device software (CR-0024, ADR 0032): the report of
  assisted changes `tools/ai_provenance.py` (TL-47); the commit policy, version 2, with the rule
  `assisted` (an assisted change of product code changes a test or names its tests in a `Tests:`
  trailer); the assistant in the tool list (TL-48, class T3); the test `tools.ai_provenance`;
  SRS-AI-001 to SRS-AI-004 (SRS version 26); the development plan, version 13 (the commit policy
  and AI-assisted development); threat model version 12; `measurements/ch37/`; Exercises 37.1 to
  37.3.
- Appendix A, Software architecture and design: what IEC 62304 asks of an architecture and where
  MiniDAQ meets it, the software items and their boundaries (processes, layers, segregation, what
  class C would add), the interfaces and their versions, the concurrency architecture, the SOUP
  boundaries, the patterns with their decision records and costs, a table of tradeoffs, the
  checks that keep the description true, designing for change and a review checklist; a diagram
  of the boundaries. The book's first appendix (`book/src/appendix/`).

### Changed

- Commit messages: the review line is in the trailer block, with the co-author lines, so that git
  parses it (it was a trailer in none of the 191 commits that carried it); subjects and bodies at
  most 72 characters.
- The architecture description, version 19: the range of decisions in section 12 (ADR 0001 to
  0032, it said 0020) and the slow-control thread in section 6, both found stale while writing
  Appendix A.
- VERSION is 0.9.0-dev (Part IX); the Python packages are 0.9.0.dev0. The SOUP list is version 18,
  with the known-anomaly review for MiniDAQ 0.9.

### Fixed

- The trailer parser of `tools/check_commits.py` and Exercise 36.1 (MDQ-PR-061): git 2.56, on CI's runners,
  does not take the scheme of a URL for a trailer key, and git 2.43 does; both follow the newer
  rule, and the oracle tests leave that case out of the comparison with an older git (CI failed
  on it at df01679 and 0d9b90c).

### Fixed (review of Part VIII)

- `tools/e2e.py`: the sorter's partition left out the out-of-order singles, and the test of the
  equations built its counters without them, so an out-of-order counter off by one failed no check;
  the short damaged-link run of `system.e2e` passed with any check failed but four (MDQ-PR-059).
- `tools/acceptance.py` matched a commit by any prefix, so `--commit` with one character made every
  evidence fresh; it now uses Exercise 33.2's rule, at least 7 characters (MDQ-PR-060).
- Chapter 33: the sorter's partition names the out-of-order singles; the 0.7.0 release record is
  described, not quoted with words it does not contain; the baseline's retaking at 0.8.0 is named.
- Chapter 34: the top hotspot's 500 lines are its size, not lines changed; five commits changed the
  configuration's interface (the exercise counts four); the register maps are Chapter 22's; a
  paragraph on explaining a difference from the release record by interleaved runs, from release
  0.8.0's own deviation (the chapter's prose was 52 words under the 5,000 minimum).
- Release record 0.8.0: the commits after the checked one change the version string, which the
  record's `git diff` command (with `recon`) did not show as empty.

## [0.8.0] - 2026-11-04

Part VIII, the capstone (Chapters 33 and 34), complete. The release record is
`docs/regulatory/releases/0.8.0.md`, with the evidence of `tools/release_checks.sh` and the
acceptance verdict in `measurements/release-0.8.0/`. Two acceptance criteria failed on the
reference machine as it ran that day, the performance gate (ACC-08) and the new latency limit
(ACC-04); the programs of release 0.7.0 failed both the same way on the same machine, so the
release was made with a deviation that the record states and the author approved. CAPA-0001 had
no timing failure in the period.

### Added

- Part VIII begins. Chapter 33, the capstone: the chain end to end. `tools/e2e.py` (TL-40) runs a
  daily-QC point source and a water phantom through `minidaq_send`, the server over UDP, the list
  mode, the sinograms, the corrections and OSEM, with the QC report of Chapter 31; the server's
  records must equal those of the offline reference (`minidaq_sim --link 1`, which models the
  readout link with `quantize_as_on_link`, SRS-SIM-024), every count must balance between the
  stages, and the image must have the phantom's size and be flat. The test `system.e2e` runs a
  short version on every change; the release checks run it in part 3 and now write
  `release-checks.txt` themselves.
- The MiniDAQ 1.0 acceptance specification (`docs/regulatory/verification/acceptance.json`,
  ACC-01 to ACC-09) and `tools/acceptance.py` (TL-41): PASS, FAIL, MISSING or STALE per criterion
  from one output directory of the release checks; only PASS counts.
- The requirements freeze: `docs/regulatory/srs-baseline.json` (SRS version 21) and
  `tools/req_baseline.py` (TL-42, test `docs.baseline`).
- SRS version 22 (SRS-SIM-024, SRS-SYS-006 to SRS-SYS-008, SRS-PERF-022), development plan
  version 12, threat model version 8, CR-0020, ADR 0028; measurements in `measurements/ch33/`;
  Exercises 33.1 to 33.3; chapter text and solutions.
- Chapter 34, the first 90 days with a data acquisition codebase: `tools/survey.py` (TL-43,
  test `tools.survey`, SRS-SVY-001 to SRS-SVY-003 in SRS version 23) puts each software item's
  records (class, hazards, requirements, problem reports) beside its history and lists the
  hotspots and the problems of the item map; CR-0021, ADR 0029, threat model version 9;
  `measurements/ch34/` (the survey and the change coupling of MiniDAQ); Exercises 34.1 to 34.3;
  chapter text and solutions.

### Changed

- VERSION is 0.8.0. The SOUP list is version 17, with the known-anomaly reviews for release
  0.8.0; the requirements baseline is retaken at SRS version 23.
- CI's build jobs install SciPy and Matplotlib, which the daily QC inside `system.e2e` needs
  (MDQ-PR-056); `tools/e2e.py` reports a QC run that wrote no report as a failed check.
- The release checks keep the gate step's build output (MDQ-PR-058).

### Fixed

- `fuzz_calibration`'s oracle expected a rejection whenever an edit had written a NaN, even after
  a later edit overwrote it; it now judges the table it ends with (MDQ-PR-057, found in a CI run
  of the Part VII review that nobody had read).
- The item map claimed two paths that hold no file (`minidaq/src/metrics/`,
  `minidaq/src/processing/count_rates`, both components header-only); found by the first survey
  and removed (CR-0021).
- `minidaq_sim` printed as recorded the single it had simulated past the end of the run
  (MDQ-PR-055, found by the end-to-end accounting).
- The test `cmake.consumer` asks for the minor version of the build it tests, read from VERSION,
  not a fixed `find_package(recon 0.7)` that the 0.8.0-dev build refused (MDQ-PR-054).
- The Python packages' versions follow VERSION: `minidaq_analysis.__version__`, which every QC
  report's environment record names, and both `pyproject.toml` files said 0.7.0.dev0 through
  release 0.7.0 and into 0.8.0-dev. They are 0.8.0.dev0, and a test of `analysis.pytest`
  (SRS-ANA-006) compares them with VERSION (Part VII review).
- Chapter 31 (Part VII review): decoding the whole 1 GiB file takes 3.7 GiB, not 3.8, and why (29
  bytes per record, held twice by the concatenation); the file header is not 32 bytes; nine
  packages besides NumPy for Matplotlib, not eleven; Chapter 32 does not turn on CMake in the
  analysis package; the constancy test's check is the uniformity of p at 0.05; mean resolution
  11.975%; NumPy is four to nine times slower than the compiled loops, and the C++ against Numba
  is told as the measurement found it. Exercise 31.2's test docstring: about 19 counts in each
  top bin, not 6.
- Left by the Part VII review and fixed after its merge: the projector's wheel carries the
  LICENSE (a license file outside `recon/python` was silently left out; it is now a symbolic
  link, and `recon.wheel` checks it); `measurements/ch31/histogram-speed.txt` said the 32-bit
  division explains "about a fifth" of the C++ against Numba difference, where its own numbers
  give 6 to 8 of 10 to 12 ms; Chapter 32's reformatting costs come from a recorded measurement
  (`measurements/ch32/format_cost.py`, 1,883 lines in 308 of 619 files; regrouping includes
  adds 75 lines in 5 files), replacing an unrecorded "more than 2,200 lines in 387 files".

## [0.7.0] - 2026-11-04

Part VII, Python and tooling (Chapters 31 and 32), complete. The release record is
`docs/regulatory/releases/0.7.0.md`, with the evidence of `tools/release_checks.sh` in
`measurements/release-0.7.0/`. CAPA-0001 was not effective again (MDQ-PR-047, MDQ-PR-048,
MDQ-PR-052); its new mechanical check is judged at 0.8.0.

### Added
- Fuzz target `fuzz_calibration` for `config::parse_calibration`, owed by the release record of
  0.6.0: raw text, and edits of a valid table written as the procedure writes it, with the
  reader's acceptance compared with the table's own checks; in `tools/release_checks.sh`.
- Chapter 31 code: the analysis package `analysis/` (CR-0017, ADR 0026, tool TL-33). MDQ-L1
  through a memory map in chunks of whole blocks (`ListModeFile`, `Run`); histograms of a run
  filled chunk by chunk; Poisson maximum likelihood fits by Fisher scoring with bounds and errors
  from the inverse Fisher information; the crystal-ordered time difference for the CTR; rate
  constancy and dip tests; the QC report `minidaq-qc` against a TOML protocol, with exit
  statuses 0, 1 and 2, figures with residuals and a provenance record (SHA-256 manifest,
  environment). `requirements.lock` pins every Python package (tools TL-34 to TL-36); CTest runs
  pytest, mypy (strict) and ruff; CI job `python`. SRS-ANA-001 to 006; hazard H-14 with RC-45 and
  RC-46. `measurements/ch31/` (readers on 1 GiB, Neyman against Poisson, five QC runs, the run
  without time blur, four ways to fill a histogram). Exercises 31.1 to 31.3.
- Chapter 31 text: Part VII's opener and the chapter "The scientific Python package: analysis you
  can defend", with its solutions.
- Chapter 32 code (CR-0018, ADR 0027): `recon::projector` installs as the CMake package `recon`
  (export set, configuration file with `find_dependency(Threads)`, `SameMinorVersion`, component
  `recon_dev`), tested by `cmake.consumer`; workflow presets for every configuration, compilers
  from `cmake/toolchains/`, checked by `docs.presets`; the wheel `minidaq-recon` built by
  scikit-build-core from the main project, tested by `recon.wheel` in CI's job `python`;
  `.clang-format` checked on changed lines by `tools/check_format.py` in the new CI job `format`
  and in `tools/hooks/pre-commit` (also whitespace, e-mail addresses, ruff); gate self-test fault
  `format`. SRS-BLD-001 to 005; tools TL-37 and TL-38; coding standard 5, development plan 11.
  `measurements/ch32/` (configure, clean, no-op and incremental build times). Exercises 32.1 to
  32.3 with the helper `minidaq_cmake_exercise`.
- Chapter 32 text: "CMake and dependency management: the build as an interface", with its
  solutions.

### Fixed
- The analysis fit's numerical derivatives took a step of 1e-6 of the parameter with a floor of
  1e-3, 1.6e-8 ps for a timing mean near zero, and stopped one simulated run's fit with an error
  at its minimum; the step has a floor of 1e-5 of a unit, and a parameter whose error is wider
  than its bounds is an error. Regression test on that run's histogram.
- Exercise 31.3's speed test ran in unoptimized builds from one run (MDQ-PR-047): it skips
  without NDEBUG, takes the best of five runs and asks for 15 times, a measured margin of 94%.
- Exercise 21.3's concurrent snapshot test could finish before its writer started (MDQ-PR-048):
  it waits on a latch for the first event.
- `tools/release_bundle.py` and `tools/test_report.py` could not find the compiler of a build
  configured through a toolchain file (MDQ-PR-049); `tools/repro_check.sh` printed no logs on a
  failed build (`tail -30` with several files).
- ADR 0027 wrote its options as prose, which the ADR linter refuses (MDQ-PR-050): they are a
  numbered list.
- Two packages pinned in `analysis/requirements.lock` had published vulnerabilities
  (MDQ-PR-051, CR-0019): Pillow 13.0.0 (was 12.3.0) and Pygments 2.21.0 (was 2.17.2). The new
  `tools/lock_audit.py` (TL-39) fails for a pin with an advisory, in CI's job `python`.
- Exercise 10.4's speed test also asked for 30 M singles/s, an absolute rate with no margin that
  failed a correct solution in the release checks (MDQ-PR-052): it is checked only when
  `EX_MIN_SINGLES_PER_S` is set; the ratio to the baseline stays.
- The release checks built the starters with Unix Makefiles, under which Exercise 32.3's tests
  skip (MDQ-PR-053): they use Ninja.

### Changed
- `tools/check_changes.py` and `tools/check_tools.py` know the analysis package's pytest names
  (`module::test`); each analysis test carries its own requirement tag.
- CAPA-0001: `tests.waits` also requires every clock read in a test to state its kind (`// clock:
  deadline|speed|measure|data|minimum`) and every thread start to state why its timing does not
  matter (`// threads: joined|started`); all 57 clock reads and 33 thread starts were tagged.
  Six speed tests of the exercises join the CAPA's margin table; gate self-test fault `clocks`;
  coding standard 6.

## [0.6.0] - 2026-11-03

Part VI, calibration, corrections and reconstruction (Chapters 26 to 30), complete. The release
record is `docs/regulatory/releases/0.6.0.md`, with the evidence of `tools/release_checks.sh` in
`measurements/release-0.6.0/`. CAPA-0001 was not effective again (MDQ-PR-045) and is checked at
0.7.0.

### Added
- Chapter 26 code: calibration (CR-0012, ADR 0021). A calibration table per scanner
  (`processing/calibration`) with each crystal's energy curve and channel delay, applied by the
  pipeline's decode stage, with a hold-back in the sort stage so that the time correction makes
  no single late; its file format (`docs/formats/calibration.md`), read with a CRC-32 check,
  the scanner serial and the expiry; configuration schema 1.4 (`calibration`); control API 2.4
  (status field `calibration`, with a per-block photopeak monitor that names drifted blocks); the
  table named in the run record and the list-mode metadata. `minidaq_sim` simulates an
  uncalibrated detector (`--gain-spread`, `--saturation`, `--time-skew`, `--crystal-truth`).
  The calibration procedure `tools/calib` (tool TL-29, numpy only) with acceptance criteria,
  its tests (`tools.calib`) and `measurements/ch26/`. SRS-CAL-001 to 007, SRS-SIM-022; hazard
  H-11 with RC-35 to RC-38.
- Chapter 26 text: Part VI's opener, the chapter "Detector calibration: energy, timing and the
  procedure behind them", Exercises 26.1 (photopeak fit), 26.2 (flood map and crystal lookup
  table) and 26.3 (channel delays by least squares, H), and their solutions. Section 5 of
  `measurements/ch26` measures the photopeak monitor's baseline with a water phantom.
- Chapter 27 code: the inputs of the corrections (CR-0013, ADR 0022). A singles counter in the
  decode stage (`processing/singles_counter`: each crystal's singles in the energy window, each
  block's singles, first and last time) and a `corrections` object in the run record with the
  sorter's windows and window mode, the singles and the prompts and delayeds (MDQ-L1
  specification version 3). `minidaq_sim` gains crystal efficiencies (`--efficiency-spread`,
  `--crystal-seed`), an extended source (`--source-radius`, `--source-length`) and truth
  sinograms of each kind of coincidence (`--truth-sino`). The corrections tool `tools/recon`
  (tool TL-30, numpy only): a list-mode reader, the sinogram binning, component-based
  normalization, randoms from the singles, calculated attenuation, scatter by a model's shape
  scaled to the tails by Poisson likelihood, dead time and decay, and the check of a
  normalization against a run; its tests (`tools.recon`) and `measurements/ch27/`.
  SRS-COR-001 to 003, SRS-SIM-023; hazard H-12 with RC-39 and RC-40.
- Chapter 27 text: the chapter "Corrections: normalization, randoms, scatter, attenuation, dead
  time and decay", Exercises 27.1 (crystal efficiencies from a normalization scan), 27.2 (the
  randoms of every line) and 27.3 (a head outline and the decay of a frame), and their
  solutions.
- Chapter 28 code: the reconstruction (CR-0014, ADR 0023). In `tools/recon` (tool TL-31,
  numpy only): each bin's line (`project.bin_lines`, the lines at a stated radius), Joseph's
  projector with its exact adjoint (`project.Projector`), MLEM and OSEM with the corrections in
  the model and interleaved subsets (`mlem`), and the corrections of Chapter 27 as steps on whole
  runs (`chain`); tests in `tools.recon` and `measurements/ch28/` (geometry from a point source,
  a phantom of hot rods iteration by iteration, MLEM against OSEM, the model without each
  correction, a post-filter). SRS-REC-001 to 003; hazard H-13 with RC-41 and RC-42.
- Chapter 28 text: the chapter "Image reconstruction: from sinogram to image with OSEM",
  Exercises 28.1 (a backprojector that is the adjoint), 28.2 (the corrections in the model) and
  28.3 (ordered subsets), and their solutions.
- Chapter 29 code: the reconstruction's projector in C++ (CR-0015, ADR 0024). The library
  `recon/` (`recon::JosephProjector`, weights on the fly, threads, its GoogleTest tests) and the
  pybind11 module `recon_cpp` with checks of every array; `project.CppProjector` with the numpy
  projector's interface; `tools/test_recon_cpp.py` runs the numpy projector's tests on it and
  compares the two; `measurements/ch29/`. pybind11 3.1.0 as SOUP (SOUP list version 11, tool
  TL-32); option `MINIDAQ_BUILD_RECON_PYTHON` (needs `python3-dev`). SRS-REC-004 to 006; RC-43.
- Chapter 29 text: the chapter "C++ and Python: the projector behind a binding", Exercises 29.1
  (a boundary that checks its arrays), 29.2 (work shared between threads) and 29.3 (is the second
  implementation the same?), and their solutions.
- Chapter 30 code: image quality (CR-0016, ADR 0025). `tools/recon/fbp.py` (FBP with the arc
  correction and the discrete ramp filter) and `tools/recon/quality.py` (widths from a parabolic
  peak and linear interpolation, profiles through a point, regions of interest, contrast recovery,
  background variability, a rule that places the background regions), with the tests
  `ImageQuality` in `tools/test_recon.py`, also run on the C++ projector; `measurements/ch30/`:
  point sources by FBP and OSEM, the hot rods over iterations and filters, six realizations of the
  protocol, and five definitions of a region. SRS-IQ-001 to 004 (SRS-IQ-004 by measurement);
  RC-44; TL-31 extended.
- Chapter 30 text: the chapter "Image quality: resolution, contrast and noise", Exercises 30.1
  (a width that does not depend on the pixels), 30.2 (contrast and noise from regions of
  interest) and 30.3 (acceptance limits and a trend), and their solutions.

### Fixed
- The Chapter 29 library and module in CI: an include that Clang with the runner's libstdc++
  needs, and `-fPIC` without `-pie` for the module in the hardened preset.
- The text of Chapters 22 to 25, from the Part V review (PR #3): the install times of Chapter 25,
  a photopeak value, what `O_SYNC` does, and table layout. The `mmio_bus.cpp` comment on `O_SYNC`
  now says the same.
- The hardened preset builds every Python module as a shared object (`minidaq_as_shared_object`),
  also Exercise 29.1's.
- From the release reviews of 0.6.0: the watchdog test waits for each output it checks
  (MDQ-PR-045); the threat model, version 4, has the calibration tables as a data store
  (MDQ-PR-046); tests for the untaken branches of the coverage review; the hardware description's
  form tests promised at 0.5.0.

### Changed
- Release process: the stress run also repeats the `ServiceManager`, `Health` and `SlowControl`
  tests; code review checklist version 3 (items 4.7 and 5.5); SDP version 10 (a failed CI run is
  investigated job by job); SOUP list version 12; CAPA-0001 checked again at 0.7.0.

## [0.5.0] - 2026-11-03

Part V, hardware interfacing, embedded Linux and networking (Chapters 22 to 25), complete. The
release record is `docs/regulatory/releases/0.5.0.md`, with the evidence of
`tools/release_checks.sh` in `measurements/release-0.5.0/`. CAPA-0004 is closed as effective;
CAPA-0001 was not effective again and is checked at 0.6.0.

### Added
- Chapter 22 code: the front-end boards. A register map specification (`hw/feb.toml`) and its
  generator (`tools/regmap_gen.py`, tool TL-25) writing typed registers
  (`minidaq/hw/feb_regs.hpp`, checked by `docs.regmap`) and `docs/hw/feb-register-map.md`; typed
  register access with compile-time access rules (`minidaq/hw/register.hpp`); a memory-mapped bus
  for UIO and PCI resource files (`MmioBus`); a simulated board (`FakeBoard`); the slow control,
  which keeps the SiPM overvoltage constant and latches board faults with the bias off
  (`SlowControl`); the hardware description and `minidaq_server --hardware`; the service refuses
  to start on boards that are not ready and stops a run on a hardware fault; status field
  `hardware` (control API 2.2). SRS-HW-001 to SRS-HW-010 (SRS version 11), hazard H-10 with
  RC-26 to RC-28, software item `hw`, ADR 0017, CR-0008; unit tests and the system test
  `system.hardware`.
- Chapter 23 code: the receive path's drop counters. The UDP adapter reports `socket_drops`, the
  datagrams the kernel dropped at its socket (`SO_RXQ_OVFL` and `/proc/net/udp`), including those
  after the last datagram of a run, and the integrity verdict counts them as a loss; it also
  reports the host's UDP, softnet and network card counters as changes since the run began
  (`minidaq/net/host_counters.hpp`). Benchmark `bm_udp_receive`; measurements in
  `measurements/ch23/`. SRS-RDO-013 to SRS-RDO-015 (SRS version 12), RC-29, ADR 0018, CR-0009.
- Chapter 24 code: the contract with the boards' firmware. The interface control document
  `docs/hw/icd-feb.md` (ICD-FEB, version 1); register map 1.1 (`status.fifo_empty`,
  `error_flags.fifo_overflow`, `fifo_level`); the slow control checks every board's firmware in
  every cycle (1.2 or a later 1.x), switches the triggers when asked and counts FIFO overflows; the
  service switches the triggers on after the pipeline starts and, at a stop, stops the pipeline only
  once every board has drained or the drain timeout has passed; overflows and drain timeouts are
  losses in the integrity verdict; hardware description 1.1 (`run` timeouts, simulated firmware,
  FIFO rates, fault `stalled_link`); control API 2.3. Measurement `measurements/ch24/`.
  SRS-HW-011 to SRS-HW-015 (SRS version 13), RC-30, RC-31, ADR 0019, CR-0010.
- Chapter 25 code: the platform under MiniDAQ. A platform definition with exact package versions
  (`platform/platform.json`) and its check and SBOM (`tools/platform_check.py`, TL-27); hardened
  systemd units and the other installed files under `packaging/` (checked by `packaging.units`);
  heartbeats in the acquisition service, the control server and the slow control, and a
  watchdog that pings systemd only while every loop beats (`READY`, `WATCHDOG`, `STOPPING`
  without libsystemd); the `FakeBoard` fault `hung_bus`; signed updates into A/B slots with a
  trial, confirmation and rollback that survive a power cut at any step (`minidaq_update`,
  `tools/make_update.py`, TL-28). SRS-PLT-001 to SRS-PLT-011 (SRS version 14), RC-32 to RC-34,
  threats T-39 to T-53, ADR 0020, CR-0011; measurements in `measurements/ch25/`.
- Chapter 25 text, solutions and Exercises 25.1 to 25.4.
- How to use this book: a step-by-step guide to the companion repository, and the way to work on
  a Mac with Apple silicon (an Ubuntu 24.04 arm64 virtual machine).
- Chapter 24 text, Exercises 24.1 to 24.4 and their solutions; the SystemVerilog listing of the
  board's output FIFO (`hw/rtl/feb_out_fifo.sv`) with a self-checking testbench, simulated by the
  test `hw.rtl` where Icarus Verilog is installed (tool TL-26, optional).

### Changed
- The book is a standalone technical book, publishable on Amazon KDP (PR #2): the 10-week
  schedule and the new-job framing are removed from Parts I to IV (a new "How to use this book"
  replaces the schedule); a copyright page; the trim is 8.5 x 11 in, one volume; `book/build.sh
  kdp` builds the paperback interiors with the gutter for their page count, full-wrap covers sized
  to the spine and EPUBs checked by EPUBCheck (workflow `kdp.yml`); the author name is on the
  title page and covers; the figures of Chapters 8 to 12 render at 300 dpi.
- The download page link is near the top of the README.
- The strict JSON reader of the configuration moved to `minidaq/src/config/object_reader.hpp`, to
  be shared with the hardware description; Chapter 6 includes its snippet from there.

### Fixed
- A clang-tidy finding in the snmp parser of Chapter 23 (`bugprone-unchecked-optional-access`),
  caught by the gate self-test on CI; and Exercise 19.5's test compared the host-wide counters of
  Chapter 23 between two replays, which made it fail intermittently.
- `minidaq_server` sent its first watchdog ping before `READY` when the watchdog thread ran first
  (MDQ-PR-037, found by `system.platform` under TSan); the platform SBOM test failed where the
  installed jsonschema cannot validate (MDQ-PR-038).
- Exercise 12.3's trickle test allowed 50 ms of scheduling slack and failed once under
  AddressSanitizer in the release checks (MDQ-PR-039); the slack is now 100 ms.
- Exercise 10.4's speed test asked for exactly twice the baseline, which the reference solution
  exceeds by 25%, and failed once in the release checks (MDQ-PR-040); it asks for 1.9 times.
- An empty `schema_version` was accepted in the acquisition configuration and the hardware
  description (MDQ-PR-042); a board's own overcurrent trip was reported as a measured current
  above the limit (MDQ-PR-043). Both found by the coverage review of 0.5.0, which also added
  tests of the updater's refusals, of a store it cannot trust, and of the board's protection
  flags.
- A board that answered every read and refused every write never latched a fault: the count
  of failed cycles was reset by the reads (MDQ-PR-044, found by the same review).
- `tools/release_checks.sh` runs in four parts of under 45 minutes each, for a machine that
  restarts within the hour (MDQ-PR-041).
- Part IV review (PR #1): Chapter 18 counted eleven properties and 272 unit tests at its tag (ten
  and 273) and gave unit test timings with no record behind them; Chapter 20 dates its count of
  23 tools (Chapter 21 adds a 24th); two layout fixes in the solutions of Chapters 19 and 21.

## [0.4.0] - 2026-10-26

Part IV, testing, verification and quality (Chapters 18 to 21), complete. The release record is
`docs/regulatory/releases/0.4.0.md`, with the evidence of `tools/release_checks.sh` in
`measurements/release-0.4.0/`.

### Added
- Colored front covers for the book and the solutions manual (`book/assets/cover.tex`, TikZ): a
  PET detector ring with lines of response and a glowing hot spot. `book/build.sh` builds them and
  uses them as page 1 of the PDFs and as the EPUB cover images; the solutions manual now has its
  own cover. The old `book/assets/cover.png` is removed.
- The book's download page on GitHub Pages (`.github/workflows/pages.yml`, `book/tools/site.py`):
  the EPUB and the PDF of the book and of the solutions, built on every push to main and listed
  with their SHA-256.
- Chapter 18: unit and component testing. A property-based testing harness in
  `minidaq/tests/support/property.hpp` (choice-sequence shrinking, a fixed seed per test,
  `MINIDAQ_PROP_CASES` for a wider search; ADR 0015) with ten properties of the decoder, the
  unwrapper, the sorter, the tracker and the merger in `test_properties.cpp`; interaction tests of
  the service and its sink with GoogleMock (SRS-CTL-035); a table-driven test of the readout
  header; `tools/coverage.py` (Clang source-based coverage with MC/DC per software item, and the
  uncovered branches of a file); `tools/mutation_test.py` (relational, logical, arithmetic and
  negation mutants of one file); tests for the sorter's surviving mutants; Part IV introduction;
  exercises 18.1 to 18.5 (in C++; 18.1 and 18.2 checked against seeded mutants with the new
  `minidaq_mutation_exercise`, 18.3 only in the coverage build).
- Problem report MDQ-PR-015: the class B item `ctl` has no automated test, found by the coverage
  report; Chapter 19's system tests close it.
- Problem report MDQ-PR-016 (closed): the 0.3.0 release commit failed CI because the release
  record was in no clause of the design file (fixed in 0262322).
- Chapter 19: system tests in `minidaq/tests/system/` (label `system`) that run the shipped
  programs: the control client against the server (exit status, roles, TLS, an impostor server
  that must receive nothing, shutdown on a signal), acquisitions checked against golden data
  exactly and statistically, and the readout link with injected loss, reordering and duplicates;
  `stats.py`, plain-Python statistical tests with their own calibration tests; `tools/soak.py`.
- Problem report MDQ-PR-017 (closed): two runs with the same seed could write different records,
  because singles with equal times split across batches kept their arrival order; found by a
  system test.
- Problem reports MDQ-PR-018 and MDQ-PR-019 (closed): the readout system test counted a packet
  both delayed and duplicated as a late one (`minidaq_send` now reports such packets), and, under
  load, the sequence tracker counted a late copy of a held packet as reordered.
- System test plan (`docs/regulatory/verification/stp.md`), `tools/test_report.py` (the report
  of a run, made by the run), change request CR-0005, the 30-minute soak and the coverage review
  of `ctl` and `server` in `measurements/ch19/`; MDQ-PR-015 closed.
- Exercises 19.1 to 19.5: link accounting, the power of the golden comparison, reading a soak,
  an integration test of batching, and recording and replaying a readout link.
- Problem report MDQ-PR-020 (closed): the readout system tests needed a 4 MiB receive buffer that
  GitHub's runners do not have; the tests now check it and CI sets `net.core.rmem_max`.
- Problem report MDQ-PR-021 (closed): on their first GitHub run the `perf-ab` job found
  `tools/perf_ab.sh` not executable and `tools/repro_check.sh` failed on a program listing that
  did not parse. The listing is now `tools/release_bundle.py programs`, tested, and
  `tools/check_tools.py` fails for a shell script without its executable bit.
- Problem report MDQ-PR-022 (closed): Exercise 5.2's speed test had a fixed 18 ns budget, which a
  GitHub runner missed by 1%. It now requires a third of the time of the starter's algorithm,
  timed in the same run.
- Problem report MDQ-PR-023 (closed): the performance gate passed over benchmarks that reported an
  error, so on CI runners without AVX-512 the AVX-512 kernel went unchecked without a message.
  The gate now lists them, and `tools/perf_ab.sh` stops if the two sides ran different benchmarks.
- Chapter 20: continuous integration for regulated software. `tools/release_bundle.py` (a
  reproducible product archive with split debug information, SBOM, `BUILDINFO.json` and a
  manifest, an evidence archive bound to it by its SHA-256, and their verification, with
  `tools/test_release_bundle.py`); `tools/repro_check.sh` (two builds from two checkouts, compared
  byte for byte; CI job `reproducible-build`); the tool list
  (`docs/regulatory/verification/tools.json`, 23 tools with class, confidence and what shows they
  can fail) and `tools/check_tools.py` (test `docs.tools`, and the runner's tool versions in CI);
  `tools/gate_selftest.py` (one planted fault per gate, workflow `gates`); `tools/perf_ab.sh` (the
  benchmarks of a change and of its parent, interleaved on one CI runner, workflow `perf`); CI job
  `release-package` for release tags; change request CR-0006; exercises 20.1 to 20.5.
- Chapter 21 (code): the flight recorder (`minidaq/core/flight_recorder.hpp`: a ring of 256
  events per thread, seqlock slots, about 33 ns per event, `bm_flight_recorder`); the crash
  report (`minidaq/rt/crash_report.hpp`: signal, address or sender, version, build ID and the
  last events, written with async-signal-safe calls, then the default action and a core dump);
  `minidaq_server --crash-report FILE`; the `diagnostics` command (control API 2.1, observer
  role) and `minidaq_ctl diagnostics [EVENTS]`; trace events from the service, the protocol and
  the readout link; `tools/postmortem.sh` and `tools/core_build_id.py`; the system test of a
  crashed server; requirements SRS-DIAG-001 to SRS-DIAG-005; ADR 0016; change request CR-0007;
  the code review checklist (`docs/code-review-checklist.md`); a root cause analysis in every
  closed problem report from MDQ-PR-019 on (`tools/anomalies.py` checks it); tool TL-24.
- Problem report MDQ-PR-024 (closed): every build since release 0.3.0 reported version 0.3.0,
  because VERSION never moved to 0.4.0-dev; it is 0.4.0-dev now, and `tools/check_version.py`
  (test `docs.version`) fails for a release version outside its release commit. The corrected
  version asked for the SOUP reviews for 0.4, which are recorded.
- Chapter 21 (text): code review with the checklist, reading a core dump with its own build,
  the flight recorder and its measurements, the crash report, root cause analysis (MDQ-PR-019
  worked through), bisecting and diagnosing from data; solutions; exercises 21.1 to 21.5 (a
  review graded against six seeded defects, a postmortem of a recursive parser, a one-writer
  seqlock recorder under TSan, an incident reconstructed from status snapshots, `git bisect run`
  through commits that do not build). Review checklist item 4.5 (combinations of faults).
- Problem report MDQ-PR-025 (closed): Chapter 20's seven listings were written in a syntax the
  book's filter does not implement and were printed as placeholders; the strict book build now
  fails on such a block.
- Problem report MDQ-PR-026 (closed): Exercise 21.5's solution found no result with the CI
  runners' git 2.55. It parsed the messages of `git bisect run`; reading `git bisect log` was not
  enough, because git 2.55 also writes the log's term in quotes (`first 'bad' commit`). It now
  accepts both forms, raises with git's output when it finds nothing, and a test parses both.
- Found by the release checks of 0.4.0, all closed:
  - MDQ-PR-027: two singles of one crystal with one time stamp kept their order of arrival; the
    sorter now orders ties by crystal and then by energy (SRS-SRT-013).
  - MDQ-PR-028: the flight recorder's concurrent snapshot test could finish before its writers
    started; it now waits for them.
  - MDQ-PR-029: `tools/release_checks.sh` ended after the writer benchmark with status 0, so the
    gate, the system tests and the fuzzing never ran (0.3.0 ran them by hand); a guard now fails a
    run that stops early, and the test `tools.release_checks` checks the script.
  - MDQ-PR-030: seven documents changed without a new version, and CI's document-control job
    skipped its check without a release tag; it now falls back to the last release record's commit.
  - MDQ-PR-031: the architecture (version 8) and the threat model (version 2, the crash report
    store T-35 to T-38) now describe the diagnostics of Chapter 21.
  - MDQ-PR-032: the stress run passed with a failed test in its output (its status was the
    output filter's); it exits with ctest's status, tested in `tools.release_checks`.
  - MDQ-PR-033: eighteen test waits of 5 or 10 s were too short under ThreadSanitizer and load;
    every wait uses `test_support::patience`, now 60 s.
  - MDQ-PR-034: Exercise 5.2's speed test asked for exactly three times the starter's speed and
    failed on a runner at 2.99; it asks for twice, and the exercise's goal stays three times.
- `tools/release_checks.sh OUT FUZZ_SECONDS PART` runs part 1 (builds and tests, about 50
  minutes) or part 2 (gate, system tests, soak, fuzzing, about 90 minutes) on the same commit,
  for a session that cannot hold the whole run; part 2 refuses another commit than part 1's.

### Changed
- The book is retitled *Detector to Diagnosis: Building Regulated Medical Imaging Software in
  Modern C++* (covers, title pages, EPUB and PDF metadata, running heads, the download page, and
  the output files `detector-to-diagnosis-*`). The text no longer names a particular scanner or
  manufacturer: questions for the team ask about "your scanner", and Chapter 13 explains the 510(k)
  of a brain PET scanner without citing one product's clearance. The build's environment variables
  are `BOOK_DATE`, `BOOK_REPO_ROOT`, `BOOK_DIAGRAM_DIR`, `BOOK_STRICT` and `BOOK_LISTING_TAG`.
- The control API is 2.1 (`diagnostics`); an observer may use `diagnostics` as well as `status`
  (SRS-SEC-003). SRS version 9, development plan version 8, SOUP list version 6.
- The `coverage` preset uses Clang source-based coverage with MC/DC instead of gcov, and builds
  the exercises.
- SRS version 7: SRS-CTL-035, and SRS-SRT-007 states the delay's upper limit of 1 ms, which the
  sorter enforced and no requirement stated (found by mutation testing).
- SDP version 5: the wide property search and the structural coverage review of changed class B
  files are verification activities of each release; `tools/release_checks.sh` runs both and
  checks Exercise 18.3 in the coverage build.
- SDP section 8: a release is tagged and packaged only after CI on the release commit is green.
- `CoincidenceSorter::config()` removed: no code called it (found by the coverage report).
- SRS version 8 adds SRS-CTL-044 (the server's `--config` at start-up), found by the coverage
  review. SDP version 6: system tests in every change; the system test report and the soak in each
  release (`tools/release_checks.sh`).
- `packets_reordered` counts only packets that are used (MDQ-PR-019). The Chapter 10 exercises
  give their sorters singles with ties in crystal order, as MiniDAQ's sorter now takes them.
- The coincidence sorter takes singles with equal times in crystal order (SRS-SRT-013), so its
  output no longer depends on where the pipeline cuts its batches.
- SRS version 8: SRS-CTL-040 to SRS-CTL-043 (the client and the server program), SRS-SYS-001 to
  SRS-SYS-005 (system requirements), SRS-SRT-013.
- `tools/coverage.py` runs the system tests too, so the programs they start are measured.
- `tools/coverage.py` keeps the raw and merged profiles in the build directory, not with the
  report.
- `tools/coverage.py` lists a shipped item that no test runs as "not run by any test" instead of
  leaving it out of the table (it hid the item `server`); MDQ-PR-015 covers `server` too.
- The `hardened` preset, the shipped build, has debug information and maps source and build
  paths to relative ones (`MINIDAQ_REPRODUCIBLE`); exercise tests find fixtures through
  `MINIDAQ_EXERCISE_TESTS_DIR` instead of `__FILE__`.
- CI runs `ctest --output-on-failure`. The `perf` workflow compares each change with its parent
  on a GitHub runner instead of waiting for a self-hosted runner (MDQ-PR-014).
- SDP version 7 (tool list, reproducibility, gate self-test, performance A/B and the release
  package as checks); SOUP list version 5; design file clause 4.1.6.
- `tests/test_perf_gate.py` of Exercise 5.3 also tests `tools/perf_gate.py` (test
  `tools.perf_gate`).

## [0.3.0] - 2026-10-25

Part III, medical device software standards (Chapters 13 to 17), complete and reviewed. The
release record is `docs/regulatory/releases/0.3.0.md`, with the evidence of `tools/release_checks.sh`
on the released commit in `measurements/release-0.3.0/`.

### Added
- Chapter 13: the regulatory file in `docs/regulatory/` starts with the intended-use
  statement (`intended-use.md`), the regulatory context for the EU, the US and Switzerland
  (`regulatory-context.md`) and the standards map (`standards-map.dot` and `.svg`);
  `tools/check_regulatory.py` and the test `docs.regulatory` keep them complete and their
  links valid; Part III introduction; exercises 13.1 to 13.4 (all in Python: the standards
  map, a change brief, a model of the MDR classification rules, the vigilance clocks).
- Chapter 14: IEC 62304. `docs/regulatory/srs.md` defines all 114 software requirements
  (112 verified by test, 2 by measurement), checked by `tools/req_lint.py` (test `docs.srs`);
  `tools/trace_matrix.py` generates `docs/regulatory/trace-matrix.md` and fails on any gap
  (test `docs.trace`); `docs/architecture/software-items.json` classifies every software item,
  checked by `tools/check_items.py` (test `architecture.items`); architecture description
  version 5 (items, safety classes, segregation); SOUP list version 2 with the known-anomaly
  review of nlohmann/json 3.11.3 against the 3.12.0 release notes, checked against the build's
  pins by `tools/check_soup.py` (test `docs.soup`); problem reports and the generated
  known-anomalies list (`tools/anomalies.py`, test `docs.anomalies`); the software development
  plan `docs/regulatory/sdp.md`; exercises 14.1 to 14.6 (all in Python).
- Chapter 15: ISO 14971. The software part of a risk management file in
  `docs/regulatory/risk/`: the risk management plan, the criteria and nine hazards with
  twenty risk controls (`hazards.json`), an FMEA of the coincidence sorter and a fault tree
  of silent data loss; `tools/check_risk.py` (test `docs.risk`) checks them against the SRS,
  the tests and the software item classification. The acquisition service reports an
  integrity verdict (`assess_integrity`) in its status and in every run record, and records
  the loss counters of an incomplete run in the audit trail. Seven new requirements
  (SRS-CTL-030 to 032, SRS-OUT-011, SRS-OUT-012, SRS-FMT-013, SRS-SRT-012), ten new or newly
  tagged tests, and a risk-control column in the trace matrix; exercises 15.1 to 15.5 (15.2 in
  C++, the others in Python).
- Chapter 16: ISO 13485. The design and development file `docs/regulatory/qms/design-file.json`
  (18 clauses, 13 controlled documents) with `tools/design_file.py` (test `docs.design_file`;
  `--since` the last release tag in `ci/run_all.sh` and the CI job `document-control`); every
  controlled document has a version and a history table. Change control in
  `docs/regulatory/changes/` (procedure, template, CR-0001 to CR-0003) checked by
  `tools/check_changes.py` (test `docs.changes`); CAPA in `docs/regulatory/capa/` (procedure,
  template, CAPA-0001 and CAPA-0002) checked by `tools/check_capa.py` (test `docs.capa`); the
  internal audit report of 2026-10-25 with four nonconformities and two observations;
  `tools/stress_tests.sh`, `minidaq/tests/unit/eventually.hpp`, coding standard rule 5.5 and the
  test `tests.waits`; problem reports MDQ-PR-010 to MDQ-PR-012; exercises 16.1 to 16.5 (all in
  Python).
- Chapter 17: cybersecurity. The threat model in `docs/regulatory/security/` (data flow
  diagram, 34 STRIDE threats in `threats.json`, an attack tree, environment assumptions, gaps
  and vulnerability management), checked by `tools/check_threats.py` (test `docs.threats`).
  Token authentication with observer and operator roles and optional TLS 1.3 for the control
  API (`control/access`, `control/tls`, ADR 0014, CR-0004): tokens stored as SHA-256 hashes and
  compared in constant time, roles that fail closed, a verifying client, secure defaults (a
  start-up token readable only by its user, no unauthenticated start without `--no-auth`, TLS
  and tokens beyond loopback, a 10 s authentication deadline); `minidaq_ctl new-token`.
  Requirements SRS-SEC-001 to 009 with twelve tests, including the effectiveness tests of the
  new risk controls RC-21 to RC-25; the protocol fuzzer checks that no command succeeds
  without its role. OpenSSL as platform SOUP (SOUP list version 4, with a review of the
  package's 44 security updates) and as a component of the SBOM with its distribution package
  URL; the CI job `vulnerability-scan` (Grype v0.120.1) with `tools/vuln_triage.py` and
  `docs/regulatory/security/vulnerability-triage.json` (CycloneDX VEX states; test
  `tools.vuln_triage`); `SECURITY.md`; exercises 17.1 to 17.5 (17.2 and 17.5 in C++).
- `tools/release_checks.sh`: the release checks of the SDP in order on one clean commit, one
  evidence file per check, a failure when a check fails or cannot run; it includes the
  performance regression gate and checks the exercise starters one by one in a `Release` build.

### Changed
- After an independent review of Parts I to III: a front-matter section "How to use this book"
  with the one 10-week schedule, its weeks and its hours (core path about 110 hours, everything
  about 290 hours for Chapters 1 to 17), which every chapter now refers to; the chapters' own
  week statements contradicted each other and the schedule was nowhere in the book. Wording that
  referred to the book's internal outline ("the plan's question") is rephrased in Chapters 6, 10,
  11 and 17 and in seven exercise READMEs. Quotations in Part I and Chapters 2 and 3 are corrected.
- Control API 2.0 (CR-0004, ADR 0014): a connection authenticates with `auth` before any
  command but `hello`; new error codes `unauthenticated` and `forbidden`; `hello` reports
  `auth`; 1.x clients are refused with `unsupported_api`. `minidaq_server` gains `--tokens`,
  `--tls-cert`, `--tls-key` and `--no-auth`, `minidaq_ctl` gains `--token-file` and `--tls-ca`.
- Hazard H-08 closed (S2/P2) and MDQ-PR-008 closed; `minidaq_ctl` reclassified from class A to
  B; new software item `access`; architecture description version 7, SRS version 4, regulatory
  context version 3.
- Control API 1.1 (CR-0003, ADR 0013): the status's top-level fields are listed in
  `status_fields`, and SRS-CTL-033 with `ControlProtocol.StatusFieldsMatchTheApiVersion` keeps the
  list true; `minidaq_ctl` sends 1.1, and 1.0 clients keep working.
- nlohmann/json 3.12.0 (CR-0002), with a new known-anomaly review in the SOUP list; MDQ-PR-005
  closed. Its evaluation rested on a wrong cause, now corrected.
- SDP version 3 states the review that MiniDAQ actually does (CAPA-0002) and adds the stress run,
  change requests, CAPA and document control to the verification table.
- Requirement tags added to `Config.TypesAndRangesAreCheckedAndAllErrorsReported`
  (SRS-CFG-004), `RtProfile.RejectsBadInputWithLineNumbers` (SRS-RT-001) and
  `Realtime.InvalidCpuIsAnError` (SRS-RT-002).

### Fixed
- The sorter's FMEA found that nothing required how `take_winner_of_goods` breaks a tie
  between pairs of equal summed energy; the existing rule (the earlier pair) is now
  SRS-SRT-012 with a test.
- The decoder's invalid words were counted only as "filtered", like singles outside the energy
  window; the integrity verdict counts them as a loss, and SRS-FMT-013 requires the counter.
- `FastSorter.FastEnough` (Exercise 10.4) measured the two sorters in separate blocks, so a
  slow spell of a shared machine could fail it; it now takes the best of seven interleaved runs.
- Seven tests asserted after a fixed sleep or on a throughput that depends on the test's own
  thread (CAPA-0001); under load the ThreadSanitizer build failed two of them. They now wait for
  their condition, and the stress run passes 100 repetitions.
- The architecture description still said control API 1.0, nlohmann/json 3.11.3 and ADRs 0001
  to 0012 after Chapter 16; corrected in version 7.
- `docs.changes` failed in every GitHub build job since Chapter 16: the jobs checked out only
  the last commit, so the commits that implemented change requests name were missing. The
  build jobs now fetch the full history.
- The first vulnerability scan reported nothing, which a scan that matches nothing also does.
  The job now scans a control SBOM with the original noble OpenSSL package and fails if that
  finds nothing.
- One request from a client that had not authenticated, `{"cmd":"auth","token":5}`, ended
  `minidaq_server`: `json::value()` throws when the key holds another type (MDQ-PR-013, found by
  the CI fuzz job). The token is read only when it is a string. Because the same cause had ended
  the configuration reader in Chapter 7 (MDQ-PR-001), CAPA-0003 adds rule 3.5 of the coding
  standard (version 3), requirement SRS-CTL-034 (SRS version 5) and the test
  `ControlProtocol.EveryFieldOfEveryTypeIsAnswered`, which sends every field of a request with
  every JSON type on every change.
- The Part III introduction described Chapters 16 and 17's additions to MiniDAQ too briefly.
- Review nits: Chapter 1's counter-wrap story and `-Wdangling-reference` (on GCC 13.3 it comes
  with `-Wextra`, not `-Wall`, measured); Chapter 4 shows the arithmetic of the 110 ms; Chapter 8
  explains that the simulator's photofraction is the full-energy fraction, not the photoelectric
  fraction; Chapter 11 cites NEMA NU 2-2024 as the current edition; Chapter 13 states how a
  brain PET scanner is cleared by 510(k) and CE marked under the MDR, with sources;
  Chapter 14 says that requirement counts are those at each chapter's tag; Chapter 16 explains
  ten versus thirteen controlled documents; Chapter 17 states forward secrecy and SNI exactly.
- The performance budget and SRS-PERF-020's verification still quoted 86 M words/s for the
  whole pipeline, measured before Chapter 10 made the pair stage the coincidence sorter; it runs
  at 37.9 M words/s, 3.8 times the requirement (MDQ-PR-014). The regression gate in
  `perf.yml` had never run: it needs a self-hosted runner the repository does not have.
  CAPA-0004: performance budget version 2, SRS version 6, the `BM_Pipeline` baseline replaced,
  the gate in the release checks (SDP version 4). Chapter 5 tells the story.
- Two exercise starters (5.2 and 10.4) passed every test in a build without optimization,
  because their only failing test measures speed and skips itself there; the release checks
  build the starters as `Release`.
- MDQ-PR-006's decision said Chapter 15 would decide it; the release review did.

## [0.2.0] - 2026-10-25

Part II, PET physics and data acquisition (Chapters 8 to 12), complete and reviewed.

### Added
- Chapter 8: `minidaq/sim/physics.hpp` (Compton kinematics, Klein-Nishina shape, water
  attenuation from the NIST table, ray geometry); `DetectorSimulator` (Poisson decays in a
  point or cylinder source, non-collinearity, Compton scatter in a water phantom, a crystal
  ring with depth of interaction, photofraction, energy and time blur, threshold,
  time-ordered output with ground truth per single); `count_coincidences`, a reference
  counter by truth; the tool `minidaq_sim`; figure script
  `book/tools/figures/ch08_energy_spectrum.py`; exercises 8.1 to 8.5 (8.1 and 8.2 in
  Python).
- Chapter 9: readout packet format MDQ-R1 (`minidaq/format/readout_packet.hpp`) with a
  field-by-field parser, serial-number arithmetic and `SequenceTracker` (in-order delivery
  within a window and a hold time; every packet delivered, lost, stale or rejected; resync on
  a source restart); `sim::Packetizer` and `sim::LinkFaults` (reproducible loss, reordering,
  duplication); `control::UdpDetector` (non-blocking `recvmmsg`, reports the receive buffer
  the kernel granted); `DetectorPort::counters()` and `detector_counters` in the status
  report; configuration schema 1.1 with `source.type` `"udp"`; the tool `minidaq_send`; the
  configuration `udp-loopback.json`; fuzz target `fuzz_packet`; loopback measurements
  (`measurements/ch09/`); ADR 0009; figure script `ch09_time_walk.py`; exercises 9.1 to 9.5
  (9.4 and 9.5 in Python).
- Chapter 10: `processing::CoincidenceSorter` (fixed or per-single windows; kill all, take
  all goods, take the winner of goods and keep if only one good; energy, sector and
  field-of-view gates; a delayed window; eleven counters with an accounting identity; the
  same output for any chunking) and `processing::StreamMerger` (k-way heap merge released by
  a watermark, time markers, `max_skew`, late and out-of-order counters, deterministic
  ties); configuration schema 1.2 with a `sorter` section; the sorter's counters in the
  status report; `minidaq_sim` options `--mode`, `--policy`, `--delay`, `--sectors`, `--fov`
  and a report classified by truth; validation against truth from 1 to 40 MBq
  (`measurements/ch10/validation.txt`); benchmark `bm_sorter`; fuzz target `fuzz_sorter`;
  ADR 0010; figure scripts `ch10_windows.py` and `ch10_policies.py`; exercises 10.1 to 10.6
  (10.6 in Python).
- Chapter 11: `sim::DeadTime` (non-paralyzable or paralyzable dead time per block or per
  crystal, optional pile-up, events released in time order, the same output for any
  chunking) with the analytical `recorded_rate` and `true_rate`; `CountRates` (prompts,
  scatter fraction, NECR for a given k); `sim::ReplaySource` (a recorded stream looped in
  time order at a chosen rate); `minidaq_sim` options `--deadtime`, `--tau`, `--pileup`,
  `--deadtime-unit`, `--nema` and a `countrate` line; `minidaq_latency` options `--words` and
  `--speed` and a per-stage utilization table; measurements `countrate`, `windows`,
  `frontend` and `bottleneck` (`measurements/ch11/`); ADR 0011; figure scripts
  `ch11_deadtime.py`, `ch11_countrate.py` and `ch11_windows.py`; exercises 11.1 to 11.5
  (11.3 to 11.5 in Python).
- Chapter 12: CRC-32 (`minidaq/core/crc32.hpp`, slicing-by-8 with a bytewise reference) and
  shared little-endian loads and stores (`minidaq/core/byte_io.hpp`); the list-mode format
  MDQ-L1 (`minidaq/format/list_mode.hpp`: versioned header with JSON metadata, blocks of
  16-byte records with header and payload CRCs, tags, `BlockWriter`, a resynchronizing
  `Reader`) and its specification `docs/formats/mdq-l1.md`; `processing::Histogrammer`
  (`lor_bin`, uneven radial positions, SSRB, TOF bins, delayeds apart, Michelogram,
  Interfile-style header); `control::FileOps` and `control::ListModeSink` (encoding on the
  writer thread, an I/O thread, a buffer pool with backpressure, rotation, fsync policies
  `none`, `close` and `interval`, `.part` files renamed without replace, faults, a run
  record `<prefix>-<run>.run.json` with the service's final status); configuration schema
  1.3 with an `output` section; `sink_counters` in the status report; the tool
  `minidaq_listmode` (`info`, `verify`, `sino`); `minidaq_sim` options `--centre`,
  `--listmode`, `--max-file-mb` and `--fsync`; benchmarks `bm_listmode` and
  `writer_throughput`; fuzz target `fuzz_listmode` and a corpus written by an independent
  Python implementation; measurements `writer`, `crash`, `sinogram` and `bm_listmode`
  (`measurements/ch12/`); ADR 0012; figure scripts `ch12_sinogram.py` and `ch12_writer.py`;
  exercises 12.1 to 12.5 (12.2, 12.4 and 12.5 in Python).

### Changed
- `CoincidenceSinkPort` gains `close(run_record)` and `counters()`; the service closes the sink
  when the stages have drained, and a sink that cannot make the run durable ends it in a fault.
- ADR 0007 (list-mode file format, proposed) is superseded by ADR 0012.
- The architecture description, the component diagram and the performance budget describe
  the list-mode writer.
- The pipeline's pair stage is the coincidence sorter instead of a placeholder that paired
  consecutive singles. Configuration files of schema 1.0 and 1.1 remain valid but now get the
  sorter's defaults: a 435 to 585 keV energy gate, a delayed window at 100 ns, kill all and a
  minimum sector difference of 1. Coincidence counts from earlier versions are not
  comparable.
- `PipelineConfig::coincidence_window` is replaced by `PipelineConfig::sorter`.
- Solutions manual: chapter titles no longer repeat "Chapter N:" before the chapter number
  the layout already prints.
- CI uses `actions/checkout@v5` (Node.js 20 is deprecated on GitHub's runners).
- The configuration schema test walks nested objects of the JSON Schema document.
- Chapter 6's component diagram is frozen in the book (`book/src/diagrams/`); the live
  diagram in `docs/architecture/` now shows the UDP readout.

### Fixed
- `minidaq_latency` let an exception escape `main` and failed `clang-tidy`
  (`bugprone-exception-escape`, `modernize-use-auto`); exceptions are now caught and
  reported.
- `test_replay_source.cpp` reused the requirement IDs SRS-SIM-010 and 011 of the physics
  tests; the replay source's requirements are SRS-SIM-020 and 021.
- `clang-tidy` in CI failed on every file: newer CMake versions scan C++20 sources for
  modules and write `@modmap` arguments into `compile_commands.json`.
  `CMAKE_CXX_SCAN_FOR_MODULES` is off (MiniDAQ uses no modules).
- `Pipeline.DropPolicyCountsEveryLostWord` depended on a slow sink being slower than the
  source, which a fast GitHub runner broke in the debug build; the sink now stalls until
  the source has read everything.
- `PacedSource.NeverDeliversAheadOfTheClock` failed in the ThreadSanitizer build on a
  GitHub runner, which could not generate 1 M words/s under instrumentation; the test now
  paces at 200 k words/s and checks the same two bounds.
- Exercise 9.3 built `std::normal_distribution` with a standard deviation of zero for an
  ideal clock, which the standard does not allow; the hardened build's library assertions
  caught it. Zero jitter now draws nothing.
- `AcquisitionService::start` created the new run's detector before releasing the previous
  one, so a second run on the same UDP port failed with "address already in use"; the
  previous run's pipeline and ports are now released first.
- Configuration validation of the detector simulator accepted NaN in several fields.
- Coincidence sorter (found before release): per-single windows with take all goods emitted
  a pair twice, once from each opener's window; a per-single window now pairs its opener
  only. The delayed window's winner of goods now compares summed energy, as the prompt
  window does.
- `clang-tidy` asked for the energy gate in De Morgan form, which would let NaN energies
  through; the NaN-safe form stays, with a documented suppression.
- A 0.6 pt overfull table in the Chapter 5 solutions.
- Part II review: wrong cross-references in Chapters 10 to 12 (randoms correction is
  Chapter 27, the crystal position table Chapter 1, the latency histogram Chapter 4, the
  stated assumptions Chapter 5's performance budget); Chapter 10 explains why the sorter's
  energy window is narrower than Chapter 8's counter.
- Six test files used `std::find`, `std::min`, `std::equal` or `std::fill` without
  `<algorithm>`, which broke the Clang builds on GitHub's runners.
- The README promised a `python/` package that arrives in later Parts; it now lists the
  measurements directory and the command-line tools.

## [0.1.0] - 2026-10-24

Part I, Modern, low-latency C++ (Chapters 1 to 7), complete and reviewed.

### Added
- Chapter 1: core types (`Quantity`, `Picoseconds`, `KeV`, `CrystalId`, `Single`,
  `Coincidence`), `minidaq::Expected`, constexpr geometry, raw16 parser; exercises 1.1 to 1.6;
  CMake presets, sanitizer builds, CI workflow; book build pipeline (Pandoc, XeLaTeX, EPUB).
- Chapter 2: MDQ-P1 packed 64-bit single, `TimeUnwrapper`, zero-allocation `StreamDecoder`,
  allocation-counting test binary; Google Benchmark (pinned) and benchmarks `bm_latency`,
  `bm_layout`, `bm_alloc`, `bm_false_sharing`, `bm_decode`; exercises 2.1 to 2.6.
- Chapter 3: `SpscRing`, `MpmcQueue` (Vyukov), `Channel`/`Batch`, `Backoff`, `StageStats`
  (with separate dropped and filtered counts), five-thread `AcquisitionPipeline` with block/drop
  entry policy and drain-on-stop, `SyntheticSource`; memory-model litmus tests; benchmarks
  `bm_spsc` and `bm_pipeline`; exercises 3.1 to 3.6; `tsan` preset in `ci/run_all.sh` and CI.
- Chapter 4: `LatencyHistogram` (log-linear, fixed memory, single writer, `count_at`),
  `monotonic_ns()`, real-time helpers (`minidaq::rt`: pinning, scheduling, timer slack, stack
  prefault, `mlockall`, per-thread page faults, profile files), `PacedSource` with `due_ns` and
  `behind`, pipeline real-time profile applied before `start()` returns, per-stage and
  end-to-end latency histograms, `max_batch_delay`, `due_time_ns`; tools `minidaq_jitter` and
  `minidaq_latency`; profiles `default`, `rt-pin`, `rt-fifo`; benchmark `bm_histogram`;
  exercises 4.1 to 4.6; raw measurements under `measurements/ch04/`.
- Chapter 5: energy window filter `minidaq::filter_energy` with branchy, branchless, AVX2 and
  AVX-512 kernels, run-time SIMD dispatch (`simd_kernel`) and the branchless kernel as the
  measured default (`best_kernel`); `TimeOrder`
  function object; benchmarks `bm_energy_filter` and `bm_sort`; `profile` preset (frame
  pointers); tools `flamegraph.sh`, `perf_suite.sh` and `perf_gate.py` (5% threshold with an
  exact Mann-Whitney test); `perf` workflow for a self-hosted runner and the baseline
  `benchmarks/baseline/book-vm.json`; `docs/performance-budget.md`; compiler-flag experiment
  (`measurements/ch05/flags/`); exercises 5.1 to 5.5 (5.3 in Python, run by CTest).
- Chapter 6: library `minidaq_control` with the configuration model and validating reader
  (all errors with JSON Pointer paths, unknown keys with suggestions, `schema_version` rules),
  the table-driven acquisition state machine (ordered listener calls without holding the state
  lock), ports (`DetectorPort`, `CoincidenceSinkPort`, `AuditSink`) and adapters (simulated
  detector, counting sink, JSON Lines audit log), `AcquisitionService` with a monitor thread,
  and the control protocol 1.0 (newline-delimited JSON over TCP, `LineFramer`, `poll` server);
  applications `minidaq_server` and `minidaq_ctl`; configurations `default.json` and
  `short-run.json`; `histogram_interval.hpp` and `recent_latency_ns` in status; the run faults
  on out-of-order singles; nlohmann/json 3.11.3 (control plane only); `docs/architecture/`
  (architecture description v1, diagrams, state table, configuration JSON Schema, layer rules)
  and ADRs 0001 to 0007; `tools/check_layers.py` as the test `architecture.layers`; preset
  `gcc-cxx23` (C++23, `std::expected`) in `ci/run_all.sh` and CI; exercises 6.1 to 6.5 (6.1
  and 6.3 in Python).
- Chapter 7: curated `.clang-tidy`, `tools/cppcheck-suppressions.txt` and
  `tools/static_analysis.sh` (library and applications at zero findings);
  `minidaq/core/parse_number.hpp` (strict number parsing); libFuzzer targets for the decoder,
  raw16, configuration and control protocol with seed corpora, CTest smoke runs (label
  `fuzz`) and the `fuzz` preset; `cmake/Hardening.cmake`, the `hardened` preset,
  `tools/check_hardening.py` as the test `build.hardening`, ADR 0008 and measurements under
  `measurements/ch07/`; `tools/make_sbom.py` (CycloneDX 1.5, reproducible) with vendored
  schemas and the test `tools.sbom`; `docs/regulatory/soup-list.md`; `docs/coding-standard.md`;
  CI jobs `static-analysis`, `fuzz-smoke` and `sbom`, the `hardened` preset in the matrix and
  in `ci/run_all.sh`, and a CodeQL workflow; `JsonLinesAuditLog::failed_writes()`;
  exercises 7.1 to 7.5 (7.3 in Python).
- Chapter 2 (Part I review): worked example on the layout of per-stage counters, and
  common-mistakes boxes for allocation and false sharing.
- Code listings can include Graphviz files from the repository (`{.dot include=...}`).
- Book build fails when a code block's attributes are not parsed (they would otherwise
  render as raw text).

### Changed
- `tsan` preset builds at `-O0`: with Clang 18 at `-O1` and above, TSan did not instrument
  loads from a stack object and missed a seeded race (documented in Chapter 3).
- `to="=}"` in listing includes matches the closing line at the indentation of the `from`
  line, not the first inner brace.
- Release presets use `-O2` explicitly (CMake's default Release is `-O3`).
- Exercise starters build with warnings but without `-Werror` (`minidaq::warnings_no_error`).
- Pipeline stage loops no longer assign inside `if` conditions; `std::stop_token` and
  `PipelineConfig` are passed by `const&`; classes that delete copying also delete moving.
- The `fuzz` preset builds the exercises too (for Exercise 7.2's fuzz target).
- PDF: long inline code may break after `_`, `/`, `.`, `,`, `(` and `::`
  (`book/filters/breakable-code.lua`); Part I no longer has lines in the margin.

### Fixed
- `parse_config` terminated the program on a number too large for a `double` (`6e688`):
  nlohmann/json reports it as `out_of_range`, and only `parse_error` was caught. Found by the
  configuration fuzzer.
- The `rt_profile` path from a control client was read with `std::ifstream`: `/dev/zero` read
  until memory ran out and a FIFO blocked the control thread. It is now opened first and
  checked through the descriptor (regular file, at most 64 KiB).
- Command-line numbers were parsed with `atoi`/`atof`/`atol` in all four programs:
  `--port 70000` listened on port 4464 and `--port abc` on a random port. They are now parsed
  strictly and range-checked.
- The audit trail ignored `fwrite`/`fflush` failures, so a full disk lost records silently;
  failures are counted and `minidaq_server` exits with status 1 if any record was lost.
- `minidaq_ctl` terminated on a response without a `status` object; it now reads with a JSON
  Pointer, rejects responses that are not objects, and catches exceptions in `main`.
- `ControlServer::start` did not check `eventfd` and `getsockname`.
- `LatencyHistogram` accepted any `sub_bucket_bits`; values of 64 or more made a shift
  undefined. It is clamped to 1 to 20.
- Sort stage passed `time_order` as a function pointer, which GCC at `-O2` did not inline: the
  sort stage is 3 times and the pipeline at batches of 4,096 2.5 times faster with `TimeOrder{}`.
- End-to-end latency was measured from when the source read a batch's first word, which hid
  the source's own stalls (coordinated omission); it is now measured from the due time when the
  source provides one, and `minidaq_latency` reports the backlog next to drops.
- cyclictest baseline in Chapter 4: `--policy=other -p0` runs at `SCHED_FIFO` 2; the normal-policy
  runs were repeated with `--policy=other` and no `-p`.
- Chapter 2 overstated the cost of a page fault ("several microseconds"); measured 1.5 µs.
- Listing of `EnergyWindowStage` in the Chapter 2 solutions stopped at an inner `};`.
- Exercise 2.3 allocation test is skipped under TSan as well as ASan (both replace `operator new`).
- Removed `-Wnull-dereference`: GCC 13 reports false positives inside libstdc++ at `-O2`.
- Chapter 4 promised "an asynchronous log" for the pipeline in Chapter 6; the text now
  describes what Chapter 6 does (stages count, a monitor thread reports).
- Chapter 3 called 10 M singles/s "a peak scanner rate"; it is the working rate, and the
  pipeline's 33 M words/s is barely above Chapter 2's high-activity estimate of 30 M singles/s.
  Its decode rate (230 to 260 M words/s) is now marked as a different setup from Chapter 5's
  benchmark (330).
- `minidaq_ctl --help` printed a connection error instead of the usage.
- Exercise test labels: only the variant (`starter`/`solution`) is used as a CTest label.
- EPUB: Graphviz DOCTYPE stripped and SVG files renamed from `.svgz` so epubcheck passes.
