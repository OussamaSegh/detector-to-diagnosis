# Continuous integration for regulated software {#ch20}

::: box-why
By now MiniDAQ's evidence is made by machines: CI builds six configurations, runs some six hundred
tests, analyzes, fuzzes and scans, and the release checks add coverage, a soak and a test report.
A reviewer who reads that evidence trusts three things you have not yet shown: that each gate can
fail, that the tested program is the shipped program, and that the tools were fit for the job.
IEC 62304 and ISO 13485 ask for exactly that. This chapter makes the build reproducible, binds the
release to its evidence by a hash, lists the tools, shows that every gate can fail, and gates
performance on CI's shared machines.
:::

**A day in the life.** The 0.4 review is on Friday, and CI is red on Saturday's commit in two of
six presets. The log says `system.readout (Failed)` and nothing else, because `ctest` runs without
`--output-on-failure`. On your machine the test passes twenty times, even with all four CPUs
loaded. By noon one difference stands out: `net.core.rmem_max` is 4 MiB on yours and 212,992 bytes
on GitHub's runners, Ubuntu's default. With the default, the test fails every time, waiting 30
seconds for datagrams the kernel dropped. The test measured the machine. The fix is three lines.
The problem report asks the harder question: no document said the test environment needed that
setting.

**Before you start.** Chapter 5 (benchmarks and the regression gate), Chapter 7 (static analysis,
sanitizers, hardening and the SBOM), Chapter 14 (the development plan), Chapter 16 (document
control, change requests and CAPA), Chapter 18 (coverage and mutation testing) and Chapter 19
(system tests and the test report). Reading: about 3 hours. Exercises: 6 to 8 hours. Milestone: 4
hours. If time is short, do Exercises 20.1, 20.2 and 20.5 and leave the extras.

## A pipeline is a set of gates

### The intuition

A gate is a check that stops a change, such as the build with warnings as errors. Each gate makes
a claim ("the change introduces no compiler warning"), has a pass criterion a machine can decide,
and leaves a record a person can read. For a regulated product the value of a pipeline of gates is
not automation: every change meets the same criteria, and the records show it did.

A gate's record is evidence only if three things hold:

- **The gate ran on the change.** A gate in a workflow that never starts leaves no record, and the
  absence of red looks like green. Chapter 14's MDQ-PR-014 was exactly that: the performance gate
  waited a whole Part for a runner that did not exist.
- **The gate can fail.** A static analyzer pointed at an empty directory, a comparison of a file
  with itself and a sanitizer that is not linked in all pass. A gate never seen to fail has not
  been shown to work.
- **The gate tested what ships.** Tests of a debug build say little about a release build made
  with other flags from another checkout, unless the build is repeatable and the package is the
  build.

This chapter is about the second and third. For the first, the release record cites the run of
each check, not the configuration (Chapter 14).

### MiniDAQ's gates

The gates run at three rates. Fast gates run on every push; slow ones on a schedule or when the
files they protect change; the slowest before a release on the reference machine.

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

The per-push gates are the jobs of `ci.yml`, which keeps `repro.txt` for 90 days. The A/B
comparison is `perf.yml`, which keeps the raw results with `gate.txt`; the self-test is
`gates.yml`. The release checks (`tools/release_checks.sh`) write one file per check to
`measurements/release-X.Y.Z/`.

Nothing merges or ships until every gate of its rate is green. In a team that works through pull
requests, branch protection makes the per-change gates required checks. MiniDAQ is pushed straight
to `main` by one developer, so the development plan sets the rule instead: nothing is tagged until
CI on the tagged commit is green (MDQ-PR-016). Figure [](#fig-ch20-gates) lays the table out by
rate.

```{.figure #fig-ch20-gates src="book/figures/tikz/ch20/gates.tex" caption="MiniDAQ's gates at their three rates: each push, when the protected files change, and each release." alt="Three horizontal lanes. Each push: build and tests in six presets, static analysis, tool versions, reproducible build, fuzz with SBOM and scan, documents and trace. When it matters: the performance A/B gate and the gate self-test. Each release: the release checks on the reference machine and the release package. A box on the right says tag only when CI is green." width="100%"}
```

### The environment is part of the test

The day-in-the-life failure is problem report MDQ-PR-020. Two readout system tests send their stream
as fast as the sender can (`minidaq_send --speed 0`), and the server asks the kernel for an 8 MiB
receive buffer. The kernel silently grants at most `net.core.rmem_max`. On the reference machine
that is 4 MiB and the burst fits. On GitHub's runners it is 212,992 bytes. In the debug and tsan
builds, which read the socket more slowly, the kernel dropped datagrams, the server counted them as
lost, and the test waited for datagrams that would never come. It looked like a race in the code and
was a property of the machine.

The correction has three parts, and each generalizes:

1. **The test checks its precondition.** Before it sends, the test reads the receive buffer the
   server was granted and fails at once if it is below 4 MiB, naming the setting:

   ```text
   AssertionError: the UDP receive buffer is 212992 B, the readout tests need at least 4194304 B:
   set net.core.rmem_max as on the acquisition PC (system test plan, section 3)
   ```

   It fails rather than skips, as Chapter 19 argued for missing programs: a skipped test on the
   wrong machine silently never runs.
2. **The test plan states the environment.** Section 3 of the system test plan now lists the
   setting and its source: ADR 0009 makes `rmem_max` part of the acquisition PC's installation, so
   the test environment needs it too.
3. **CI matches the environment and keeps the evidence.** The test jobs set the value before they
   build:

   ```yaml
   - name: Tune the network stack as the acquisition PC is installed (ADR 0009)
     run: sudo sysctl -w net.core.rmem_max=4194304
   ```

   and `ctest` runs with `--output-on-failure`: the job's printout is the only copy of the output
   that explains a failure.

::: box-mistakes
- **Retrying until green.** A rule that reruns a failed test hides every defect that fails less
  than always: a test that fails 30% of the time passes 97% of the time with two retries
  (Exercise 20.5). MDQ-PR-019 failed in one run of the coverage report before it was understood,
  and in every run under load; a retry would have kept it shipped.
- **A quarantine without an owner.** Taking a flaky test out of the gate is sometimes right, but
  only as a recorded decision: a problem report, who fixes it, by when, and the test still running
  and reporting.
- **`continue-on-error` on a gate.** A job that cannot fail the run is a report, not a gate. Say
  which it is, in the workflow and in the development plan.
- **Logs that do not explain.** A red job whose log does not say why costs a day of guessing. Print
  the output of failures, keep artifacts of what a failure leaves (crash inputs, reports), and
  keep them long enough to investigate.
- **An environment nobody wrote down.** If a test needs a kernel setting, a locale, a time zone
  or a free port range, the test plan says so and the test checks it.
:::

## Can each gate fail?

### The intuition

Chapter 18 measured tests by planting defects; Chapter 19 gave system tests negative controls, such
as a narrower energy window the comparison must find. The same idea applies to the pipeline. For
each gate, plant a fault it exists to catch and run it: it must fail, for the planted reason. Run it
on the unchanged code first: it must pass, or a gate that fails on everything would "catch" every
fault.

That gives four outcomes, and the middle two are the interesting ones:

- **caught**: the gate passed on correct code and failed with the fault, with output that names
  the fault;
- **NOT CAUGHT**: the gate passed with the fault in place;
- **failed for another reason**: the gate failed, but its output does not name the planted fault.
  Something else broke on the way (perhaps the fault broke the build before the analyzer ran),
  so the gate has not shown that it sees what it claims to see;
- **fails on correct code**: the control failed, so the run says nothing about the fault.

### MiniDAQ's gate self-test

`tools/gate_selftest.py` checks out a commit into a temporary worktree and, for each fault,
applies its edits, runs the gate, restores the checkout and decides. Each edit is anchored on text
that must occur exactly once, so a fault cannot silently stop applying when the code moves.

```{.python include="tools/gate_selftest.py" snippet="verdict"}
```

Figure [](#fig-ch20-selftest) shows the experiment for one fault.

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

Among the faults: a warning in a library source, a defect in the CRC's fast path, the client
exiting with 0 when the server refuses its token, a test that loses the tag of the only requirement
it verifies, and the pipeline benchmark 20% slower in a copy of the baseline. The run on the
reference machine:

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
(`measurements/ch20/gate-selftest.md`). Two faults came later with the gates they test: `format`
(a changed line that clang-format would rewrite) and `clocks` (a test that times itself without
saying why, CAPA-0001). The `gates` workflow plants all seventeen on every run.

Three details are worth copying.

- **Each expectation names the fault.** The `unit` fault must make *its* test fail, `Crc32.
  SlicingBy8MatchesTheBytewiseLoop...`, not just any test; the `tidy` fault must be reported as
  `modernize-use-nullptr`. This caught a real problem while the self-test was written. Its own
  source contained the literal tag it plants, and the trace tool, which scans `tools/` too,
  counted the self-test as a test of SRS-CFG-001. The tag is now spelled in two pieces.
- **The controls run.** For a gate that checks generated input, the control is a correct input of
  the same kind: a hardened program for the hardening check, the baseline compared with itself for
  the performance gate, a race-free program for ThreadSanitizer.
- **It runs when it matters.** It takes about 12 minutes. A gate's ability to fail changes when
  the gate, its tools or its inputs change. So the `gates` workflow runs when `tools/`, the CI, the
  analyzer configuration, the CMake modules or the regulatory files change, weekly for new runner
  tools, and for each release tag.

The self-test's output is evidence, so it has tests of its own: `tools/test_gate_selftest.py`
checks the four verdicts and that every fault still applies to exactly one place. Exercise 20.3
tests a self-test against broken versions of its gate: a self-test with one fault per rule misses
three of seven broken gates.

::: box-mistakes
- **A fault that tests nothing.** A fault whose edit no longer applies, because the code it
  anchors on moved, plants nothing and the gate passes; make a missing anchor an error.
- **Accepting any failure.** A planted fault that breaks the build makes every later gate fail
  "for another reason". Check what the failure says.
- **Faults only where it is easy.** One fault per gate shows that the gate runs. The edges of what
  it promises need faults of their own: the other file type, the limit just past the threshold,
  the case its pattern almost matches.
:::

## Reproducible builds

### The intuition

"The build can be repeated" is checkable only if two builds of one commit are identical. If every
build differs a little, a difference that matters (another compiler, a modified dependency, a
tampered build machine) hides among those that do not. A build is reproducible when the same
sources, toolchain and instructions give the same bytes, on another day, in another directory, on
another machine with the same tools.

Builds differ for a short list of reasons:

- **Paths.** `__FILE__` expands to the path the compiler was given, and CMake passes absolute
  paths; debug information records the compilation directory and every source and header file.
- **Time.** `__DATE__` and `__TIME__`, timestamps in archives, a build date the program prints.
- **Order.** Files listed from a directory in the order the file system returns them; a hash
  table's iteration order in a code generator.
- **The environment.** The locale, the time zone, the user name, the host name, the number of
  cores (when it decides how the work is split).
- **The toolchain.** Another compiler or linker version gives other code. That is not noise: it is
  a change of a tool whose output ships, and the build should record it.

### MiniDAQ's shipped build

The experiment is short. Check the same commit out twice, in directories of different names and
lengths, build the release preset in each, and compare every program:

```text
same ./minidaq/apps/minidaq_server       same ./benchmarks/bm_pipeline
same ./minidaq/apps/minidaq_ctl          ...
DIFF ./minidaq/tests/minidaq_unit_tests  DIFF ./lib/libgtest.a
```

The shipped programs were already identical: the release build has no debug information and
MiniDAQ's code does not use `__FILE__`. The test programs differ because GoogleTest's assertions
record `__FILE__`. A shipped build should have `-g`, because Chapter 21 debugs field core dumps
with it. Add it, and the server differs too: its debug information holds the checkout's absolute
path 50 times. GCC and Clang rewrite those paths with `-ffile-prefix-map`, which covers `__FILE__`
and the debug information at once:

```{.cmake include="cmake/Reproducible.cmake" snippet="maps"}
```

With both maps the two servers are identical again. The order of the maps matters. When both match
a file in the build directory, GCC uses the last map given and Clang the longest prefix (GCC 13 and
Clang 18 when this was written, and still GCC 15.2 and Clang 21.1 on the platform of release 3.0).
With the build directory's map second, both choose it. You find such details by testing them.

`MINIDAQ_REPRODUCIBLE` is on in the `hardened` preset, which now also has `-g`. So it is on in the
`product` preset that inherits from it, the build that ships since 2.0 (the hardened build without
the simulator, CR-0029). It is off elsewhere, because two tools rely on absolute paths: the
coverage report maps profiles to files by path, and two exercise tests found their fixture
directories through `__FILE__`. Those now get the directory from a compile definition, which is
the honest way to say where a test's data lives.

`tools/repro_check.sh` makes the check repeatable. It adds two git worktrees of the commit in
directories of different names, configures the `product` preset in each with tests off, builds the
two shipped programs, packages each build with the release tool of the next section, and compares
the two archives byte for byte:

```{.bash include="tools/repro_check.sh" snippet="twice"}
```

The dependencies are fetched in each checkout, so their paths differ too. On the reference
machine:

```text
d36ea88d571d8bd1de18005dbc9e04530a92a83137929b0fc3304920...  first  minidaq-0.3.0-447cc4ac4713.tar
d36ea88d571d8bd1de18005dbc9e04530a92a83137929b0fc3304920...  second minidaq-0.3.0-447cc4ac4713.tar
identical: the product archive is reproducible
programs:
  minidaq_server   build ID fbac0e5e14d5136e331b90b76f78ce66deed4cdd  sha256 82557e6b6c46...
  minidaq_ctl      build ID 614b9137303f8fb7a6d4c00a412c323a69edd51a  sha256 0bed97367fce...
```

The check takes about a minute (`measurements/ch20/repro-local.txt`). Its first run failed after
printing "identical": a quoted Python one-liner broke under `set -e`. In the same push the `perf`
workflow stopped with "Permission denied", because `tools/perf_ab.sh` lacked its executable bit.
The tests called `tools/release_bundle.py` directly, so nothing ran the two scripts. Both are
problem report MDQ-PR-021. The listing became a tested
subcommand of `release_bundle.py`, and the tool list check now fails for a script that is not
executable. A check's own output path needs a test too, and a new gate's first run is its first
test.

CI runs the same check on every push (job `reproducible-build`) and keeps `repro.txt`. Programs
built on a GitHub runner from the same commit compare with the reference machine's like this
(measured before release 3.0, when both ran Ubuntu 24.04; a 26.04 build has other hashes, and the
job still checks on every push that two builds give the same bytes):

| File | Reference machine | GitHub runner |
|---|---|---|
| `bin/minidaq_server` | `82557e6b6c46...` | `82557e6b6c46...` |
| `bin/minidaq_ctl` | `0bed97367fce...` | `0bed97367fce...` |
| `debug/minidaq_server.debug` | `5acb0afe71a1...` | `5acb0afe71a1...` |
| `debug/minidaq_ctl.debug` | `f3c7038ece42...` | `f3c7038ece42...` |
| `sbom/minidaq.cdx.json` | `43e10818551a...` | `43e10818551a...` |
| `BUILDINFO.json` | `8bcd75c63b96...` | `e0267aa94655...` |

That is commit `d1073fb` on both (`measurements/ch20/repro-local-d1073fb.txt` and
`repro-github-d1073fb.txt`). The programs and debug files are the same bytes, built by the same GCC
13.3.0, binutils 2.42 and glibc 2.39 on a different CPU. The archives differ in one file, the one
that says so. `BUILDINFO.json` records CMake 3.28.3, Ninja 1.11.1 and Python 3.13.17 on the
reference machine, and CMake 3.31.6, Ninja 1.13.2 and Python 3.12.3 on the runner. None of them is
in the programs. That is the useful definition of reproducible: the same source and compiler give
the same programs, and the build record says which tools differed.

::: box-mistakes
- **Removing debug information to make builds equal.** It works and costs you the core dumps of
  Chapter 21. Map the paths and split the debug information off instead.
- **`SOURCE_DATE_EPOCH` for a date nobody needs.** GCC honors it for `__DATE__`, but a build date
  in a program invites the belief that two builds of one commit differ. Print the version and the
  commit.
- **Leaving the instruction set to the compiler's default.** The same GCC 15.2 from Ubuntu 26.04
  builds for x86-64 from the archive's amd64 packages and for x86-64-v3 from its amd64v3 ones,
  which GitHub's runner image installs: different programs, and the v3 ones need an AVX2
  processor. MiniDAQ states its baseline, `-march=x86-64 -mtune=generic` on x86-64
  (`MINIDAQ_X86_64_ARCH`, MDQ-PR-115), so the flags, and with them the programs, are the
  build's and not the machine's.
- **Comparing compressed archives.** Two gzip files of the same content differ when the zlib
  versions differ. Compare what you control, or the uncompressed archive.
- **Calling a difference noise.** A program that differs between two builds of one commit differs
  for a reason. Find it before you accept it.
:::

## The release package and its evidence

### Two archives, one hash

The development plan's section 8 asks for the release to be archived with its evidence. Until now
that meant a source zip, the book files and the SBOM, next to a release record that cites files in
`measurements/`. `tools/release_bundle.py` makes the shipped part a package that a reviewer, or an
installer, can check:

- **The product archive**, `minidaq-VERSION-COMMIT.tar`, holds:
  - `bin/` with `minidaq_server` and `minidaq_ctl`, without debug information;
  - `debug/` with the debug information of each, in its own file;
  - `sbom/minidaq.cdx.json`;
  - `BUILDINFO.json`: the version, the commit and its time, the preset, the compiler flags, the
    options that change the programs, the commands to rebuild it, the version of each tool whose
    output is in it (compiler, CMake, Ninja, binutils, C library, OpenSSL, Python), and each
    program's build ID and SHA-256;
  - `MANIFEST.sha256`, one line per file in the format `sha256sum -c` reads.
- **The evidence archive**, `minidaq-VERSION-COMMIT-evidence.tar`, holds the output directory of
  `tools/release_checks.sh` for that commit, its own manifest, and `PRODUCT.sha256`, the hash of
  the product archive it is evidence for.

The product archive holds only what the commit and toolchain determine: no build time, host or
user. So it is reproducible, and its SHA-256 is the release's identity. The evidence archive records
one execution of the checks, with dates and machine, and points at the product by hash.

Splitting the debug information keeps the shipped programs small and the field's core dumps
debuggable:

```{.python include="tools/release_bundle.py" snippet="split"}
```

`--only-keep-debug` writes the debug sections to their own file. `--strip-debug` removes them from
the program, keeps the symbol table for readable stack traces, and adds a debug link: the debug
file's name with its CRC-32. The build ID, a hash the linker writes into every program, is the same
in the program and its debug file, and a debugger finds the debug file by either. The server is
834 KB without its debug information and its debug file 18.2 MB; for the client the two are
275 KB and 4.9 MB. The product archive of commit `447cc4a` is 24.2 MB, uncompressed, of which
23.1 MB are the debug files (`measurements/ch20/package-contents.txt`).

The archive must be deterministic too. Python's `tarfile` records the owner, the file times and the
order of the files, so the tool sets all three:

```{.python include="tools/release_bundle.py" snippet="deterministic_tar"}
```

The archive is not compressed: different zlib versions compress the same bytes differently, and a
release's identity should not depend on that. Figure [](#fig-ch20-package) puts the two archives
and the check together.

```{.figure #fig-ch20-package src="book/figures/tikz/ch20/package.tex" caption="The release package. Two builds from two checkouts are equal byte for byte; the product archive's SHA-256 is the release's identity, and the evidence archive points at it." alt="Two checkouts are built separately and compared equal byte for byte. The product archive lists bin with two programs of 1.1 MB, debug files of 23.1 MB, the SBOM, BUILDINFO.json and MANIFEST.sha256, with bars showing their sizes. Its SHA-256 is the release's identity; the evidence archive records one run of the release checks and names that hash in PRODUCT.sha256." width="85%"}
```

### Verification

`release_bundle.py verify` checks a product archive against itself and, given the evidence
archive, the evidence against the product:

- every file is in the manifest with its SHA-256, and nothing is missing or added;
- the archive is named after the version and commit in `BUILDINFO.json`;
- each program has the SHA-256 that `BUILDINFO.json` records, the same build ID as its debug
  file, a debug link that names that file with the right CRC, and no debug information;
- the evidence names this product's SHA-256, holds the required records, ran on this commit with
  a clean tree, has every release check passed and a passing system test report.

A manifest inside the archive protects against damage, not against someone who changes a file and
its manifest line together. The product's hash, recorded outside the archive in the release record
and the evidence, closes that gap (Exercise 20.1). `tools/test_release_bundle.py` packages two
small programs and damages the result in six ways, each of which must be refused:

- a changed byte;
- an added file;
- a missing SBOM;
- the two debug files swapped, with the manifest "repaired" to match;
- evidence of another product;
- evidence of a dirty tree, a failed check, or without a test report.

The swapped debug files are the instructive case: the manifest is consistent, and only the build
IDs show that the debug information belongs to another program.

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

IEC 61508, which is not a medical standard, gives the clearest vocabulary for software tools, and
MiniDAQ borrows its three classes:

- **T1**: the tool's output does not reach the product or the evidence, or a defect in it would
  be noticed by what follows (an editor, version control);
- **T2**: a verification tool; a defect in it can fail to reveal a defect, but cannot add one (a
  test framework, an analyzer, a coverage tool);
- **T3**: the tool's output is part of the product (a compiler, a linker, the build system).

The class says how much confidence a tool needs. For off-the-shelf tools it comes mostly from use
and redundancy: a compiler used for a whole distribution, two compilers that must pass the same
tests. For in-house tools it comes from tests and a demonstration that the tool reports a failure.

### MiniDAQ's tool list

`docs/regulatory/verification/tools.json` lists 23 tools at the end of this chapter (Chapter 21
adds a 24th, the postmortem tools). Three are class T3 (GCC, binutils, CMake with Ninja), eighteen
T2, and two T1: git, and the AI assistant, whose output enters the product only through the same
review and gates as any change. Chapter 37 moves the assistant, as TL-48, to class T3, since what
it writes becomes part of the product. For each tool the list records the use, what a defect would
do, the reasons for confidence, the evidence in the repository, and `shown_to_fail`: the self-test
fault, test, path or problem report that shows the tool reporting a failure. One entry:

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

Writing the list found two gaps. `tools/perf_gate.py` was "the same code as the solution of
Exercise 5.3", but only the solution was tested; the exercise's acceptance tests now run against
the tool too (`tools.perf_gate`). And the release tool had no tests until its entry asked what
showed it could fail.

`tools/check_tools.py` keeps the list honest. As the test `docs.tools` it checks that every T2 and
T3 tool has reasons and evidence that exist, and that every `shown_to_fail` names something real.
It regenerates the table `tools.md` that a reviewer reads. In CI it also compares the installed
versions with the recorded ones:

```{.python include="tools/check_tools.py" snippet="environment"}
```

A GitHub runner image changes every week or two. A new compiler or analyzer is a change to the
tools: this step fails until someone records the new version and asks what must be repeated. The
patterns are as strict as the use: the compiler's version exactly, CMake's at least the one the
presets need.

::: box-regulated
What the regulated setting adds to this chapter's examples:

- The development plan names the tools and the pipeline's checks, and says which run on every
  change and which before a release. A check is evidence only when its run is cited.
- Tools whose output is in the product or is evidence are identified with their versions,
  controlled like the code, and assessed for the confidence their use needs; the assessment is a
  record (ISO 13485 clause 4.1.6). An in-house test tool is software, with tests and a review.
- A changed tool is a change: a new compiler, analyzer or runner image is recorded, and its
  effect on the evidence is assessed before the next release relies on it.
- The release can be repeated: the build is described completely, a second build gives the same
  product, and the release record holds the product's hash. The archive keeps product and
  evidence for the lifetime of the device plus the retention period of the quality system.
- A failure in CI is a finding like any other. It is investigated, and if its cause is in the
  test or its environment, that is a problem report too (MDQ-PR-020); "flaky" is not a cause.
- Cloud CI is a supplier's service. Its runners, images and retention of logs are part of what
  the quality system relies on, and a release's evidence is kept in the manufacturer's own
  archive, not only in the CI service.
:::

## Performance on shared machines

### Why the baseline gate cannot run in CI

Chapter 5's gate compares a run with a baseline from the reference machine, and holds only there. A
GitHub runner is a virtual machine on hardware you do not choose, so a baseline from one machine
says little about the next. That is why the old `perf.yml` asked for a dedicated self-hosted runner,
and why it never ran (MDQ-PR-014).

A single runner can compare two things on itself. `tools/perf_ab.sh` takes the builds of the change
and of its parent, both made in the same job, and runs the gated benchmarks of both, interleaved
round by round:

```{.bash include="tools/perf_ab.sh" snippet="interleave"}
```

Each round runs two repetitions of each side, A then B in odd rounds and B then A in even ones, so
a drift of the machine (a neighbor that starts, a CPU that heats up) affects both sides alike. The
decision is Chapter 5's gate, unchanged: a benchmark regressed if its median speed dropped by more
than 5% and a one-sided Mann-Whitney test gives `p < 0.01`. The `perf` workflow runs it on every
push that changes code or the build, and keeps the raw results.

### How often does it cry wolf?

A gate on noisy machines is judged by its false alarm rate: how often it fails when nothing
changed. That is measured by an A/A comparison of a build with itself. On the reference machine,
15 A/A jobs of the release build of `23c40ab`, five rounds each, raised one false alarm:
`BM_HistogramRecord` 5.4% slower with `p = 0.0045`. In another job the same benchmark came out
13.5% slower with `p = 0.026`, which the gate let pass as too weak evidence
(`measurements/ch20/aa-local.txt`). One alarm in 15 jobs is a rate between 0.2% and 32%, the exact
interval of Exercise 20.5: not rare enough to ignore. The reference machine is itself a virtual
machine, with the caveats of Chapter 5. Figure [](#fig-ch20-aa) shows all ninety comparisons of
those jobs, with the gate's two conditions as lines.

```{.figure #fig-ch20-aa src="book/figures/plots/ch20/aa.py" caption="Fifteen A/A jobs of a build against itself on the reference machine, every benchmark of every job. Only a point that is both slower than 0.95 and above the p line raises an alarm; one did." alt="Scatter plot of median speed ratio against minus log10 of the p-value for 90 comparisons of a build with itself. Most points cluster between 0.96 and 1.05 with small p-value scores. A dashed line at 0.95 and a dotted line at p equals 0.01 bound the alarm region; one histogram point at 0.946 and p 0.0045 is in it, another at 0.865 has p 0.026 and is not." width="75%" inputs="measurements/ch20/aa-local.txt"}
```

On GitHub's runners (2 vCPUs each), three A/A jobs started by hand with the head as base, and one
A/B job of a push that changed no benchmarked code, raised no alarm. Their 23 median ratios stayed
within 3.2% of 1, and 19 within 1.0%: inside one job a runner was steadier than the reference
machine. Four clean jobs bound the false alarm rate only below 60%, so the record grows with every
push. The rate is measured, not assumed.

The four jobs did not even measure the same things. The three started by hand listed six
benchmarks, the push job five: `BM_EnergyFilter/3/50/0/4096`, the AVX-512 kernel of Chapter 5, was
missing. The jobs ran on different CPUs, an AMD EPYC 9V74 with AVX-512 and an AMD EPYC 7763
without it, where the benchmark reports an error instead of a result. The gate passed over errored
benchmarks in silence, so whether a change was checked for that kernel depended on the machine the
job got (MDQ-PR-023). The gate now lists every benchmark that did not run, with its message, and
`tools/perf_ab.sh` stops if the two sides ran different benchmarks. Whether the AVX-512 kernel
matters depends on the acquisition PC's CPU (assumption: confirm with team).

Interleaving removes the bias of a drifting machine, but not the spread. A machine that drifts by
20% during the job widens each side's samples, and a rank test of two wide samples sees only large
changes. Exercise 20.4 simulates it with 2% drift per run:

- all of A, then all of B: a false alarm in every job, and a real 10% regression hidden in every
  job;
- interleaved, compared unpaired: no false alarms, but the regression found in less than 1% of
  jobs;
- paired within each round: the regression found in every job, but only with at least ten rounds,
  because a sign test of five rounds cannot reach a p-value below 1/32.

The same holds for a speed test among the unit tests. Exercise 5.2's acceptance test asked for at
most 18 ns per single, a third of the starter's time on the reference machine, where the solution
takes about 13 ns. On a GitHub runner it once took 18.2 ns and failed the `gcc-cxx23` job; the next
run passed. That is a flaky test, and it got a problem report (MDQ-PR-022), not a retry. The test
now times a copy of the starter's algorithm in the same run and asks for a third of its time, which
is what the exercise meant. A budget in nanoseconds is a claim about one machine.

It failed once more, a day later, in the `hardened` job: 14.49 ns against a budget of 14.43 ns,
the reference at 43.3 ns, a ratio of 2.99 (MDQ-PR-034). The comparison was right and the margin was
not. A solution three times faster on the reference machine is about three times faster on a
runner too, so a test that asks for exactly the goal fails by chance half the time. The test now
asks for twice the starter's speed, which leaves a 50% margin everywhere it has run and still fails
the starter; the exercise keeps three times as its goal. A relative criterion needs a margin as
much as an absolute one.

The baseline gate stays in the release checks (CAPA-0004), against the performance budget. The A/B
gate asks "did this change make things slower" on every change.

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
its verification, reporting every changed, missing and added file at once. *Time:* 45 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch20/e1_manifest/`.

**Exercise 20.2 (M): Make a build reproducible.** *Goal:* make a small program's build give the same
bytes from two checkouts, built in different seconds, while it keeps its debug information and its
version. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch20/e2_reproducible/`.

**Exercise 20.3 (M): Test the gate, then test the test.** *Goal:* write a self-test for a small
source-file gate, and make it strong enough that none of seven broken versions of the gate passes
it. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch20/e3_gate_selftest/`.

**Exercise 20.4 (H, extra): A/B on a machine that drifts.** *Goal:* find out what the order of
benchmark runs does to a regression gate on a drifting machine, and build a paired comparison that
sees a regression through the drift. *Time:* 2 hours. The starter, the acceptance tests and the
hints are in `exercises/ch20/e4_ab_drift/`.

**Exercise 20.5 (M): How sure is "not flaky"?** *Goal:* put numbers on a flaky test: an exact
interval for its failure rate, the reruns needed to claim it is below 1%, whether a change made it
worse, and what retries hide. *Time:* 60 minutes. The starter, the acceptance tests and the hints
are in `exercises/ch20/e5_flaky_triage/`.

## MiniDAQ milestone: a reproducible release and a pipeline shown to work {.unnumbered}

::: box-milestone
**Goal.** The shipped build is reproducible and checked on every push; a release is a product
archive bound to its evidence by a hash; every tool is in a tool list with the reasons it is
trusted and its version checked; every gate is shown to fail; performance is compared on CI's own
runners; the environment problem the system tests met in CI is corrected and recorded.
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

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; every GitHub job, including `reproducible-build` and the version check, is green on the
tagged commit; the gate self-test catches every fault; the two builds of `repro_check.sh` are
identical; MDQ-PR-020 to MDQ-PR-023 are closed; every starter of the chapter fails. Tag
`ch20`.

## Summary {.unnumbered}

- A gate's record is evidence when the gate ran on the change, can fail, and tested what ships.
- The test environment is part of the test: a test checks its preconditions and fails without
  them, the test plan states them, and CI prints the output of every failure.
- Show that a gate works by planting a fault it must catch: it must fail for that reason, and pass
  on correct code.
- A reproducible build gives the same bytes from the same sources and tools. Prefix maps remove
  the paths from the debug information.
- A new check is software too, and its first run is its first test.
- A release is a product archive identified by its SHA-256, and an evidence archive bound to it by
  that hash; both are verified.
- Every tool whose output is in the product or is evidence is listed with its class, the reasons
  it is trusted and what shows it can fail, and its version is checked on every CI run.
- On shared runners, compare a change with its parent by interleaved A/B runs, and measure the
  false alarm rate.
- Retries hide defects. A test that fails sometimes gets a problem report, not a rerun.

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
  2025; the draft of 2022 said "Quality System").
