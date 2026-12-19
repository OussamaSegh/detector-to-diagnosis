# Safe and secure C++ {#ch07}

::: box-why
The acquisition PC reads bytes from detector boards, accepts network commands, and writes data a
physician will look at. Each input can be wrong, and in C++ a wrong input can become undefined
behavior: a wrong image, a crashed scan or a compromised machine. Regulators expect evidence of a
secure process: an enforced coding standard, triaged static analysis, tested inputs, and a list of
every third-party component. This chapter builds that evidence, and finds real bugs on the way.
:::

**A day in the life.** An acquisition service stopped during a calibration run, its log ending
mid-line. Two hours later a hospital's IT department asks which open-source components the
software contains and how you learn of their vulnerabilities. After this chapter, the crash
reproduces in seconds, because its configuration is a fuzzing input like thousands of others. A
failed audit write is counted, not silent. The questionnaire is answered with the SBOM every build
produces and the SOUP list's anomaly review.

Figure [](#fig-ch07-defense) shows the layers this chapter adds, in the order it adds them.

```{.figure #fig-ch07-defense src="book/figures/tikz/ch07/defense.tex" caption="Defense in depth for a C++ program. Each layer of this chapter catches some of what the previous one lets through." alt="Five stacked, narrowing bands from top to bottom: coding standard, static analysis, fuzzing, hardening, and SBOM with SOUP list, each with a one-line note on what it catches. An arrow labelled defects and attacks runs down beside them." width="90%"}
```

**Before you start.** Chapters 1 to 6, in particular undefined behavior and the sanitizers (Chapter
1), the packed decoder (Chapter 2) and the control plane (Chapter 6). You need Clang with libFuzzer
(`clang` and `libclang-rt-dev` on Ubuntu 26.04, Clang 21), `clang-tidy`, `cppcheck`, `readelf`
(binutils) and Python 3 with `jsonschema`. Reading: about 3 hours. Exercises: 8 to 10 hours, plus an
hour of unattended fuzzing. Milestone: 4 hours.

## Coding standards in regulated software

### The intuition

A coding standard lists things never and always to do, each with a reason. C++ needs one more
than most languages, because so many of its mistakes compile, pass the tests and fail in the
field: a signed overflow, an ignored error code, a number parsed from text that was not a number.
Three standards are relevant:

- The **SEI CERT C and C++ coding standards** focus on security. Each rule has an identifier
  (ERR34-C), an explanation, examples and a risk assessment.
- **MISRA C++:2023** targets C++17 in critical systems. It absorbed the AUTOSAR C++14 guidelines
  and its text is licensed.
- The **C++ Core Guidelines**, edited by Bjarne Stroustrup and Herb Sutter, are a modern-C++
  style guide (R.11, C.21) with a strong position on ownership and types.

None of them is a law. A regulated process needs four things: *you* chose a standard or a subset,
you can say why, it applies to every change, and you can show it was applied. A rule enforced
only by a reviewer's memory is broken within a month.

### A guideline violation is not a defect

A *defect* does the wrong thing; a *guideline violation* matches a pattern that often does. Treat
every violation as a defect, and people learn to suppress mechanically; fix only demonstrated
defects, and you wait for the field. The compromise: fix violations that are cheap to fix, and
suppress the rest one by one, with a reason a reviewer can check.

### MiniDAQ's coding standard

`docs/coding-standard.md` has seven sections and about thirty rules. Each says why it exists and
what enforces it: a compiler warning, a clang-tidy check, cppcheck, a sanitizer, a test, or
"review" when nothing better exists. One rule shows the style: "a number is valid only if the
whole text is a number of the target type within its range". The reason is CERT ERR34-C,
clang-tidy's `cert-err34-c` enforces it, and MiniDAQ provides the function that makes it easy:

```{.cpp include="minidaq/include/minidaq/core/parse_number.hpp" snippet="parse_number"}
```

`std::from_chars` ignores the locale, skips no spaces, reports range errors and says where it
stopped, so `ptr != end` catches a trailing `"ms"`. It accepts `inf` and `nan`, hence the
`isfinite` check. `test_parse_number.cpp` pins down what is rejected: `"7OO"`, `"65536"` for a
`uint16_t`, `" 1"`, `"1 "`, `"+1"`, `"inf"`, `"1e999"`.

### Worked example: three ways to misread a port number

Before this chapter, `minidaq_server` read its port like this:

```cpp
port = static_cast<std::uint16_t>(std::atoi(v));
```

That line passed review and every test for six chapters. `std::atoi` returns 0 for text that is
not a number and stops at the first non-digit, and the cast wraps anything above 65535. So `--port
7OO` (letter O) listens on port 7, `--port 70000` on port 4464, and `--port abc` on a random free
port. The fix is the rule above:

```cpp
if (!parse_into<std::uint16_t>(v, port, 0, 65535)) {  // 0: any free port (tests use it)
  std::fprintf(stderr, "--port: \"%s\" is not a port number (0 to 65535)\n", v);
  return 2;
}
```

The same pattern was in `minidaq_ctl`, `minidaq_jitter` and `minidaq_latency`. None is a hot path
or faces the network, which is why nobody had looked. Static analysis looks everywhere.

::: box-mistakes
- **Adopting a whole standard without reading it.** Start from a subset you can enforce, and
  grow it.
- **Treating the standard as the goal.** The goal is fewer defects reaching the field.
:::

## Static analysis and suppression policy

### The intuition

Static analysis reads code without running it: compiler warnings, *linters* that match syntax
patterns (clang-tidy, cppcheck), and *semantic* analyzers that follow values along paths (the
Clang Static Analyzer, CodeQL). Each finds what the others miss, and all report things that are
fine. The engineering is in deciding about each finding and keeping the result at zero, so that a
new finding is news. MiniDAQ runs four layers:

| Layer | Tool | Runs | What it finds best |
|---|---|---|---|
| Compiler | GCC 15 and Clang 21 with `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Wformat=2` and more, as errors | every build | conversions, shadowing, format strings, unused results |
| Linter and path analysis | clang-tidy 21 (18 until MiniDAQ 2.3) with a curated `.clang-tidy` | CI job `static-analysis`, `tools/static_analysis.sh` | CERT and Core Guidelines patterns, ownership, concurrency hazards, unchecked optionals |
| Second linter | cppcheck 2.19 (2.13 until 2.3) | same job | a different parser and different heuristics; cheap |
| Semantic queries | CodeQL (`security-and-quality` queries) | CI workflow `codeql.yml`, weekly and on pull requests | data flow from inputs to dangerous sinks |

The sanitizers of Chapter 1 are the dynamic counterpart: they see only paths that run, but
what they report is real.

### A curated configuration

clang-tidy has several hundred checks, and "enable everything" gives a team that ignores them.
MiniDAQ's `.clang-tidy` enables whole families (`bugprone-*`, `cert-*`, `clang-analyzer-*`,
`concurrency-*`, `cppcoreguidelines-*`, `misc-*`, `modernize-*`, `performance-*`, `portability-*`
and a dozen `readability` checks), then disables by name the checks that do not fit, each with
its reason:

```{.yaml include=".clang-tidy" from="# Reasons for the exclusions above:" to="vfprintf. Their failures"}
```

`WarningsAsErrors: '*'` makes every finding fail the run, and `HeaderFilterRegex` limits reports
to MiniDAQ's own headers.

### Triage of the first run

The first run over `minidaq/src` and `minidaq/apps` (18 translation units, about 5 minutes)
reported 175 distinct findings:

| Check | Findings | Decision |
|---|---|---|
| `cppcoreguidelines-pro-type-vararg` | 32 | Disabled: `printf` output in the tools and `open`/`fcntl`; `-Wformat=2` checks the format strings. |
| `cppcoreguidelines-pro-type-union-access` | 26 | Suppressed in one region: the union in the `Expected` shim (Chapter 1) is guarded by `has_value_` (the shim was deleted in 3.0); and one line where glibc declares `rusage` fields in unions. |
| `cert-err33-c` (unchecked return value) | 25 | Mixed: `fprintf` to the terminal removed from the checked list with a reason; `fwrite`, `fflush`, `fclose` and `snprintf` checked, or discarded with `(void)` and a reason. One was a real bug (below). |
| `cppcoreguidelines-pro-bounds-array-to-pointer-decay` | 13 | Disabled: `char` buffers handed to C APIs. |
| `cppcoreguidelines-special-member-functions` | 11 | Fixed: classes that deleted copying now also delete moving, explicitly. |
| `cert-err34-c` (`atoi`, `atof`, `atol`) | 11 | Fixed with `parse_number`. Real bugs. |
| `bugprone-assignment-in-if-condition` | 9 | Fixed: the stage loops' `(in = ch.receive())` became two plain statements. |
| `performance-unnecessary-value-param` | 7 | Fixed: `std::stop_token` and `PipelineConfig` by `const&`. |
| `cppcoreguidelines-pro-type-reinterpret-cast` | 7 | Suppressed with reasons: `sockaddr` casts behind one helper, SIMD loads in one region. |
| `readability-redundant-member-init` | 6 | Disabled: `time{}` tells the reader "zero" and stays right if the type changes. |
| `concurrency-mt-unsafe` | 6 | Fixed: `std::strerror` replaced by `std::system_category().message()`. |
| 12 other checks | 22 | 17 fixed, 5 suppressed with reasons. |

Figure [](#fig-ch07-triage) shows the same table by outcome.

```{.figure #fig-ch07-triage src="book/figures/plots/ch07/triage.py" caption="The first static analysis run by check and by outcome: most findings were fixed in the code, and every suppression or disabled check carries a written reason." alt="Horizontal stacked bars for twelve clang-tidy checks. The largest, pro-type-vararg with 32 findings, was disabled; union access, 26, was suppressed; cert-err33-c, 25, and most smaller checks were fixed in the code." width="88%"}
```

The second run, after the fixes, reported five new findings: an ownership report on a deleter
written during the fixes, three padding reports on channels padded on purpose against false
sharing (that check is now disabled), and a shift the analyzer could not prove safe.
Path-sensitive checks change their reports when nearby code changes, so run the whole set every
time. The third run reported zero. The gate, `tools/static_analysis.sh`, fails if clang-tidy or
cppcheck reports anything:

```{.bash include="tools/static_analysis.sh" snippet="tidy"}
```

Test a gate like any other check: with a fake clang-tidy that prints one finding, and one that
fails without output, the script exits 1 both times.

### Real bugs behind the findings

Most findings were style. These were not:

- **Ports and durations parsed with `atoi` and `atof`** in all four programs, as shown above.
- **An audit trail that lost records silently.** `JsonLinesAuditLog::append` ignored the results
  of `fwrite` and `fflush`, so on a full disk every later record was lost. The fix counts
  failures, and `minidaq_server` exits with status 1 if any record was lost. A test writes to
  `/dev/full`, which fails every write with `ENOSPC`.

```{.cpp include="minidaq/src/control/audit_log.cpp" snippet="append"}
```

- **A crash in `minidaq_ctl` on an unexpected response.** `bugprone-exception-escape` led to
  `response["status"].value(...)`, which throws when an error response has no `status` object.
  The client now uses a JSON Pointer with a default, and `main` exits with status 2 on anything
  left.
- **Unchecked system calls in the control server.** No check reported them; reading the code
  around the `cert-err33-c` findings did. Without its `eventfd`, `stop()` would wait up to a
  second for `poll` to time out.
- **A shift the analyzer could not prove safe.** A `sub_bucket_bits` of 64 or more makes
  `1 << sub_bits` undefined. The constructor now clamps it to 1 to 20, and the remaining report
  is suppressed with that reason.

cppcheck, run after clang-tidy was clean, reported 25 more findings. Twenty-three were suppressed
with reasons (16 of them on `Expected`'s deliberately implicit constructors). Two were real if
small: locals `clients` and `epoch` shadowed member functions. A second parser costs 4 seconds.

### Suppressions a reviewer can audit

A suppression is a decision, so it needs what, where and why. The coding standard allows three
forms, from narrowest to widest:

- a `NOLINT(check): reason` on one line;
- a `NOLINTBEGIN(check)` / `NOLINTEND` region with the reason above it;
- a disabled check in `.clang-tidy`, with the reason in the comment block.

A bare `NOLINT` is not allowed: it also hides checks added next year. cppcheck's suppressions are
in `tools/cppcheck-suppressions.txt`, one commented entry each.

Two suppressions show where judgment comes in. `cert-dcl58-cpp` flags the partial `std::hash`
specialization for `StrongId`, which the standard explicitly allows: a false positive, suppressed
with one line. But dropping `fprintf`, `fputs` and `fputc` from `cert-err33-c`'s list also hides
real findings: in Exercise 7.1, an ignored `fputc` on a file. Every suppression trades noise for
blindness somewhere, and review must cover what it hides.

### CodeQL

CodeQL builds a database of the whole program and runs queries over it, such as "data from
`recv` reaches the size argument of `memcpy` without a bounds check", which clang-tidy, seeing one
translation unit at a time, cannot. `.github/workflows/codeql.yml` runs it on pushes, pull
requests and weekly; triage its alerts the same way.

::: box-mistakes
- **Turning on everything at once and suppressing the result in bulk.** Curate first, then
  fix to zero.
- **Running the analyzer only on changed files.** A header change creates findings in files
  that did not change.
- **Fixing the finding, not the bug.** A `(void)` cast silences `cert-err33-c`; only checking
  the result fixes the audit trail.
- **Trusting a clean run.** Zero findings means zero *matched patterns*.
:::

## Fuzzing parsers and network inputs

### The intuition

A unit test checks the inputs you thought of; a fuzzer generates the ones you did not.
Coverage-guided fuzzers like libFuzzer mutate a few example inputs (the *seed corpus*) and keep
every mutation that reaches new code. Built with AddressSanitizer and UndefinedBehaviorSanitizer,
every memory error and signed overflow on the way becomes a crash with a saved input. Fuzz every
function that takes bytes or text from outside the process: in MiniDAQ the packed decoder, the
16-byte raw format, the configuration reader and the control protocol; later the UDP receiver
(Chapter 9) and the list-mode reader (Chapter 12).

### A fuzz target with properties

"Does not crash" is the weakest useful property; a good target also checks what must hold for
every input. MiniDAQ's decoder target:

```{.cpp include="fuzz/fuzz_decoder.cpp" snippet="target"}
```

The first byte chooses a chunk size, so the fuzzer also explores how bytes arrive. Every word
must be accounted for (decoded, an invalid crystal, or a time marker), every single must encode
back to the same word, and decoding in chunks must equal decoding in one call. That last property
compares two paths; any difference is a bug, even if neither crashes. The other targets:

- `fuzz_raw16` checks the serialize round trip.
- `fuzz_config` checks that a rejected configuration always says why, and that an accepted one
  survives `to_json` then `parse_config` unchanged.
- `fuzz_protocol` feeds bytes through the line framer into `handle_request`, and checks that
  every response is one line of JSON with `api` and a boolean `ok`.

The targets in `fuzz/` build with the `fuzz` preset (`-fsanitize=fuzzer-no-link` on all code,
plus the sanitizers). Each is also a CTest run from its seed corpus, labeled `fuzz`, which CI runs
for 60 seconds per target.

### Worked example: `6e688`

The configuration target's first smoke run crashed within seconds. The input was `6e688`, a
number too large for a `double`. nlohmann/json reports that as `json::out_of_range`, and
`parse_config` caught only `parse_error`, so a huge number terminated the program. The fix catches
`json::exception`. The input joined the seed corpus
(`fuzz/corpus/config/regress-number-overflow`) and a unit test:

```{.cpp include="minidaq/tests/unit/test_config.cpp" from="TEST(Config, NumberOverflowIsAnErrorNotACrash)" to="=}"}
```

That is the workflow for every crash: minimize the input (`-minimize_crash=1`), fix the code, add
the input to the corpus and a unit test, and record the anomaly, here in the SOUP list too.

### Campaigns

Finding new bugs takes longer runs. After the fix, the three main targets ran from the seed
corpus (Clang 18.1.3, both sanitizers, `-timeout=5 -rss_limit_mb=2048`), each pinned to its own
vCPU:

| Target, duration | Executions | Per second | Coverage, start to end | Corpus at end | Crashes |
|---------------------|-------------|---------|-------------|------------------|---------|
| Configuration, 30 min | 13,457,603 | 7,472 | 976 to 1,756 | 2,222 inputs, 503 KB | 0 |
| Decoder, 60 min | 102,580,804 | 28,486 | 83 to 101 | 85 inputs, 25 KB | 0 |
| Control protocol, 60 min | 3,432,666 | 953 | 1,468 to 2,412 | 3,605 inputs, 635 KB | 0 |


Coverage is libFuzzer's `cov:`, the number of edges reached (logs in
`measurements/ch07/fuzz/`). No crash is evidence, not proof. The decoder's coverage stopped
growing after 7,755 executions; the other two were still finding paths at the end. Report a
campaign with its numbers and with what it does not cover: here, the server's socket handling.
Figure [](#fig-ch07-fuzz) shows the three curves.

```{.figure #fig-ch07-fuzz src="book/figures/plots/ch07/fuzz.py" caption="Coverage against executions in the three campaigns. The decoder's curve goes flat early; the other two still climb at the end." alt="Three step plots with a logarithmic execution axis. Configuration coverage rises from 976 to 1,756 edges, the decoder from 83 to 101 and flat after about 7,755 executions, and the control protocol from 1,468 to 2,412 and still rising." width="100%" inputs="measurements/ch07/fuzz"}
```

### Inputs that are not bytes

`configure` accepts a path to a real-time profile, which the service read to the end
with `std::ifstream`. A client
could name `/dev/zero` and exhaust memory, or a FIFO and block forever. The fix opens the file
first and asks every question of the descriptor, not of the name, which could change in between
(a time-of-check to time-of-use race, CERT FIO45-C):

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="read_small_file"}
```

`ProfilePathMustBeASmallRegularFile` tries `/dev/zero`, a directory and a missing file;
Exercise 7.4 adds symbolic links and FIFOs. Since 3.0 the server also decides *where*: every path
must stay below its data root (`--data-root`, Chapter 17).

::: box-mistakes
- **A target that only checks for crashes.** Add round trips, agreeing implementations and
  counts that add up.
- **Fuzzing without sanitizers.** Most memory errors do not crash; Exercise 7.2 shows five
  silent out-of-bounds reads.
- **Fuzzing once.** Keep a short run in CI and the corpus in the repository, and run long
  campaigns before releases.
:::

## Compiler and linker hardening

### The intuition

Hardening flags do not make code correct. They make some memory errors harder to exploit, or
turn them into a clean stop instead of silent corruption: a stack canary, for example, aborts
before a function returns through an overwritten address. For a medical device the clean stop
often matters most: a defect that stops the acquisition with a clear message beats one that
writes a wrong value into the data.

### The flags

`cmake/Hardening.cmake` applies them to every target when `MINIDAQ_HARDENING` is on (preset
`hardened`), because an unhardened object linked into a hardened program is the weak point:

```{.cmake include="cmake/Hardening.cmake" snippet="flags"}
```

| Flag | What it does | When it acts |
|---|---|---|
| `-fstack-protector-strong` | A random canary between local arrays and the return address, checked before returning | A linear stack buffer overflow; aborts at function return |
| `-fstack-clash-protection` | Touches each page of a large stack allocation in order | Stops a huge allocation from jumping over the guard page into other memory |
| `-D_FORTIFY_SOURCE=3` | `memcpy`, `strcpy`, `snprintf` and others become checked versions when the object size is known, including sizes known only at run time (level 3) | Overflow through a libc call; needs optimization |
| `-D_GLIBCXX_ASSERTIONS` | Bounds and precondition checks in libstdc++: `vector::operator[]`, `span::operator[]`, `front()` on an empty container, and more | Out-of-bounds access through standard containers; aborts at once |
| `-fPIE`, `-pie` | Position-independent executable | Address randomization of the program itself |
| `-z relro -z now` | Relocations resolved at start, then the table made read-only | Overwriting function pointers in the GOT |
| `-z noexecstack` | Non-executable stack | Code injected on the stack cannot run |
| `-fcf-protection=full` | Intel CET markings: indirect-branch tracking and shadow stack | Return- and jump-oriented programming, on CPUs and kernels that enforce CET |

Figure [](#fig-ch07-flags) places each flag in the memory of the running program.

```{.figure #fig-ch07-flags src="book/figures/tikz/ch07/flags.tex" caption="Where each hardening flag acts in a running process." alt="A column of process memory regions (stack, guard page, the C and C++ libraries, the global offset table, program code) with each hardening flag pointing to the region it protects and a short note on what it blocks." width="85%"}
```

### Check the binary, not the flags

A flag in a CMake file is a wish: another file can override it, and one object compiled without
it removes CET from the whole program. `tools/check_hardening.py` reads the ELF files instead:

```{.python include="tools/check_hardening.py" snippet="checks"}
```

The test `build.hardening` requires PIE, RELRO, immediate binding, a non-executable stack and,
on x86-64, both CET properties, on the five shipped programs. It reports but does not require a
canary, since a program with no stack arrays legitimately has none.

On Ubuntu 26.04 (and 24.04), plain `release` already passes, because Ubuntu's GCC enables the stack
protector and all the others by default. `clang-release` fails: Ubuntu's Clang enables PIE and RELRO but not immediate
binding, canaries, fortification or CET. Same source, two compilers, two security profiles. That
is why `Hardening.cmake` states every flag and the check reads the binary.

### What it costs

Hardening is occasionally expensive in a hot loop, so measure it. Three GCC 13.3 builds of the
same source, all `-O2`, on Part I's VM:

- *none*: every protection switched off explicitly, including the distribution defaults
  (`-fno-stack-protector -fno-stack-clash-protection -fcf-protection=none -U_FORTIFY_SOURCE
  -fno-pie -no-pie -z lazy -z norelro`);
- *distro*: the `release` preset, which inherits Ubuntu's defaults;
- *hardened*: the `hardened` preset.

Five interleaved rounds; median and, in brackets, the change against *none*:

| Benchmark | none | distro | hardened |
|---|---|---|---|
| Decode 4,194,304 packed words (µs) | 15,126 | 16,051 [+6%] | 15,366 [+2%] |
| Energy filter, 4,096 singles, branchless (µs) | 4.47 | 4.47 [0%] | 4.58 [+3%] |
| Energy filter, 4,096 singles, AVX2 (µs) | 5.07 | 4.47 [−12%] | 4.41 [−13%] |
| Sort 4,096 singles, `std::sort` with a lambda (µs) | 30.6 | 30.2 [−1%] | 35.9 [+18%] |
| Histogram `record()` (ns) | 3.14 | 2.68 [−14%] | 3.29 [+5%] |
| Whole pipeline, batches of 4,096 (ms per run) | 97.6 | 97.3 [0%] | 88.4 [−9%] |

Medians hide the spread. Figure [](#fig-ch07-hardcost) shows every run.

```{.figure #fig-ch07-hardcost src="book/figures/plots/ch07/hardcost.py" caption="The cost of hardening, every run. Most differences sit inside the ±10% noise band; the hardened sort is the one result clearly outside it." alt="Strip plot with six benchmarks as rows and three builds (none, distro, hardened) as colored markers, positioned by percent difference from the unhardened median. Nearly all dots fall in a shaded band from minus to plus 10 percent; the hardened sort's dots cluster near plus 15 to 20 percent." width="88%" inputs="measurements/ch07"}
```

Most differences are inside this VM's noise: five runs of one build often spread by 10% (the AVX2 filter on *none* ranged from 4.5 to 6.9 µs), and a
hardened pipeline 9% faster is not an effect of hardening. One result is outside the noise: the
sort. A fourth build, `release` plus only `-D_GLIBCXX_ASSERTIONS`, reproduced it (34.5 µs against
31.7 µs), so the cost is the library's precondition checks. The hardened sort still costs only
about 36 µs per batch, 8.8 ns per single, against a budget of 100 ns at 10 M singles/s and 33 ns at 30 M singles/s
(assumption: confirm with team): margins of 11x and 3.8x, and nothing measurable in the whole pipeline. Measure again on
the target hardware.

### Decision

ADR 0008 records it: shipped builds use the `hardened` preset, performance claims are measured on
it, and the cost is re-measured when the hot path changes. `_GLIBCXX_ASSERTIONS` stays in the hot
loops while Chapter 5's gate says it may.

::: box-mistakes
- **`_FORTIFY_SOURCE` in a debug build.** It does nothing at `-O0` (GCC warns).
- **Treating hardening as a fix.** A canary that aborts has found a bug. Fix it.
- **Disabling hardening for speed without measuring.**
:::

## Dependency hygiene: pinned versions and the SBOM

### The intuition

Every third-party component is code you ship and did not write. You must know which version you
shipped, be able to rebuild it, and hear when a vulnerability is reported in it. Each such
component is SOUP (software of unknown provenance), and a software bill of materials (SBOM) is
the machine-readable list of them.

### Pinning

`cmake/Dependencies.cmake` pins GoogleTest and Google Benchmark by commit hash (a tag can move)
and nlohmann/json by the SHA-256 of its archive, so an upgrade is visible in review. Figure
[](#fig-ch07-sbom) shows how the pins feed both the build and the SBOM.

```{.figure #fig-ch07-sbom src="book/figures/tikz/ch07/sbom.tex" caption="Dependency hygiene. One pinned file feeds both the build and the SBOM, so the two cannot drift; the SOUP list adds the reasons." alt="Flow from Dependencies.cmake, pinned by commit or hash, to two branches: the build of five shipped programs, and make_sbom.py producing a validated CycloneDX 1.5 document, which feeds the SOUP list. A side note names nlohmann/json as shipped and the test frameworks as excluded." width="88%"}
```

### Generating the SBOM

`tools/make_sbom.py` reads the pins and writes a CycloneDX 1.5 JSON document. The SPDX license and
whether a component ships come from a table in the script:

```{.python include="tools/make_sbom.py" snippet="known"}
```

The script refuses a dependency with no entry, so the unit test `tools.sbom` fails until someone
states its license and scope. The test frameworks have `"scope": "excluded"`. Three properties
make the SBOM trustworthy:

- **It is generated** from the file the build uses, so it cannot drift from what was built.
- **It is validated** offline against the CycloneDX 1.5 schema, vendored in
  `tools/sbom/schemas/` with its hashes.
- **It is reproducible.** With `SOURCE_DATE_EPOCH` set, two runs give byte-identical files.

The platform (runtime, C library, kernel) is not in this SBOM; Chapter 25 adds it.

### The SOUP list

The SBOM says *what* is in the product; `docs/regulatory/soup-list.md` says *why* and *with
which requirements*. For nlohmann/json, the only shipped SOUP item, it records identification and
license, the items that use it, why it was chosen (ADR 0004), the requirements on it, how its use
is verified, the anomaly found by fuzzing, and the known-anomaly review. Development tools have
lighter records: they do not ship, but a defect in them can hide one in MiniDAQ.

::: box-mistakes
- **Pinning by tag or branch.** Pin commits or archive hashes.
- **Leaving out components that "are only headers".** They are compiled into your binary.
- **An SBOM without a process.** Someone must check it against vulnerability reports, on a
  schedule and on demand, and record the result.
:::

::: box-regulated
- **A secure development process.** IEC 81001-5-1 (health software security activities in the
  product life cycle) expects, among other things, secure coding, security verification
  including static analysis and input testing, and management of third-party components. This
  chapter's coding standard, analysis gate with its suppression records, fuzz targets and
  campaign reports are that evidence for MiniDAQ. Ask which edition and parts your notified
  body and your QMS reference.
- **SBOM.** In the United States, section 524B of the Federal Food, Drug, and Cosmetic Act
  requires manufacturers of "cyber devices" to provide an SBOM in premarket submissions,
  covering commercial, open-source and off-the-shelf components; FDA's premarket cybersecurity
  guidance describes what it expects alongside it. In the EU, the MDR's general safety and
  performance requirements on IT security and MDCG 2019-16 guide the same work. Whether your
  scanner is a cyber device, and which markets apply, is for your regulatory team
  (assumption: confirm with team).
- **SOUP.** IEC 62304 expects each SOUP item identified, its requirements stated and its known
  anomalies evaluated (Chapter 14). The SBOM and the SOUP list are two views of the same pins
  and must agree.
- **Tool confidence.** Analyzers, fuzzers and compilers produce evidence; how much you must show
  about the tools themselves is tool qualification (Chapter 20).
- **This chapter is not a security risk assessment.** Threat modeling and security risk
  management (Chapter 17) decide which controls the product needs. The practices here are
  necessary for most products and sufficient for none.
:::

::: box-askteam
1. Which coding standard does the DAQ team follow (CERT, MISRA C++:2023, an in-house set)?
   Where are the deviations recorded, and which tools enforce it in CI?
2. Which static analyzers run today, on which code, and what is the policy for suppressions?
   Is there a baseline of accepted findings, and who reviews it?
3. Are the parsers of detector data, configuration and network commands fuzzed? Where are the
   corpora, and how are crashes tracked?
4. Which hardening flags do release builds use, and is the result checked in the binary? Has
   anyone measured their cost on the acquisition path?
5. How is the SBOM produced for submissions and for customers, who monitors vulnerability
   reports for the components in it, and how fast must a relevant one be assessed?
:::

## Exercises {.unnumbered}

**Exercise 7.1 (M): Enable clang-tidy with a curated check set and get a legacy file to zero
findings.** *Goal:* triage every clang-tidy finding in a small piece of legacy code (option parsing
and a record file), fix each one without an unjustified suppression, and make the behavior tests
pass, which catch bugs that clang-tidy does not report. *Time:* 2 hours. MiniDAQ itself is at zero:
run `tools/static_analysis.sh` after every change you make in this chapter. The starter, the
acceptance tests and the hints are in `exercises/ch07/e1_tidy_zero/`.

**Exercise 7.2 (M): Fuzz a packet parser, then fuzz the single decoder for one hour.** *Goal:* write
a libFuzzer target with properties for a readout packet parser, fix every crash it finds, keep each
crash input as a regression test; then run `fuzz_decoder` for one hour and report the campaign.
*Time:* 2 hours plus one hour of fuzzing. The starter, the acceptance tests and the hints are in
`exercises/ch07/e2_fuzz_packets/`.

**Exercise 7.3 (E): Generate an SBOM (CycloneDX) for MiniDAQ, then review a change to it.** *Goal:*
generate and validate MiniDAQ's SBOM and explain its fields; then write `sbom_diff.py`, which lists
added and removed components and changes of version, license, scope and hash between two SBOMs.
*Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch07/e3_sbom_diff/`.

**Exercise 7.4 (M, extra): Read a file whose name you did not choose.** *Goal:* a function
`read_untrusted_file(path, max_bytes)` that cannot be made to block, to read forever, or to follow a
planted symbolic link. *Time:* 1.5 hours. The starter, the acceptance tests and the hints are in
`exercises/ch07/e4_untrusted_path/`.

**Exercise 7.5 (E, extra): A strict duration parser.** *Goal:* `parse_duration("250ms")` that
accepts exactly the documented grammar, computes exact nanoseconds with integer arithmetic, and
refuses to overflow. *Time:* 1 hour. An agent writes a parser like this one reliably once the
grammar is stated: if time is short, read its tests as an example of a strict grammar written down,
and spend the hour on Exercise 7.6 instead. The starter, the acceptance tests and the hints are in
`exercises/ch07/e5_strict_duration/`.

**Exercise 7.6 (A): Audit an agent's change to a reader of untrusted input.** *Goal:* an agent added
a floating-point setting and a second schema version to a settings reader that must never throw; its
change passes its own five tests, and it says the reader still never throws. Find out whether it
does, with what a fuzzer would send, and write the tests that prove it. *Time:* 1 hour. The starter,
the acceptance tests and the hints are in `exercises/ch07/audit-settings-reader/`.

## MiniDAQ milestone: static analysis, fuzzing and SBOM in CI {.unnumbered}

::: box-milestone
**Goal.** Every change to MiniDAQ is checked by curated static analysis at zero findings, its
untrusted-input parsers are fuzzed in CI, release builds are hardened and verified in the
binary, and every build can produce a validated SBOM that agrees with a SOUP list.
**Start:** tag `ch06`. **End:** tag `ch07`.
:::

1. Add `.clang-tidy`, `tools/cppcheck-suppressions.txt` and `tools/static_analysis.sh`, and fix
   or suppress (with reasons) every finding in `minidaq/src` and `minidaq/apps`. Add
   `minidaq/include/minidaq/core/parse_number.hpp` with `test_parse_number.cpp`, and replace
   every `atoi`, `atof` and `atol`.
2. Make the audit trail report lost records (`failed_writes()`), with `test_audit_log.cpp`
   using `/dev/full`, and make `minidaq_server` exit with status 1 if any were lost.
3. Add `fuzz/` with the four targets, their seed corpora and CTest smoke runs; the
   `MINIDAQ_BUILD_FUZZERS` option and the `fuzz` preset. Fix what they find, with regression
   tests (`Config.NumberOverflowIsAnErrorNotACrash`).
4. Read the `rt_profile_file` through the descriptor checks of `read_small_file`, with
   `ProfilePathMustBeASmallRegularFile`.
5. Add `cmake/Hardening.cmake`, the `MINIDAQ_HARDENING` option, the `hardened` preset and
   `tools/check_hardening.py` as the test `build.hardening`; ADR 0008.
6. Add `tools/make_sbom.py`, the vendored schemas in `tools/sbom/schemas/` and the test
   `tools.sbom`; `docs/regulatory/soup-list.md` and `docs/coding-standard.md`.
7. Extend `.github/workflows/ci.yml` with the `hardened` preset and the jobs
   `static-analysis`, `fuzz-smoke` and `sbom`, and add `.github/workflows/codeql.yml`.

**Definition of done.** `ci/run_all.sh` is green on all six presets (debug, clang-release,
release, hardened, asan-ubsan, tsan), `ctest --preset fuzz -L fuzz` passes, and
`tools/static_analysis.sh` reports nothing. `build.hardening` passes on the `hardened` preset.
`tools/make_sbom.py --validate` passes and two runs with the same `SOURCE_DATE_EPOCH` give
identical files. A one-hour `fuzz_decoder` campaign and a one-hour `fuzz_protocol` campaign
ran without a crash, and their numbers are recorded in `fuzz/README.md`. Tag `ch07`.

## Summary {.unnumbered}

- A coding standard is useful when every rule has a reason and something enforces it.
- Curated clang-tidy found 175 findings, with real bugs behind them, on code that passed six
  chapters of tests; gate on it and cppcheck at zero, and suppress line by line with reasons.
- Fuzz every input parser with properties, not just "no crash"; turn each crash into a corpus
  entry and a unit test. File names are untrusted input too.
- State hardening flags explicitly, check the binary, and measure the cost (ADR 0008).
- Pin dependencies by commit or hash, generate and validate the SBOM, and keep a SOUP list with
  requirements and an anomaly review.

## Further reading {.unnumbered}

- SEI CERT C++ Coding Standard and SEI CERT C Coding Standard, Software Engineering Institute,
  Carnegie Mellon University, <https://wiki.sei.cmu.edu/confluence/display/seccode>.
- MISRA C++:2023, *Guidelines for the use of C++17 in critical systems*, MISRA, 2023
  (licensed; <https://misra.org.uk/>).
- Bjarne Stroustrup and Herb Sutter (editors), *C++ Core Guidelines*,
  <https://isocpp.github.io/CppCoreGuidelines/>.
- clang-tidy documentation, <https://clang.llvm.org/extra/clang-tidy/>; Cppcheck manual,
  <https://cppcheck.sourceforge.io/>; CodeQL documentation, <https://codeql.github.com/docs/>.
