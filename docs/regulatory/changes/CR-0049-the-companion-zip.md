# CR-0049: The companion zip

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-29, by the software lead |
| Source | improvement: roadmap 3.0.0, section "The deliverable" (one companion zip for MiniDAQ and the exercises) |
| Decision | approved, 2026-11-29, by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23) |
| Commits | d2e304c |

## Description

The book ships with one companion zip, `detector-to-diagnosis-companion-VERSION.zip`, that a
reader unpacks on a clean Ubuntu 26.04 machine to build MiniDAQ and do the exercises, without
cloning the repository:

1. A tool, `tools/companion_zip.py`, makes the zip from a commit or a tag with the semantics of
   `git archive` (tracked files only), reproducibly: sorted entries, the commit's time on every
   entry, fixed modes (0644, 0755 for files git records executable, 0755 for directories), no
   extra fields, a symbolic link stored as a copy of its file. The same tag gives the same
   bytes. `verify` checks a zip's layout; `contents` lists what it would hold.
2. Its content: every tracked file except `book/` (the book's sources) and `measurements/` (the
   release evidence, 33 MB, not needed to build or to do the exercises), except the files under
   them that a test or an exercise reads, which `tools/companion/include.txt` names (today the
   four recorded soaks that `tools.soak_ab` splits). At the root, `COMPANION.md`, made from
   `tools/companion/COMPANION.md`, states the version and commit, what is inside, the toolchain
   to install (the packages of the README and of *How to use this book*), the build, the unit
   tests, a first session and a starter.
3. The tree in the zip configures and passes its tests with no `.git` and no `book/`:
   - the `book.*` tests are added only where `book/tools` exists;
   - the checks of the repository as a whole, which read the git history or the release
     evidence (`docs.risk`, `docs.design_file`, `docs.changes`, `docs.capa`, `docs.tools`,
     `docs.evidence_paths`, and `docs.agent_files`, whose skill names release evidence), get
     the label `repository` beside `unit`, and the zip's check runs
     `-LE repository`; in the repository they run as before;
   - `tools/check_agent_files.py` lists the files on disk (less the build directories) when there
     is no git: without it, `docs.agent_files` passed in the zip without checking any path (with
     it, the check finds the release evidence the skill names missing, hence the label);
   - `tools/audit_exercises.py` checks the chapter's mark (A) only where the book's sources are;
     the rest of each audit record is still checked;
   - the tests of the run-records server and of the change check that read the repository's own
     records or `book/tools` skip that part, with the reason, outside a clone with no records
     and without `book/tools`.
   No test is weakened in the repository: each change applies only where `book/`,
   `measurements/` or `.git` is missing.
4. `tools/companion_check.sh ZIP WORK` unpacks the zip into an empty directory, configures the
   `debug` preset, builds, runs every test but the starters, the system tests and the
   `repository` ones, then builds a sample of seven starters (Part 0, Parts I and II in C++,
   Parts III and VI in Python, and Chapter 36's, whose tests make their own git repository) and
   checks that each fails at least one test and none hangs.
5. CI: a job `companion` on ubuntu-26.04 makes the zip twice from two clones and compares the
   bytes, verifies it and runs the check; the job `release-package` makes the zip of the release
   tag beside the product archive and writes both SHA-256 in `SHA256SUMS` for the release
   record.

## Reason

The roadmap's deliverable for 3.0.0 is a book ready to sell and one zip of the code and the
exercises, built by CI from the release tag, reproducibly, with its SHA-256 in the release
record, and checked by a job that unpacks, builds and tests it. Until now the code went out as a
zip of the whole clone (`minidaq-vX.Y.Z.zip` in the project files, with the history), which the
book's buyer does not get, and nothing checked that the tree builds without the repository
around it: the first build of the zip found 31 tests that fail there (the book's checks, the
repository checks, and the audit records' chapter check).

## Impact analysis

### Requirements

Added, item `tools`: SRS-BLD-006 (the zip tool, method T, `tools/test_companion_zip.py`) and
SRS-BLD-007 (the unpacked zip builds, passes its tests and its starters' sample fails; method
D, the CI job `companion`, cited by the release record). SRS-AI-007 is verified again for a
tree without git (`tools/test_check_agent_files.py`).

### Software items and safety class

Development tools only (class "tools"): the new tool and check script, `check_agent_files.py`,
`audit_exercises.py`, three tests of tools, and the test registrations of
`minidaq/tests/CMakeLists.txt`. No product item changes, and no test of a product item.

### Risk

No hazard of the product changes. A zip that does not build or misses a file would cost a
reader time; the CI job checks every change.

### SOUP

None. The tool uses Python's `zipfile` and the zlib it links (deflate at level 9), which the
build machine already has; zlib's output for one level is the same across its releases, and the
job's comparison of two builds would show it if not.

### Interfaces and data formats

None of the product. The zip is a new deliverable; its layout is the tool's (`verify`).

### Documents

SRS (version 40, still a draft), SDP section 6 (version 26, still a draft), the tool list
(TL-71), CHANGELOG, HANDOFF.

### Regulatory

No change to the intended use or to a safety-relevant function.

## Verification

`tools.companion_zip` (`tools/test_companion_zip.py`, its cases include
`CompanionZip.test_same_commit_gives_same_bytes` and
`CompanionZip.test_verify_finds_each_defect`); `tools.check_agent_files`
(`AgentFiles.test_a_path_that_does_not_exist_is_reported_without_git`); `tools.audit_exercises`
(`Record.test_without_the_book_the_record_is_still_checked`); the whole `ctest -LE system` with
`debug` and `clang-release` in the repository on Ubuntu 26.04; `tools/companion_check.sh` on the
zip on Ubuntu 26.04; the CI job `companion`.

## Decision

Approved on 2026-11-29 by the coordinator, in writing at 14:18 UTC, under the software lead's
standing delegation of 2026-11-15 and 2026-11-23 ("I am the customer, you are the planner and
builder, you approve and decide"): the change is to development tools only, adds no SOUP and
changes no item of the product.
