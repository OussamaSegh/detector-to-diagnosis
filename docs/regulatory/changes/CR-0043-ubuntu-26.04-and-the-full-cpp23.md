# CR-0043: Ubuntu 26.04 LTS as the platform, and C++23 in full

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-29, by the software lead |
| Source | improvement; roadmap 3.0.0, Theme N (answer 6); CR-0033's end-of-support plan for OpenSSL 3.0; MDQ-PR-113 |
| Decision | approved, 2026-11-29, by the coordinator under the software lead's standing delegation (2026-11-23), with the condition that the known-anomaly review of OpenSSL 3.5.5 is done before release (MDQ-PR-108) |
| Commits | 68ccdb6 (CI, toolchain, code, records), 377b947 (the book), the commit that sets this status, and the fixes of the first CI run (MDQ-PR-115 to MDQ-PR-117) |

## Description

MiniDAQ is built, tested and installed on Ubuntu 24.04 with GCC 13.3, Clang 18 and OpenSSL 3.0.13,
and its C++23 is limited to what that toolchain accepts (ADR 0035). The change moves the whole
development and target platform to Ubuntu 26.04 LTS ("resolute") and then uses the C++23
features that the old toolchain lacked:

1. **CI.** Every job of `ci.yml`, `gates.yml`, `codeql.yml`, `perf.yml`, `pages.yml`, `kdp.yml`,
   `photos.yml`, `tags.yml` and `labels.yml` runs on `ubuntu-26.04`, and `build-test-arm64` on
   `ubuntu-26.04-arm`. The packages are the distribution's default LLVM (`clang`, `clang-tidy`,
   `clang-format`, `libclang-rt-dev`) instead of the versioned `-18` ones. The platform probe is
   removed: its three presets are jobs of `build-test` from then on, so it would only repeat
   them (MDQ-PR-113's decision). One exception: `cuda.yml` stays on `ubuntu-24.04` with CUDA 12.8,
   because nvcc 12.8 accepts host compilers up to GCC 14 only; the CUDA path is optional and
   outside the product (CR-0040), and the workflow says so in a comment. (To confirm in the
   implementation; if NVIDIA's repository for 26.04 and a CUDA release that accepts GCC 15 are
   both available, it moves too, as a change of TL-60 recorded in this request.)
2. **The toolchain**, as installed on the runner image and in `ubuntu:26.04` on 2026-11-29:
   GCC 15.2.0 (`g++ (Ubuntu 15.2.0-16ubuntu1)`), Clang 21.1.8, clang-tidy 21.1.8, clang-format
   21.1.8, cppcheck 2.19.0, GNU binutils 2.46, CMake 4.2.3 from the archive (the runner image has
   4.5.1), Ninja 1.13.2, Python 3.14.4, NumPy 2.3.5. The tool list records each with its
   version check (TL-01, TL-02, TL-03, TL-04, TL-09, TL-21, TL-37), and `check_tools.py
   --environment` then fails on a 24.04 runner instead of a 26.04 one. The scripts that name a
   versioned binary take the unversioned one (`tools/static_analysis.sh`, `tools/gate_selftest.py`,
   `tools/hooks/agent_edit.py`, `exercises/ch07/e1_tidy_zero/tests/tidy_clean.py`), keeping the
   environment variables that choose another. cppcheck checks the sources as C++23
   (`--std=c++23`; 2.13 knew no C++23).
3. **C++23 in full.** With libstdc++ 15, `<expected>` and `<print>` are available to both
   compilers, so:
   - **The `Expected` shim is removed.** `minidaq::Expected` and `minidaq::Unexpected` stay, as
     aliases of `std::expected` and `std::unexpected` in every build, so no call site changes;
     the header refuses to compile where `__cpp_lib_expected` is missing, instead of providing
     its own. ADR 0006's shim and ADR 0035's split between the GCC and Clang presets end.
   - **`std::print` in the command-line programs** (`minidaq/apps/`): the `printf` family is
     replaced by `std::print` and `std::println`, whose format strings are checked at compile
     time against the argument types, so a `%zu`/`%lld` mismatch can no longer happen (the
     casts to `unsigned long long` that chose a `printf` conversion stay, harmless, so that each
     changed line is only the call). Each program's output stays byte for byte the same.
     `std::print` throws `std::system_error` when it cannot write, where `printf` returned an
     ignored value: each program's `main` catches `std::exception` and reports it with
     `fprintf`, which cannot throw, so a failed write ends the program with its error status
     instead of `std::terminate` (clang-tidy 21's `bugprone-exception-escape`). clang-tidy's
     `modernize-use-std-print` is enabled (it was excluded because libstdc++ 13 had no `<print>`),
     so new `printf` code is reported. The library's `snprintf` into fixed buffers is not part of
     this change.
   - **Explicit object parameters** where they replace a const and a non-const twin with one
     function: `Batch<T>::view()` in `pipeline/channel.hpp`. Not elsewhere: MiniDAQ has no CRTP
     base and no recursive lambda that it would make clearer.
   - **`std::ranges::to`** where a loop only copies a transformed range into a new container:
     `layout()` in `control/adapters.cpp` and the loops of the same shape that the
     implementation finds (each listed in the commit).
   - Modules stay out (roadmap, Theme N).
4. **OpenSSL 3.0.13 becomes OpenSSL 3.5.5** (`libssl3t64 3.5.5-1ubuntu3.7`), the move that
   CR-0033's end-of-support plan named for "the next platform definition": 3.5 is a long-term
   support release of the OpenSSL project, supported until 2030-04-08. MiniDAQ calls 72 OpenSSL
   functions, in four files (`control/access.cpp`, `control/tls.cpp`, `control/signing.cpp`,
   `update/bundle.cpp`); each is checked against OpenSSL 3.5's changes and deprecations, and the
   build has warnings as errors, so a deprecated call fails it.
5. **The platform definition** becomes `minidaq-platform-2` (`platform/platform.json`): Ubuntu
   26.04, amd64, with the exact versions of the packages it lists (libc6 2.43, libstdc++6 and
   libgcc-s1 16-20260322 (the GCC 16 runtime, which the archive ships with GCC 15 as compiler),
   libssl3t64 3.5.5-1ubuntu3.7, tar 1.35+dfsg-4ubuntu0.4, zlib1g 1:1.3.dfsg+really1.3.1-1ubuntu3.2;
   systemd and the kernel series read from the archive in the implementation).
   `docs/platform/installation.md` describes installing the acquisition PC on 26.04.
6. **The SBOM and the scan.** `tools/make_sbom.py` already reads the distribution from
   `/etc/os-release`, so the purls name `distro=ubuntu-26.04` without a change; the scan runs
   with `--distro ubuntu:26.04`, and its negative control uses an older 3.5.5 package version
   (`3.5.5-1ubuntu3`) that has known advisories.
7. **The book.** Chapter 1's "What C++23 adds" lists the features MiniDAQ now uses, shows
   `std::expected` without the shim's story, and points to Chapter F2 for the language tour;
   Part I's version mentions (Chapters 1 to 7) follow the new toolchain; "How to use this book"
   names Ubuntu 26.04 as the reference, and its Mac setup creates `ubuntu:resolute` in OrbStack
   and the 26.04 ARM64 server image in UTM. Chapter F2's mentions of GCC 13 and Clang 18, and the
   other chapters' (17, 20, 25, 32, 40, 46 and the architecture appendix), follow where they state
   the current platform; where they describe what happened in an earlier release, they stay.

## Reason

The roadmap planned Theme N for 3.0.0 "if the runner image is available by 3.0.0-dev"; it is:
the platform probe has run on `ubuntu-26.04` since 2026-11-27. Three things make the move
necessary, not only possible:

- **OpenSSL 3.0 is out of its project's support** since 2026-09-07 (CR-0033); its fixes reach
  MiniDAQ only through Ubuntu's backports. The SOUP list's end-of-support plan already decided
  that the move to 3.5 comes with the next platform.
- **3.0.0 is the final version.** A book sold from 2027 that teaches the toolchain of 2024 and a
  shim for a library gap that no current compiler has would date the day it ships; and no later
  release will move it.
- **The Clang builds test code that the product does not run.** Today the Clang presets compile
  the shim and the GCC presets `std::expected`, so the sanitizers and the fuzzers check another
  implementation of the error type than the shipped build uses.

Without the change, the reader installs a 24.04 machine for a book about current practice, and
the product ships on an OpenSSL whose own project no longer fixes it.

## Impact analysis

### Requirements

None added, changed or withdrawn. SRS-SEC-006 (TLS 1.3 only) is unchanged and its test is
repeated against OpenSSL 3.5. Every requirement's verification is repeated, because every
program is compiled by another compiler and linked to another C and C++ runtime: the CI presets,
the static analysis, the starters and solutions, the system tests, and at 3.0.0 the full release
checks with the performance gate and the A/B soak (CR-0038) against book-v2.3.0, whose programs
are built on 24.04 as released.

### Software items and safety class

All items are recompiled. Source changes are in `core` (the `Expected` header), `pipeline`
(`Batch::view`), `control` (`adapters.cpp`, and any OpenSSL call that 3.5 deprecates), and the
programs of `minidaq/apps/` (`std::print`). No item's class or segregation changes. Each changed
class B item gets a test in the same commit: `Expected.IsStdExpectedInEveryBuild` (replacing
`Expected.IsStdExpectedWhereverTheLibraryHasIt`), a test that `view()` gives `std::span<T>` on a
mutable batch and `std::span<const T>` on a const one, a test of `layout()`, and output tests of
the programs that compare their text with the text before the change.

### Risk

No hazard, risk control or estimate changes. New causes of a known hazardous situation are
possible and are controlled as follows:

- **A different compiler or runtime changes the meaning of code** (a miscompilation, a changed
  library behaviour, undefined behaviour that GCC 13 happened to hide): the whole test suite in
  every preset with GCC 15 and Clang 21, the sanitizers, the fuzz targets, static analysis with
  zero findings by the newer analyzers, and the release checks' performance gate and soak.
  Measured before this request (2026-11-29, `ubuntu:26.04` container, main at 53e9544): with
  the debug and clang-release presets, all 1242 non-system tests passed but `docs.changes`, which
  failed only because the checkout was shallow (it needs the old commits; CI checks out the whole
  history). The probe's CI runs on 26.04 show the same since MDQ-PR-113's fix.
- **TLS and signatures with OpenSSL 3.5** (H-08, acquisition controlled by an unauthorized
  party: RC-23, TLS 1.3 with the server's certificate verified, and RC-34, bundles signed with
  Ed25519): the TLS tests (`test_security.cpp`), the signing tests
  (`test_signing.cpp`) and the update tests (`test_update.cpp`) run against 3.5; the server still
  refuses anything but TLS 1.3. 3.5 offers a hybrid post-quantum key exchange
  (X25519MLKEM768) first by default; a client on an older OpenSSL negotiates X25519, which the
  tests cover by connecting with the `openssl` client of the platform.
- **`std::print` changes an output that a person or a tool reads**: the output tests above; a
  format string that does not match its arguments no longer compiles.
- **The shipped build is no longer the same bits as before**: expected; the reproducible-build
  job shows that two builds on 26.04 are identical, and the release record of 3.0.0 records the
  new hashes.

The estimates stay because each new cause is controlled by a verification that already existed.

### SOUP

- **Upgraded: OpenSSL 3.0.13 to 3.5.5** (platform library). Known-anomaly review: OpenSSL's
  advisories for 3.5 back to 3.5.0 and Ubuntu's security notices for `openssl` on resolute,
  evaluated against the features MiniDAQ uses (TLS 1.3 server, Ed25519, SHA-256, the CLI's
  signing), recorded in the SOUP list's section 4; the vulnerability scan of the SBOM with
  `--distro ubuntu:26.04`, its findings triaged in `security/vulnerability-triage.json`.
  Support ends 2030-04-08 (the project), and with Ubuntu 26.04 LTS's standard support until
  2031-05 (assumption: confirm with team which support the product's platform contract
  includes).
- **Upgraded, platform runtime:** libc6 2.39 to 2.43; libstdc++6 and libgcc-s1 14.2 to 16
  (the archive's runtime; the compiler is GCC 15.2); libgomp1 (the optional OpenMP projector,
  CR-0040) likewise; systemd, tar and zlib1g to 26.04's versions. Each gets its known-anomaly
  review for 3.0 in section 4.
- **Pinned SOUP unchanged** (GoogleTest, nlohmann/json, Google Benchmark, pybind11): the same
  commits and hashes, built by the new compilers; a warning that the new compilers report in
  their code (GoogleTest's `char8_t` conversion warning under Clang 21) is recorded, not fixed
  in them.
- **The analysis environment** (`analysis/requirements.lock`): unchanged; every pinned package
  installs from binary wheels on Python 3.14 (checked 2026-11-29, `pip check` clean).
- The SOUP list's "Compilers and analyzers" row and the language standard its items are built
  with change.

### Interfaces and data formats

The control protocol, the configuration schema, the readout format and the list-mode format do
not change. One interface of the installation changes: **an update bundle names its platform**,
and a bundle built for `minidaq-platform-1` is refused on `minidaq-platform-2` and the other way
round, as designed (ADR 0020). An acquisition PC moves to 3.0.0 by being installed on Ubuntu
26.04 (`docs/platform/installation.md`), not by an update bundle; the migration note says so.
The ABI of the libraries is not an interface of the product.

### Documents

The software development plan (section 4: the toolchain, the analyzers and their versions),
the coding standard (rule 1; the `std::print` rule for programs), the tool list (TL-01, TL-02,
TL-03, TL-04, TL-09, TL-21, TL-37, and TL-60's note), the SOUP list (OpenSSL, the platform
runtime, the compilers row, section 4's reviews), the system test plan (section 3: the
reference machine), the architecture document (the platform row), the threat model (section 6,
item 7: the platform's updates), `platform/platform.json`, `docs/platform/installation.md`, the
known anomalies (MDQ-PR-113 closed), a new ADR that supersedes ADR 0035, the ADR index, the
design file, and the book chapters listed in the description. `.clang-tidy` (the exclusion of
`modernize-use-std-print` removed) and `CMakePresets.json` (no change of presets; the Clang
presets no longer need a comment about the shim) are configuration under the same review.

### Regulatory

The intended use and the safety-relevant functions do not change. The change is a change of the
development environment and of off-the-shelf software of the platform (the C and C++ runtimes,
OpenSSL), verified by the full test suite, the static and dynamic analysis, and at 3.0.0 the
complete release checks. Under the FDA's guidance on off-the-shelf software and the notified
body's view of significant changes, a platform and SOUP update that keeps the intended use, the
requirements and the risk controls, and is verified as above, is documented in the design
history and is not a significant change. (assumption: confirm with team for a real device; the
book's device has no submission.)

## Verification

Before this request (2026-11-29, `ubuntu:26.04` in a container, main at 53e9544): debug and
clang-release presets, `ctest -LE system`, 1241 of 1242 passed (`docs.changes`: shallow
checkout only); the analysis lock file installs on Python 3.14. `tools/static_analysis.sh` on
the same tree: 239 clang-tidy 21 and 2 cppcheck 2.19 findings, new checks of the newer analyzers,
recorded and fixed as MDQ-PR-114.
clang-format 21 formats 11 of 809 C++ files differently from clang-format 18 (brace spacing in
`T x {}`, pointer-to-member spacing, a one-line block); the format check judges only the lines a
change touches (ADR 0027), so a file changes when it is next edited, not in one commit.

After the change:

- Every CI job green on `ubuntu-26.04` (and `ubuntu-26.04-arm`), on the pull request and on the
  merge commit; `check_tools.py --environment` passes there.
- `ctest -LE system` with the debug and clang-release presets, and `tools/static_analysis.sh`,
  locally on 26.04 before each push.
- Tests: `Expected.IsStdExpectedInEveryBuild`; `Channel.ABatchIsViewedConstWhereItIsConst`;
  `NodeMerge.AConfigurationWithNodesFeedsTheSourceStageTheMergedStream` (the test of `layout()`,
  now over two offset lists); `UpdateDigest.IsRightAtEveryLengthAroundTheReadBuffer` (the
  digest loop that clang-tidy 21's stream check changed); `ControlServer.ServesOnlyTls13Clients`
  against OpenSSL 3.5, with a client that offers X25519 only;
  `PlatformCheck.test_the_platform_is_ubuntu_26_04_with_openssl_3_5`;
  `MakeUpdate.test_a_message_that_cannot_be_written_ends_the_program_with_an_error`
  (standard error on `/dev/full`: the exit status is 1, not a signal). The programs' output is
  covered by their existing tests, which compare it as before.

Results in `ubuntu:26.04` (2026-11-29, on 68ccdb6's tree): `tools/static_analysis.sh` clean
(clang-tidy 21.1.8, cppcheck 2.19.0); `ctest -LE system` with debug (GCC 15.2) and
clang-release (Clang 21.1.8) passed 1241 of 1244, the three being `docs.changes` (the shallow
checkout), `ch06/e3_adrs` (the ADR's file name had a dot) and `ch18/e5_kill_survivors` (its
mutation report was of the old header); the last two were fixed and passed on a rerun of the
130 documentation, tool and exercise tests. Exercise 18.5's mutation run on the changed header:
41 mutants, 31 killed, 7 timeout, 0 survived, 3 invalid, as before. `check_hardening.py`: the
`release` programs have every protection with GCC 15's defaults; `clang-release`'s lack immediate
binding, canary, FORTIFY and CET, as with Clang 18 (Chapter 7 says so). The asan-ubsan, tsan,
hardened and reproducible-build runs are the CI jobs of the pull request.
- The hardened build: `tools/check_hardening.py` on the shipped programs built with GCC 15 (its
  defaults for canary, FORTIFY, PIE, RELRO, now and CET are checked, not assumed), and the
  reproducible-build job.
- The vulnerability scan of the SBOM on 26.04, with its negative control finding something.
- Both volumes of the book, the solutions manual, the EPUB and the KDP files built on 26.04
  (`pages.yml`, `kdp.yml`), each volume within 828 pages.
- At 3.0.0, the full release checks on 26.04, with the performance gate and the soak against
  book-v2.3.0.

The pull request's first CI run found MDQ-PR-115: GitHub's `ubuntu-26.04` runner installs the
archive's amd64v3 packages, and its GCC then builds for x86-64-v3, whose FMA changed the last bit
of three exercise results compared exactly (release and hardened presets), and GCC 15 compiled
Exercise 5.2's generator half as fast. The build now states the platform's instruction set,
`-march=x86-64 -mtune=generic` on x86-64 (`MINIDAQ_X86_64_ARCH`, top-level `CMakeLists.txt`),
whatever the compiler's default, and the exercise's generator keeps its state in four named
words. Verified locally with the runner's default imitated (`CXXFLAGS=-march=x86-64-v3`): the
release and hardened presets, and on the pull request's next CI run.

The same run found MDQ-PR-116: longtable 4.24, in 26.04's TeX Live 2025, defines `\LT@start`
and `\endlongtable` under expl3 syntax, which etoolbox's `\patchcmd` cannot retokenize, so the
book header's patch of them stopped both volumes' build. The header now edits them as token
lists (`\tl_replace_once:Nnn`, `\tl_put_right:Nn`); a test document with longtable 4.24 on
`ubuntu:26.04` compiles with both macros patched, and the `kdp` and `pages` jobs are the check
on the runner.

The tsan job found MDQ-PR-117: under Clang 21's ThreadSanitizer, the reallocation of Exercise
12.3's simulated disk, a vector of several megabytes, stopped every thread for up to 224 ms, and
two timing tests of the exercise took that for the sink's delay. The test disk now reserves its
records up front; the bounds are unchanged. The exercise's tests passed 5 of 5 times in the tsan
preset on `ubuntu:26.04`.

## Decision

Approved on 2026-11-29 by the coordinator, under the software lead's standing delegation of
2026-11-23 ("I am the customer, you are the planner and builder, you approve and decide").
Condition: the known-anomaly review of OpenSSL 3.5.5, from its project's own advisories, is
recorded in the SOUP list before the release (MDQ-PR-108). The ADR is ADR 0046.
