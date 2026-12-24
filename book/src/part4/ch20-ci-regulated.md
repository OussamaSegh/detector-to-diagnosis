# Continuous integration for regulated software {#ch20}

::: box-why
MiniDAQ's evidence is made by machines: CI builds six configurations, runs some six hundred tests,
analyzes, fuzzes and scans. A reviewer trusts three things not yet shown: that each gate can fail,
that the tested program is the shipped one, and that the tools were fit for the job. Days before the
0.4 review, CI is red with `system.readout (Failed)`, caused by a kernel setting no document named.
This chapter makes the build reproducible, binds the release to its evidence by a hash, and shows
every gate can fail.
:::

**Before you start.** Chapter 5 (benchmarks and the regression gate) and Chapter 7 (static
analysis, sanitizers, hardening and the SBOM). Chapter 14 (the development plan) and Chapter 16
(document control, change requests and CAPA). Chapter 18 (coverage and mutation testing) and
Chapter 19 (system tests and the test report). Reading: about 3 hours. Exercises: 6 to 8 hours. Milestone: 4
hours. If time is short, do Exercises 20.1, 20.2 and 20.5 and leave the extras.

## A pipeline is a set of gates

A gate is a check that stops a change, such as the build with warnings as errors. It has a claim
("the change introduces no compiler warning"), a pass criterion a machine can decide, and a record a
person can read. Its value for a regulated product is that every change meets the same criteria,
provably.

A gate's record is evidence only if three things hold:

- **The gate ran on the change.** A gate in a workflow that never starts leaves no record, and the
  absence of red looks like green. The performance gate waited a whole Part for a runner that did
  not exist (MDQ-PR-014).
- **The gate can fail.** A static analyzer pointed at an empty directory, a comparison of a file
  with itself and a sanitizer that is not linked in all pass.
- **The gate tested what ships.** Tests of a debug build say little about a release build made with
  other flags, unless the build is repeatable and the package is the build.

### MiniDAQ's gates

Fast gates run on every push. Slow ones run on a schedule or when the files they protect change.
The slowest run before a release, on the reference machine.

| Gate | Claim | Runs | Record |
|---|---|---|---|
| Build, six presets | no warning, two compilers, four configurations | each push | job log |
| Tests, six presets | all tests pass, no sanitizer report | each push | job log |
| Static analysis | clang-tidy and cppcheck report nothing | each push | job log |
| Tool versions | the runner's tools are those of the tool list | each push | job log |
| Reproducible build | two builds of the shipped programs are equal | each push | `repro.txt` |
| Fuzz, SBOM, scan, documents | Chapters 7, 16 and 17 | each push | logs, artifacts |
| Performance A/B | the change is not slower than its parent | code changes | `gate.txt` |
| Gate self-test | every gate above can fail | see below | `gate-selftest.md` |
| Release checks | coverage, soak, system test, fuzzing, stress, speed | release | one file each |
| Release package | it verifies and matches the one CI makes | each tag | two archives |

The per-push gates are the jobs of `ci.yml`, which keeps `repro.txt` for 90 days. The A/B comparison
is `perf.yml`, which keeps the raw results with `gate.txt`. The self-test is `gates.yml`. The
release checks (`tools/release_checks.sh`) write one file per check to
`measurements/release-X.Y.Z/`.

Nothing merges or ships until every gate of its rate is green. In a team, branch protection makes
the per-change gates required checks. MiniDAQ is pushed straight to `main` by one developer, so the
plan has a rule instead: nothing is tagged until CI on the tagged commit is green (MDQ-PR-016).
Figure [](#fig-ch20-gates) lays the table out by rate.

```{.figure #fig-ch20-gates src="book/figures/tikz/ch20/gates.tex" caption="MiniDAQ's gates at their three rates: each push, when the protected files change, and each release." alt="Three horizontal lanes. Each push: build and tests in six presets, static analysis, tool versions, reproducible build, fuzz with SBOM and scan, documents and trace. When it matters: the performance A/B gate and the gate self-test. Each release: the release checks on the reference machine and the release package. A box on the right says tag only when CI is green." width="100%"}
```

### The environment is part of the test

On the Sunday before the 0.4 review, CI was red in two of six presets, though the test passed
twenty times on the developer's machine. The problem report is the receive-buffer one
(MDQ-PR-020). Two readout system tests send as fast as the
sender can (`minidaq_send --speed 0`), and the server asks for an 8 MiB receive buffer. The kernel
silently grants at most `net.core.rmem_max`: 4 MiB on the reference machine, 212,992 bytes on
GitHub's runners. In the slower debug and tsan builds datagrams were dropped and the test waited for
them: a property of the machine that looked like a race.

The correction has three parts, and each generalizes. The box gives them as steps.

::: {.box-steps #steps-ch20 title="On the job: fix a test that fails only in CI"}
1. **Make the test check its precondition.** Before it sends, the test reads the receive buffer the
   server was granted. It fails at once if the buffer is below 4 MiB, naming the setting:

   ```text
   AssertionError: the UDP receive buffer is 212992 B, the readout tests need at least 4194304 B:
   set net.core.rmem_max as on the acquisition PC (system test plan, section 3)
   ```

   It fails rather than skips, as in Chapter 19.
2. **State the environment in the test plan.** Section 3 of the system test plan lists the setting
   and its source, ADR 0009, which makes `rmem_max` part of the acquisition PC's installation.
3. **Make CI match the environment and keep the evidence.** The test jobs set the value before they
   build:

   ```yaml
   - name: Tune the network stack as the acquisition PC is installed (ADR 0009)
     run: sudo sysctl -w net.core.rmem_max=4194304
   ```

   and `ctest` runs with `--output-on-failure`: the job's printout is the only copy of the output
   that explains a failure.
:::

::: box-mistakes
- **Retrying until green.** A test that fails 30% of the time passes 97% of the time with two
  retries (Exercise 20.5); a retry would have kept MDQ-PR-019 shipped.
- **A quarantine without an owner.** Taking a flaky test out of the gate needs a problem report, an
  owner, a date, and the test still running and reporting.
- **`continue-on-error` on a gate.** A job that cannot fail the run is a report, not a gate; say
  which it is. And keep what a failure leaves (crash inputs, reports) long enough to investigate.
:::

## Can each gate fail?

Chapter 18 measured tests by planting defects, and Chapter 19 gave system tests negative controls.
For each gate, plant a fault it exists to catch: the gate must fail, for the planted reason. Run it
on the unchanged code first: it must pass, or a gate that fails on everything would "catch" every
fault.

That gives four outcomes:

- **caught**: the gate passed on correct code and failed with the fault, naming it;
- **NOT CAUGHT**: the gate passed with the fault in place;
- **failed for another reason**: the output does not name the planted fault (perhaps the fault broke
  the build before the analyzer ran);
- **fails on correct code**: the control failed, so the run says nothing.

### MiniDAQ's gate self-test

`tools/gate_selftest.py` checks out a commit into a temporary worktree. For each fault, it applies
its edits, runs the gate, restores the checkout and decides. Each edit is anchored on text that must
occur exactly once, so a fault cannot silently stop applying when the code moves.
Figure [](#fig-ch20-selftest) shows the experiment for one fault. The verdict is decided here:

```{.python include="tools/gate_selftest.py" snippet="verdict"}
```

```{.figure #fig-ch20-selftest src="book/figures/tikz/ch20/selftest.tex" caption="One fault of the gate self-test. The gate must pass on the unchanged code and fail, for the planted reason, with the fault." alt="From a worktree of the commit, two paths: running the gate as a control, which must pass, and planting an anchored fault and running the gate, which must fail with output matching the reason. Both lead to a verdict box, caught; otherwise the fault was missed or the control is broken." width="85%"}
```

The faults are data. Here are four of the seventeen:

```python
    Fault("unit", "unit tests",
          "the slicing-by-8 CRC reads byte 6 twice instead of bytes 6 and 7",
          [(CRC, "t[0][byte_at(data, i + 7)]", "t[0][byte_at(data, i + 6)]")],
          ["sh", "-c",
           f"cmake --build {DEBUG} --target minidaq_unit_tests >/dev/null && "
           f"ctest --test-dir {DEBUG} -R '^Crc32[.]' --output-on-failure"],
          r"Crc32\.SlicingBy8MatchesTheBytewiseLoop\w* \.+\*+Failed"),
    Fault("tidy", "static analysis: clang-tidy", "a pointer initialized with 0",
          [(CRC, CRC_ANON,
            "[[maybe_unused]] const std::uint32_t* const kNoTable = 0;\n\n" + CRC_ANON)],
          ["tools/static_analysis.sh", TIDY], r"modernize-use-nullptr"),
    Fault("document", "document control",
          "a controlled document changed without a new version",
          [("docs/regulatory/verification/stp.md",
            "This plan says how", "This plan, changed, says how")],
          ["python3", "tools/design_file.py", ".", "--check", "--since", "HEAD"],
          r"stp\.md: changed since HEAD but still version"),
    Fault("tsan", "ThreadSanitizer", "two threads increment one int",
          [], ["sh", "-c", "clang++ -g -O1 -fsanitize=thread selftest/p.cpp -o selftest/p && selftest/p"],
          r"data race", ...),
```

Three of the others are the client exiting with 0 when the server refuses its token, a test that
loses the tag of its only requirement, and the pipeline benchmark 20% slower in a copy of the
baseline. The
run on the reference machine:

| Fault | Gate | Control | With the fault | Verdict |
|---------|-------------------------|-------|-----------|-------|
| `warning` | build: warnings are errors | pass | fail | caught |
| `unit` | unit tests | pass | fail | caught |
| `system` | system tests | pass | fail | caught |
| `tidy` | static analysis: clang-tidy | pass | fail | caught |
| `cppcheck` | static analysis: cppcheck | pass | fail | caught |
| `layers` | architecture: layers | pass | fail | caught |
| `trace` | trace matrix | pass | fail | caught |
| `srs` | requirements in testable form | pass | fail | caught |
| `soup` | SOUP list | pass | fail | caught |
| `document` | document control | pass | fail | caught |
| `waits` | test waits (CAPA-0001) | pass | fail | caught |
| `hardening` | hardening of the shipped programs | pass | fail | caught |
| `perf` | performance regression gate | pass | fail | caught |
| `asan` | AddressSanitizer | pass | fail | caught |
| `tsan` | ThreadSanitizer | pass | fail | caught |

All 15 faults were caught for the planted reason, on commit `74a98ed` in 12 minutes
(`measurements/ch20/gate-selftest.md`). Two came later with their gates: `format` (a line
clang-format would rewrite) and `clocks` (a test that times itself without saying why, CAPA-0001).
The `gates` workflow plants all seventeen on every run. Three details are worth copying.

- **Each expectation names the fault.** The `unit` fault must make *its* test fail; the `tidy` fault
  must be reported as `modernize-use-nullptr`. This caught a real problem: the self-test's source
  contained the literal tag it plants, and the trace tool counted the self-test as a test of
  SRS-CFG-001. The tag is now spelled in two pieces.
- **The controls run.** For a gate that checks generated input, the control is a correct input of
  the same kind: a hardened program, the baseline compared with itself, a race-free program for
  ThreadSanitizer.
- **It runs when it matters.** The `gates` workflow runs when `tools/`, the CI, the analyzer
  configuration, the CMake modules or the regulatory files change, weekly for new runner tools, and
  for each release tag.

The self-test's output is evidence, so `tools/test_gate_selftest.py` checks the four verdicts and
that every fault still applies to exactly one place. In Exercise 20.3, a self-test with one fault
per rule misses three of seven broken gates.

::: box-mistakes
- **Faults only where it is easy.** One fault per gate shows that it runs. The edges of what it
  promises need their own: the other file type, the limit just past the threshold, the case its
  pattern almost matches.
:::

## Reproducible builds

"The build can be repeated" is checkable only if two builds of one commit are identical. Otherwise a
difference that matters (another compiler, a tampered build machine) hides among those that do not.
Builds differ for a short list of reasons:

- **Paths.** `__FILE__` expands to the path the compiler was given, CMake passes absolute paths, and
  debug information records the compilation directory and every source and header file.
- **Time.** `__DATE__` and `__TIME__`, timestamps in archives, a build date the program prints.
- **Order.** Files listed from a directory in the order the file system returns them; a hash
  table's iteration order in a code generator.
- **The environment.** The locale, time zone, user name, host name, and number of cores.
- **The toolchain.** Another compiler or linker version gives other code, which the build should
  record.

### MiniDAQ's shipped build

Check the same commit out twice, in directories of different names and lengths, build the release
preset in each, and compare every program:

```text
same ./minidaq/apps/minidaq_server       same ./benchmarks/bm_pipeline
same ./minidaq/apps/minidaq_ctl          ...
DIFF ./minidaq/tests/minidaq_unit_tests  DIFF ./lib/libgtest.a
```

The shipped programs were already identical: the release build has no debug information, and only
GoogleTest's assertions use `__FILE__`. A shipped build should have `-g`, because Chapter 21 debugs
field core dumps with it. Add it, and the server's debug information holds the checkout's absolute
path 50 times. GCC and Clang rewrite those paths with `-ffile-prefix-map`, which covers `__FILE__`
and the debug information at once:

```{.cmake include="cmake/Reproducible.cmake" snippet="maps"}
```

With both maps the two servers are identical again. The order matters: GCC uses the last matching
map. So does Clang for debug information, but it takes the longest prefix for `__FILE__`. That held
for GCC 13 and Clang 18, and still holds for GCC 15.2 and Clang 21.1 on the platform of release 3.0. With the build directory's map second, both choose
it.

`MINIDAQ_REPRODUCIBLE` is on in the `hardened` preset, which now has `-g`. So it is also on in the
`product` preset that ships since 2.0 (CR-0029). It is off elsewhere, because the coverage report maps
profiles to files by path, and two exercise tests that found fixtures through `__FILE__` now get the
directory from a compile definition.

`tools/repro_check.sh` adds two git worktrees of the commit in directories of different names. It
configures the `product` preset in each with tests off and builds the two shipped programs. Then it
packages each with the release tool of the next section, and compares the two archives byte for
byte:

```{.bash include="tools/repro_check.sh" snippet="twice"}
```

The dependencies are fetched in each checkout, so their paths differ too. On the reference machine:

```text
d36ea88d571d8bd1de18005dbc9e04530a92a83137929b0fc3304920...  first  minidaq-0.3.0-447cc4ac4713.tar
d36ea88d571d8bd1de18005dbc9e04530a92a83137929b0fc3304920...  second minidaq-0.3.0-447cc4ac4713.tar
identical: the product archive is reproducible
programs:
  minidaq_server   build ID fbac0e5e14d5136e331b90b76f78ce66deed4cdd  sha256 82557e6b6c46...
  minidaq_ctl      build ID 614b9137303f8fb7a6d4c00a412c323a69edd51a  sha256 0bed97367fce...
```

The check takes about a minute (`measurements/ch20/repro-local.txt`). Its first run failed after
printing "identical", because a quoted Python one-liner broke under `set -e`. In the same push the
`perf` workflow stopped with "Permission denied", since `tools/perf_ab.sh` lacked its executable
bit. Nothing had run either script (MDQ-PR-021). The listing is now a tested subcommand of
`release_bundle.py`, and the tool list check fails for a script that is not executable. A new gate's
first run is its first test.

CI runs the same check on every push (job `reproducible-build`) and keeps `repro.txt`. Programs
built on a GitHub runner and on the reference machine from one commit compare like this (measured
when both ran Ubuntu 24.04; a 26.04 build has other hashes):

| File | Reference machine | GitHub runner |
|---|---|---|
| `bin/minidaq_server` | `82557e6b6c46...` | `82557e6b6c46...` |
| `bin/minidaq_ctl` | `0bed97367fce...` | `0bed97367fce...` |
| `debug/minidaq_server.debug` | `5acb0afe71a1...` | `5acb0afe71a1...` |
| `debug/minidaq_ctl.debug` | `f3c7038ece42...` | `f3c7038ece42...` |
| `sbom/minidaq.cdx.json` | `43e10818551a...` | `43e10818551a...` |
| `BUILDINFO.json` | `8bcd75c63b96...` | `e0267aa94655...` |

That is commit `d1073fb` on both (`measurements/ch20/repro-local-d1073fb.txt` and
`repro-github-d1073fb.txt`): the same bytes from the same GCC 13.3.0, binutils 2.42 and glibc 2.39
on a different CPU. The archives differ only in `BUILDINFO.json`, which records CMake 3.28.3, Ninja
1.11.1 and Python 3.13.17 on the reference machine, and CMake 3.31.6, Ninja 1.13.2 and Python 3.12.3
on the runner.

::: box-mistakes
- **`SOURCE_DATE_EPOCH` for a date nobody needs.** A build date in a program invites the belief that
  two builds of one commit differ. Print the version and the commit.
- **Leaving the instruction set to the compiler's default.** Ubuntu 26.04's GCC 15.2 builds for
  x86-64 from the amd64 packages and for x86-64-v3 from the amd64v3 ones GitHub's runner image
  installs, whose programs need AVX2. MiniDAQ states `-march=x86-64 -mtune=generic`
  (`MINIDAQ_X86_64_ARCH`, MDQ-PR-115).
- **Calling a difference noise.** A program that differs between two builds of one commit differs
  for a reason; find it.
:::

## The release package and its evidence

### Two archives, one hash

The development plan's section 8 asks for the release to be archived with its evidence.
`tools/release_bundle.py` makes the shipped part a package a reviewer or installer can check:

- **The product archive**, `minidaq-VERSION-COMMIT.tar`, holds:
  - `bin/` with `minidaq_server` and `minidaq_ctl`, without debug information;
  - `debug/` with the debug information of each, in its own file;
  - `sbom/minidaq.cdx.json`;
  - `BUILDINFO.json`: the version, the commit and its time, the preset, the compiler flags, the
    options that change the programs and the commands to rebuild it. It also records the version
    of each tool whose output is in it (compiler, CMake, Ninja, binutils, C library, OpenSSL,
    Python), and each program's build ID and SHA-256;
  - `MANIFEST.sha256`, one line per file in the format `sha256sum -c` reads.
- **The evidence archive**, `minidaq-VERSION-COMMIT-evidence.tar`, holds the output directory of
  `tools/release_checks.sh` for that commit, its own manifest, and `PRODUCT.sha256`, the hash of
  the product archive it is evidence for.

The product archive holds only what the commit and toolchain determine, no build time, host or user,
so its SHA-256 is the release's identity. The evidence archive records one execution of the checks
and points at the product by hash.

Splitting the debug information keeps the shipped programs small and the field's core dumps
debuggable:

```{.python include="tools/release_bundle.py" snippet="split"}
```

`--only-keep-debug` writes the debug sections to their own file; `--strip-debug` removes them from
the program and keeps the symbol table for stack traces. `--add-gnu-debuglink` adds a debug link (the
debug file's name with its CRC-32). A debugger finds the debug file by that link or by the build ID they share. The
server is 834 KB plus an 18.2 MB debug file, the client 275 KB and 4.9 MB; the product archive of
commit `447cc4a` is 24.2 MB uncompressed, 23.1 MB of it debug files
(`measurements/ch20/package-contents.txt`).

The archive must be deterministic too: Python's `tarfile` records the owner, the file times and the
order of the files, so the tool sets all three:

```{.python include="tools/release_bundle.py" snippet="deterministic_tar"}
```

The archive is not compressed, since different zlib versions compress the same bytes differently.
Figure [](#fig-ch20-package) puts the two archives and the check together.

```{.figure #fig-ch20-package src="book/figures/tikz/ch20/package.tex" caption="The release package. Two builds from two checkouts are equal byte for byte; the product archive's SHA-256 is the release's identity, and the evidence archive points at it." alt="Two checkouts are built separately and compared equal byte for byte. The product archive lists bin with two programs of 1.1 MB, debug files of 23.1 MB, the SBOM, BUILDINFO.json and MANIFEST.sha256, with bars showing their sizes. Its SHA-256 is the release's identity; the evidence archive records one run of the release checks and names that hash in PRODUCT.sha256." width="85%"}
```

### Verification

`release_bundle.py verify` checks a product archive against itself and, given the evidence
archive, the evidence against the product:

- every file is in the manifest with its SHA-256, and none is missing or added;
- the archive is named after the version and commit in `BUILDINFO.json`;
- each program has the SHA-256 that `BUILDINFO.json` records, its debug file's build ID, a debug
  link with the right CRC, and no debug information;
- the evidence names this product's SHA-256, holds the required records, ran on this commit with
  a clean tree, has every release check passed and a passing system test report.

A manifest inside the archive protects against damage, not against someone who changes a file and
its manifest line together; the product's hash, recorded outside, closes that gap (Exercise 20.1).
`tools/test_release_bundle.py` damages a package in six ways that must be refused. They are a
changed byte, an added file, a missing SBOM, and swapped debug files with a "repaired" manifest.
The last two are evidence of another product, and evidence with a dirty tree, a failed check or
without a test report. Only the build IDs
show that swapped debug information belongs to another program.

## Confidence in tools

### What the standards ask

The standards ask for tool confidence but none prescribes how:

| Document | What it asks or gives |
|---|---|
| IEC 62304, clause 5.1.10 (class B and C) | name the supporting items that can affect the software, tools among them, and put them under configuration management; the basis for MiniDAQ, whose items are class B |
| IEC 62304, clause 5.1.4 (class C) | name the standards, methods and tools of development |
| ISO 13485:2016, clause 4.1.6 | documented procedures to validate software used in the quality management system, proportionate to the risk of its use |
| ISO 13485:2016, clause 7.6 | validation of software used for monitoring and measurement |
| ISO/TR 80002-2 | guidance for validating such software |
| The FDA's guidance on computer software assurance for production and quality system software | effort proportionate to risk, with unscripted and scripted testing where each fits; final in September 2025, revised on 3 February 2026 to align it with the QMSR, and naming AI and machine-learning tools among the software it covers (Chapter 45) |

IEC 61508, not a medical standard, gives the clearest vocabulary for software tools, and MiniDAQ
borrows its three classes:

- **T1**: the tool's output does not reach the product or the evidence, or a defect in it would be
  noticed (an editor, version control);
- **T2**: a verification tool, which can fail to reveal a defect but cannot add one (a test
  framework, an analyzer, a coverage tool);
- **T3**: the tool's output is part of the product (a compiler, a linker, the build system).

For off-the-shelf tools, confidence comes mostly from use and redundancy: a compiler used for a
whole distribution, two compilers that must pass the same tests. For in-house tools it comes from
tests that show the tool reports a failure.

### MiniDAQ's tool list

`docs/regulatory/verification/tools.json` lists 23 tools at the end of this chapter (Chapter 21
adds the postmortem tools). Three are class T3 (GCC, binutils, CMake with Ninja), and eighteen are
T2. Two are T1: git, and the AI assistant, whose output passes the same review and gates as any
change. Chapter 37 moves the assistant, as TL-48, to T3. Each
entry records the use, what a defect would do, the reasons for confidence, the evidence, and
`shown_to_fail`, what shows the tool reporting a failure:

```json
{"id": "TL-14",
 "name": "Performance gate (tools/perf_gate.py, tools/perf_suite.sh, Google Benchmark 1.9.1)",
 "kind": "in-house", "class": "T2", "version": "the commit",
 "use": "Fails a change that makes a gated benchmark significantly slower.",
 "failure": "A regression not reported; noise reported as a regression.",
 "confidence": [
  "Exercise 5.3's acceptance tests run against tools/perf_gate.py (test tools.perf_gate).",
  "The gate self-test plants a 20% slowdown; A/A runs measure the false alarm rate."],
 "evidence": ["exercises/ch05/e3_perf_gate/tests/test_perf_gate.py", "tools/gate_selftest.py"],
 "shown_to_fail": "perf"}
```

Writing the list found two gaps. `tools/perf_gate.py` was "the same code as the solution of Exercise
5.3", but only the solution was tested; the exercise's acceptance tests now run against the tool
(`tools.perf_gate`). And the release tool had no tests until its entry asked what showed it could
fail.

`tools/check_tools.py` (test `docs.tools`) checks that every T2 and T3 tool has existing reasons and
evidence and a real `shown_to_fail`, and regenerates `tools.md`. In CI it also compares the
installed versions with the recorded ones:

```{.python include="tools/check_tools.py" snippet="environment"}
```

A GitHub runner image changes every week or two, and a new compiler or analyzer is a change to the
tools. This step fails until someone records the new version and asks what must be repeated. The
compiler's version must match exactly; CMake's must be at least what the presets need.

::: box-regulated
What the regulated setting adds to this chapter's examples:

- The development plan names the tools and checks, and which run on every change or before a
  release; a check is evidence only when its run is cited.
- Tools whose output is in the product or is evidence are identified with versions, controlled like
  code, and assessed for confidence (ISO 13485 clause 4.1.6). An in-house test tool is software,
  with tests and a review.
- A new compiler, analyzer or runner image is recorded, and its effect on the evidence assessed
  before a release relies on it.
- The release can be repeated: a second build gives the same product, and the release record holds
  its hash. Product and evidence are archived for the lifetime of the device plus the quality
  system's retention period.
- A failure in CI is a finding; if its cause is in the test or its environment, that is a problem
  report too (MDQ-PR-020). "Flaky" is not a cause.
- Cloud CI is a supplier's service; keep the release's evidence in the manufacturer's own archive.

:::

## Performance on shared machines

### Why the baseline gate cannot run in CI

Chapter 5's gate compares a run with a baseline from the reference machine, and holds only there. A
GitHub runner is a virtual machine on hardware you do not choose, which is why the old `perf.yml`
asked for a dedicated self-hosted runner that never existed (MDQ-PR-014).

A single runner can compare two things on itself. The `perf` workflow builds the change and its
parent in the same job, and `tools/perf_ab.sh` runs the gated benchmarks of both, interleaved round by
round:

```{.bash include="tools/perf_ab.sh" snippet="interleave"}
```

Each round runs two repetitions of each side, A then B in odd rounds and B then A in even ones, so a
drift of the machine affects both sides alike. The decision is Chapter 5's gate: a benchmark
regressed if its median speed dropped by more than 5% and a one-sided Mann-Whitney test gives
`p < 0.01`. The `perf` workflow runs it on every push that changes code or the build.

### How often does it cry wolf?

A gate on noisy machines is judged by its false alarm rate, measured by an A/A comparison of a build
with itself. On the reference machine, 15 A/A jobs of the release build of `23c40ab`, five rounds
each, raised one false alarm: `BM_HistogramRecord` 5.4% slower with `p = 0.0045`. In another job it
came out 13.5% slower with `p = 0.026`, which the gate let pass as weak evidence
(`measurements/ch20/aa-local.txt`). One alarm in 15 jobs is a rate between 0.2% and 32% (Exercise
20.5): not rare enough to ignore. Figure [](#fig-ch20-aa) shows all ninety comparisons, with the
gate's two conditions as lines.

```{.figure #fig-ch20-aa src="book/figures/plots/ch20/aa.py" caption="Fifteen A/A jobs of a build against itself on the reference machine, every benchmark of every job. Only a point that is both slower than 0.95 and above the p line raises an alarm; one did." alt="Scatter plot of median speed ratio against minus log10 of the p-value for 90 comparisons of a build with itself. Most points cluster between 0.96 and 1.05 with small p-value scores. A dashed line at 0.95 and a dotted line at p equals 0.01 bound the alarm region; one histogram point at 0.946 and p 0.0045 is in it, another at 0.865 has p 0.026 and is not." width="75%" inputs="measurements/ch20/aa-local.txt"}
```

On GitHub's runners (2 vCPUs each), three A/A jobs and one A/B job of a push that changed no
benchmarked code raised no alarm. Their 23 median ratios stayed within 3.2% of 1, and 19 within
1.0%. Four clean jobs bound the false alarm rate only below 60%, so the record grows with every
push.

The four jobs did not even measure the same things. The push job ran on an AMD EPYC 7763 without
AVX-512 instead of an EPYC 9V74. `BM_EnergyFilter/3/50/0/4096` (Chapter 5's AVX-512 kernel) errored,
and the gate passed it in silence (MDQ-PR-023). The gate now lists every benchmark that did not run,
and `tools/perf_ab.sh` stops if the sides ran different ones (ask your team whether
the acquisition PC's CPU has AVX-512).

Interleaving removes the bias of a drifting machine, but not the spread. Exercise 20.4 simulates 2%
drift per run:

- all of A, then all of B: a false alarm in every job, and a real 10% regression hidden in every
  job;
- interleaved, compared unpaired: no false alarms, but the regression found in less than 1% of
  jobs;
- paired within each round: the regression found in every job, but only with at least ten rounds,
  since a sign test of five rounds cannot reach a p-value below 1/32.

The same holds for a speed test among the unit tests. Exercise 5.2's acceptance test asked for at
most 18 ns per single, a third of the starter's time on the reference machine (the solution takes
about 13 ns). On a GitHub runner it once took 18.2 ns and failed the `gcc-cxx23` job: a flaky test,
with a problem report (MDQ-PR-022), not a retry. It now times a copy of the starter in the same run
and asks for a third of its time; a budget in nanoseconds is a claim about one machine.

It failed once more, in the `hardened` job, at a ratio of 2.99 (14.49 ns against 14.43 ns, the
reference 43.3 ns; MDQ-PR-034): a test that asks for exactly the goal fails half the time. It now
asks for twice the starter's speed, while the exercise keeps three times as its goal.

The baseline gate stays in the release checks (CAPA-0004), against the performance budget.

::: box-askteam
1. Which CI system does the team use, which runners (cloud or the team's own), and who may change
   the pipeline? Is the pipeline's configuration reviewed like code?
2. Which checks are required before a merge, and which only before a release? Where is that
   written down?
3. How are the tools of the build and the tests validated, and is there a tool list with
   versions? Who decides when a new compiler version may be used?
4. Is the shipped build reproducible, and has anyone checked? Which machine builds a release, and
   who has access to it?
5. What is the release package, how are its contents identified and signed, and where are the
   package and its evidence archived, for how long?
6. What does the team do with a test that fails now and then? Is there a quarantine, and how is
   it recorded?
7. How are debug symbols of released versions kept, so that a core dump from a site can be read?
:::

## Exercises {.unnumbered}

**Exercise 20.1 (E): A manifest that notices.** *Goal:* write the manifest of a release package and
its verification, reporting every changed, missing and added file at once. *Time:* 45 minutes. Files: `exercises/ch20/e1_manifest/`.

**Exercise 20.2 (M): Make a build reproducible.** *Goal:* make a small program's build give the same
bytes from two checkouts, built in different seconds, while it keeps its debug information and its
version. *Time:* 60 minutes. Files:
`exercises/ch20/e2_reproducible/`.

**Exercise 20.3 (M): Test the gate, then test the test.** *Goal:* write a self-test for a small
source-file gate, and make it strong enough that none of seven broken versions of the gate passes
it. *Time:* 60 minutes. Files:
`exercises/ch20/e3_gate_selftest/`.

**Exercise 20.4 (H, extra): A/B on a machine that drifts.** *Goal:* find out what the order of
benchmark runs does to a regression gate on a drifting machine, and build a paired comparison that
sees a regression through the drift. *Time:* 2 hours. Files: `exercises/ch20/e4_ab_drift/`.

**Exercise 20.5 (M): How sure is "not flaky"?** *Goal:* put numbers on a flaky test: an exact
interval for its failure rate, the reruns needed to claim it is below 1%, whether a change made it
worse, and what retries hide. *Time:* 60 minutes. Files: `exercises/ch20/e5_flaky_triage/`.

## MiniDAQ milestone: a reproducible release and a pipeline shown to work {.unnumbered}

::: box-milestone
**Goal.** The shipped build is reproducible and checked on every push. A release is a product
archive bound to its evidence by a hash. Every tool is in a tool list with the reasons it is
trusted, and its version is checked. Every gate is shown to fail, and performance is compared on
CI's own runners. The environment problem the system tests met in CI is corrected and recorded.
**Start:** tag `ch19`. **End:** tag `ch20`.
:::

1. Make the readout system tests check their receive buffer, set `rmem_max` in CI, run `ctest`
   with `--output-on-failure`, state the setting in the system test plan, and record MDQ-PR-020.
2. Add `MINIDAQ_REPRODUCIBLE` and `-g` to the `hardened` preset; replace the two uses of
   `__FILE__` in exercise tests with `MINIDAQ_EXERCISE_TESTS_DIR`.
3. Add `tools/release_bundle.py` with its tests and `tools/repro_check.sh`; run the check and
   record it in `measurements/ch20/`.
4. Write the tool list and `tools/check_tools.py`; register `docs.tools` and the version check in
   CI.
5. Add `tools/gate_selftest.py` with its tests and the `gates` workflow; run it and record the
   report.
6. Replace `perf.yml` with the A/B workflow and `tools/perf_ab.sh`; record A/A runs on the
   reference machine and on GitHub.
7. Write change request CR-0006 before the code is committed, and update the development plan to
   version 7, the SOUP list to version 5 and the design file (clause 4.1.6).
8. Add Exercises 20.1 to 20.5.

**Definition of done.** `ci/run_all.sh` is green on all six presets, and static analysis reports
nothing. Every GitHub job, including `reproducible-build` and the version check, is green on the
tagged commit. The gate self-test catches every fault, and the two builds of `repro_check.sh` are
identical. MDQ-PR-020 to MDQ-PR-023 are closed, and every starter of the chapter fails. Tag
`ch20`.

## Summary {.unnumbered}

- A gate's record is evidence when the gate ran on the change, can fail, and tested what ships;
  show it can fail by planting a fault it must catch for that reason.
- The test environment is part of the test: a test checks its preconditions and fails without
  them. Retries hide defects; a test that fails sometimes gets a problem report.
- A reproducible build gives the same bytes from the same sources and tools, and a release is a
  product archive identified by its SHA-256 with an evidence archive bound to it.
- Every tool whose output is in the product or is evidence is listed with its class, the reasons
  it is trusted and what shows it can fail.
- On shared runners, compare a change with its parent by interleaved A/B runs, and measure the
  false alarm rate.

## Further reading {.unnumbered}

- IEC 62304:2006+A1:2015, *Medical device software: Software life cycle processes*, clause 5.1
  (software development planning, including tools and supporting items) and clause 8
  (configuration management).
- ISO 13485:2016, *Medical devices: Quality management systems*, clauses 4.1.6 (validation of
  software used in the quality management system) and 7.6.
- ISO/TR 80002-2:2017, *Medical device software, Part 2: Validation of software for medical
  device quality systems*.
- FDA, *Computer Software Assurance for Production and Quality Management System Software*,
  guidance, revised 3 February 2026 for the QMSR (it supersedes the final version of 24 September
  2025, whose title said "Quality System").
