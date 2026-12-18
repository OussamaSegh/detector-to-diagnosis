# Safe and secure C++ {#ch07}

::: box-why
A PET scanner's acquisition PC reads bytes from detector boards, accepts network commands, and
writes data a physician will look at. Each input can be wrong: a firmware bug, a misconfigured
client, a full disk, sometimes an attacker. In C++ a wrong input can become undefined behavior,
and that can become a wrong image, a crashed scan or a compromised machine. Cybersecurity
standards and premarket guidance expect evidence of a secure process: an enforced coding
standard, triaged static analysis, tested inputs, and a list of every third-party component.
This chapter builds that evidence for MiniDAQ, and finds real bugs on the way.
:::

**A day in the life.** It is your second month. A scanner's acquisition service stopped during a
calibration run, its log ending mid-line. Two hours later a hospital's IT department asks which
open-source components the acquisition software contains, in which versions, and how you learn
of their vulnerabilities. In MiniDAQ after this chapter, the crash reproduces in seconds: its
configuration is a fuzzing input like thousands of others, and the fuzzer had already found the
class of bug. A failed audit write is now counted and reported, not silent. The questionnaire is
answered with the SBOM every build produces and the SOUP list's anomaly review.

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

A coding standard lists things never to do and always to do, each with a reason. C++ needs one
more than most languages, because so many of its mistakes compile, run, pass the tests and fail
in the field: a signed overflow, a read past a buffer's end, an ignored error code, a number
parsed from text that was not a number. Useful standards are built from collected experience of
exactly those failures.

Three are relevant to you:

- The **SEI CERT C and C++ coding standards**, from Carnegie Mellon's Software Engineering
  Institute, focus on security. Each rule has an identifier (ERR34-C, CON33-C), an explanation,
  compliant and noncompliant examples, and a risk assessment.
- **MISRA C++:2023**, from the MISRA consortium, targets C++17 in critical systems. It absorbed
  the AUTOSAR C++14 guidelines and is common in automotive and medical work that wants a
  restrictive, decidable subset.
- The **C++ Core Guidelines**, edited by Bjarne Stroustrup and Herb Sutter, are a modern-C++
  style guide (rule identifiers like R.11 and C.21) with a strong position on ownership and
  types.

MISRA's text is licensed and not reproduced here or in MiniDAQ; CERT and the Core Guidelines are
free to read online.

None of them is a law. A regulated process needs four things: *you* chose a standard (or a
subset, or rules derived from one), you can say why, it applies to every change, and you can
show how you know it was applied. The last decides whether the standard is worth anything: a rule
enforced only by a reviewer's memory is broken within a month.

### A guideline violation is not a defect

A *defect* is code that does the wrong thing. A *guideline violation* matches a pattern that often
does the wrong thing. Most violations are not defects, and many defects violate no guideline.
Treat every violation as a defect, and the process drowns in false alarms and teaches people to
suppress mechanically. Fix only demonstrated defects, and you wait for the field to demonstrate
them. The working compromise: fix violations that are cheap to fix even when unsure, and
suppress the rest one by one, with a reason a reviewer can check.

### MiniDAQ's coding standard

`docs/coding-standard.md` is short: seven sections (language and build, errors, untrusted input,
resources and types, concurrency, the hot path, suppressions) and about thirty rules. Each rule
says why it exists and what enforces it: a compiler warning, a clang-tidy check, cppcheck, a
sanitizer, a test, or "review" when nothing better exists. It cites CERT and Core Guidelines
rules by identifier only.

One rule shows the style. Untrusted input is parsed strictly and completely: "a number is valid
only if the whole text is a number of the target type within its range". The reason is CERT
ERR34-C ("detect errors when converting a string to a number"); clang-tidy enforces it with
`cert-err34-c`; and MiniDAQ provides the function that makes it easy to follow:

```{.cpp include="minidaq/include/minidaq/core/parse_number.hpp" snippet="parse_number"}
```

`std::from_chars` is the right primitive. It ignores the locale, does not skip leading spaces,
reports range errors, and says where it stopped, so `ptr != end` catches a trailing `"ms"` or a
stray `"O"`. For floating-point types it also accepts `inf` and `nan`, which almost no
configuration wants, hence the `isfinite` check. A unit test (`test_parse_number.cpp`) pins down
what is rejected: `"7OO"`, `"65536"` for a `uint16_t`, `" 1"`, `"1 "`, `"+1"`, `"inf"`,
`"1e999"`.

### Worked example: three ways to misread a port number

Before this chapter, `minidaq_server` read its port like this:

```cpp
port = static_cast<std::uint16_t>(std::atoi(v));
```

That line passed review, and every test, for six chapters. `std::atoi` returns 0 for text that is
not a number and stops at the first non-digit; the cast then wraps anything above 65535. So
`--port 7OO` (letter O) listens on port 7, `--port 70000` on port 4464, and `--port abc` on port
0, which the kernel replaces with a random free port. The server prints the port it got, so a
careful operator might notice; a start script that connects to 7700 only reports the server
unreachable. The fix is the rule above:

```cpp
if (!parse_into<std::uint16_t>(v, port, 0, 65535)) {  // 0: any free port (tests use it)
  std::fprintf(stderr, "--port: \"%s\" is not a port number (0 to 65535)\n", v);
  return 2;
}
```

The same pattern was in `minidaq_ctl` (`--port`, and the `wait` timeout parsed with
`std::atof`), `minidaq_jitter` and `minidaq_latency`. None is a hot path or faces the network
directly, which is exactly why nobody had looked. Static analysis looks everywhere.

::: box-mistakes
- **Adopting a whole standard without reading it.** Start from a subset you can enforce, and
  grow it.
- **Rules without reasons.** They are followed literally where it does not matter and worked
  around where it does.
- **Rules without enforcement.** Name who checks a rule, when, and where the record is, or
  drop it.
- **Treating the standard as the goal.** The goal is fewer defects reaching the field.
:::

## Static analysis and suppression policy

### The intuition

Static analysis reads code without running it and reports patterns that are often wrong. It
ranges from compiler warnings, through *linters* that match syntax-tree patterns (clang-tidy,
cppcheck), to *semantic* analyzers that follow values along program paths (the Clang Static
Analyzer inside clang-tidy, CodeQL). Each finds what the others miss, and all report things that
are fine. The engineering is in choosing what to run, deciding about each finding, and keeping
the result at zero so that a new finding is news.

MiniDAQ runs four layers:

| Layer | Tool | Runs | What it finds best |
|---|---|---|---|
| Compiler | GCC 15 and Clang 21 with `-Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion -Wshadow -Wold-style-cast -Wformat=2` and more, as errors | every build | conversions, shadowing, format strings, unused results |
| Linter and path analysis | clang-tidy 21 (18 until MiniDAQ 2.3) with a curated `.clang-tidy` | CI job `static-analysis`, `tools/static_analysis.sh` | CERT and Core Guidelines patterns, ownership, concurrency hazards, unchecked optionals |
| Second linter | cppcheck 2.19 (2.13 until 2.3) | same job | a different parser and different heuristics; cheap |
| Semantic queries | CodeQL (`security-and-quality` queries) | CI workflow `codeql.yml`, weekly and on pull requests | data flow from inputs to dangerous sinks |

The sanitizers of Chapter 1 are the dynamic counterpart: they see only paths that run, but what
they report is real. Fuzzing, later in this chapter, makes more paths run.

### A curated configuration

clang-tidy has several hundred checks, some contradicting others. "Enable everything" gives
thousands of findings and a team that ignores them. MiniDAQ's `.clang-tidy` enables whole
families that fit a safety-critical code base (`bugprone-*`, `cert-*`, `clang-analyzer-*`,
`concurrency-*`, `cppcoreguidelines-*`, `misc-*`, `modernize-*`, `performance-*`, `portability-*`
and a dozen `readability` checks). Then it disables, by name, the checks that do not fit, each
with its reason next to it:

```{.yaml include=".clang-tidy" from="# Reasons for the exclusions above:" to="vfprintf. Their failures"}
```

`WarningsAsErrors: '*'` makes every finding fail the run, and `HeaderFilterRegex` limits reports
to MiniDAQ's own headers.

### Triage of the first run

The first run over `minidaq/src` and `minidaq/apps` (18 translation units, about 5 minutes on the
4-vCPU build machine with `-j 1`) reported 175 distinct findings:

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

The second run, after the fixes, reported five new findings. One was an ownership report on an
`fclose` inside a deleter written during the fixes. Three were padding reports on the pipeline's
channels, which MiniDAQ pads on purpose against false sharing; that check is now disabled with
that reason. The last was a shift the Clang Static Analyzer could not prove safe (below).
Path-sensitive checks can change their reports when nearby code changes, one more reason to run
the whole set every time. The third run reported zero. The gate is `tools/static_analysis.sh`,
which runs clang-tidy and cppcheck and fails if either reports anything:

```{.bash include="tools/static_analysis.sh" snippet="tidy"}
```

Test a gate like any other check: with a fake clang-tidy that prints one finding, and one that
fails without output, the script exits 1 both times.

### Real bugs behind the findings

Most findings were style. These were not:

- **Ports and durations parsed with `atoi` and `atof`** in all four programs, as shown above.
- **An audit trail that lost records silently.** `JsonLinesAuditLog::append` ignored the results
  of `fwrite` and `fflush`. On a full disk every later record was lost, and nothing said so.
  `cert-err33-c` pointed at the lines. The fix checks every call, counts failures, and lets the
  owner react: `minidaq_server` now reports the count and exits with status 1 if any record was
  lost. A test fills the disk on demand: `/dev/full` accepts `open` and fails every write with
  `ENOSPC`.

```{.cpp include="minidaq/src/control/audit_log.cpp" snippet="append"}
```

- **A crash in `minidaq_ctl` on an unexpected response.** `bugprone-exception-escape` reported
  that `main` could throw. Following the lead found `response["status"].value(...)`, which throws
  `type_error` if the response has no `status` object, as in an error response from a newer
  server. The client now uses a JSON Pointer with a default and rejects any response that is not
  an object, and `main` catches what remains and exits with status 2.
- **Unchecked system calls in the control server.** No check reported them; fixing the
  neighboring `cert-err33-c` findings did. `eventfd` and `getsockname` results were unchecked,
  and without the eventfd, `stop()` would wait up to a second for `poll` to time out. Reading
  the code around a finding is part of triage.
- **A shift the analyzer could not prove safe.** The latency histogram's constructor accepted any
  `sub_bucket_bits`, and 64 or more makes `1 << sub_bits` undefined. No caller passes such a
  value, but nothing prevented it. The constructor now clamps it to 1 to 20. The analyzer cannot
  see that invariant, so its remaining report is suppressed over the index functions with that
  reason.

cppcheck, run after clang-tidy was clean, reported 25 more findings. Sixteen said `Expected`'s
converting constructors are not `explicit`, which is the type's point (suppressed for that
file). Six were style (`useStlAlgorithm`, suppressed globally with a reason). One was a parser
failure on the compile-time crystal table (suppressed for that file). Two were real if small:
locals `clients` and `epoch` shadowed member functions of the same class, and were renamed. Two
tools with different parsers find different things, and the second costs 4 seconds.

### Suppressions a reviewer can audit

A suppression is a decision, so it needs what, where and why. MiniDAQ's policy (section 7 of the
coding standard) allows three forms, from narrowest to widest:

- a `NOLINT(check): reason` on one line;
- a `NOLINTBEGIN(check)` / `NOLINTEND` region with the reason above it;
- a disabled check in `.clang-tidy`, with the reason in the comment block.

A bare `NOLINT` without a check name is not allowed: it also hides findings of checks added next
year. The cppcheck equivalent is `tools/cppcheck-suppressions.txt`, one commented entry per
suppression.

Two of MiniDAQ's suppressions show where judgment comes in. `cert-dcl58-cpp` flags the
`std::hash` specialization for `StrongId` as a modification of namespace `std`. The standard
explicitly allows specializing standard templates for program-defined types. A three-line test
file shows that clang-tidy accepts a full specialization but flags a partial one (version 18 did,
and version 21 still does). That is a false positive, suppressed with a one-line explanation. On
the other hand, `cert-err33-c`'s list of checked functions was edited to drop `fprintf`, `fputs`
and `fputc`. That hides real findings too: in Exercise 7.1 it hides an ignored `fputc` result on a
file, which is a bug. Every suppression trades noise for blindness somewhere, and review must
cover what it hides.

### CodeQL

CodeQL compiles the code under observation, builds a database of the program, and runs queries
over it, such as "data from `recv` reaches the size argument of `memcpy` without a bounds check".
It complements clang-tidy, which sees one translation unit at a time.
`.github/workflows/codeql.yml` runs the `security-and-quality` suite for C and C++ on pushes to
`main`, on pull requests and weekly; results appear in the repository's code scanning alerts. The
book's build environment has no GitHub runner, so this workflow runs only on GitHub: check its
first run on your repository and triage its findings the same way.

::: box-mistakes
- **Turning on everything at once and suppressing the result in bulk.** Curate first, then
  fix to zero.
- **A bare `NOLINT`, or one without a reason.**
- **Running the analyzer only on changed files.** A header change creates findings in files
  that did not change.
- **Fixing the finding, not the bug.** A `(void)` cast silences `cert-err33-c`; only checking
  the result fixes the audit trail.
- **Trusting a clean run.** Zero findings means zero *matched patterns*.
:::

## Fuzzing parsers and network inputs

### The intuition

A unit test checks the inputs you thought of; a fuzzer generates the ones you did not.
Coverage-guided fuzzers like libFuzzer start from a few example inputs (the *seed corpus*) and
mutate them: flip bits, insert bytes, splice two inputs. They run the code on each mutation and
keep every one that reaches new code. Over millions of executions per minute, the corpus grows
into the shapes your parser understands, and beyond. Built with AddressSanitizer and
UndefinedBehaviorSanitizer, every out-of-bounds read, use after free and signed overflow on the
way becomes a crash with a report and a saved input.

Fuzz every function that takes bytes or text from outside the process. In MiniDAQ that is the
packed-word decoder (bytes from a board), Chapter 2's 16-byte raw format, the configuration
reader (files) and the control protocol (network requests). In the scanner it will also be the
UDP receiver of Chapter 9 and the list-mode reader of Chapter 12.

### A fuzz target with properties

A fuzz target is a function libFuzzer calls with each input. "Does not crash" is the weakest
useful property; a good target also checks what must hold for every input. Here is MiniDAQ's
decoder target:

```{.cpp include="fuzz/fuzz_decoder.cpp" snippet="target"}
```

The first input byte chooses a chunk size, so the fuzzer also explores how bytes arrive. The
target checks that every word is accounted for: decoded, counted as an invalid crystal, or
counted as a time marker (the word Chapter 24 adds). Every decoded single must be in range and
encode back to the same word. And decoding in chunks must give exactly the same singles and
latest marker as decoding all words in one call. That last property compares two paths through
the decoder; any difference is a bug, even if neither crashes. The other targets follow the same
pattern:

- `fuzz_raw16` checks the serialize round trip.
- `fuzz_config` checks that a rejected configuration always says why, and that an accepted one
  survives `to_json` then `parse_config` unchanged.
- `fuzz_protocol` feeds bytes through the line framer into `handle_request`, and checks that
  every response is one line of JSON with `api` and a boolean `ok`.

The targets live in `fuzz/` and build with the `fuzz` preset: Clang with
`-fsanitize=fuzzer-no-link` on all code, so the library's branches are instrumented, plus
AddressSanitizer and UndefinedBehaviorSanitizer. Each also becomes a 20-second CTest run from its
seed corpus, labeled `fuzz`, which CI runs for 60 seconds per target.

### Worked example: `6e688`

The configuration target's first run, a 20-second CTest smoke run, crashed within seconds. The
input was five characters, `6e688`: a number too large for a `double`. nlohmann/json reports that
as `json::out_of_range` (error 406), not `json::parse_error`, and `parse_config` caught only
`parse_error`. The exception escaped, so a configuration file or control request with a huge
number terminated the program. A unit test needed someone to think of exactly that case; the
fuzzer needed seconds.

The fix catches the base class `json::exception`. The input joined the seed corpus
(`fuzz/corpus/config/regress-number-overflow`), so every later fuzz run starts from it, and a unit
test, so the bug cannot return unnoticed even where nobody fuzzes:

```{.cpp include="minidaq/tests/unit/test_config.cpp" from="TEST(Config, NumberOverflowIsAnErrorNotACrash)" to="=}"}
```

This is the workflow for every fuzzer crash: minimize the input (`-minimize_crash=1`), fix the
code, add the input to the corpus and a unit test, and record the anomaly. Here the SOUP list
records it too, because it is a property of a third-party component MiniDAQ must handle.

### Campaigns

The CI smoke run catches regressions; finding new bugs takes longer runs. After the fix, the
three main targets ran on the 4-vCPU build machine from the seed corpus (Clang 18.1.3,
AddressSanitizer and UndefinedBehaviorSanitizer, `-timeout=5 -rss_limit_mb=2048`). The
configuration target ran for 30 minutes, then the decoder and the protocol for an hour each, in
parallel, each pinned to its own vCPU.

| Target, duration | Executions | Per second | Coverage, start to end | Corpus at end | Crashes |
|---------------------|-------------|---------|-------------|------------------|---------|
| Configuration, 30 min | 13,457,603 | 7,472 | 976 to 1,756 | 2,222 inputs, 503 KB | 0 |
| Decoder, 60 min | 102,580,804 | 28,486 | 83 to 101 | 85 inputs, 25 KB | 0 |
| Control protocol, 60 min | 3,432,666 | 953 | 1,468 to 2,412 | 3,605 inputs, 635 KB | 0 |


Coverage is libFuzzer's `cov:`, the number of instrumented edges reached. Summaries of the logs
are in `measurements/ch07/fuzz/`.

No crash in any of them. That is evidence, not proof. The decoder is small, and its coverage
stopped growing after 7,755 executions, which suggests the fuzzer reached everything reachable.
The protocol and configuration targets were still finding new paths in their last minutes.
Report a campaign with its numbers (duration, executions, coverage, corpus) and with what it does
not cover: here, the server's socket handling, which no target feeds. Figure [](#fig-ch07-fuzz) shows the three curves.

```{.figure #fig-ch07-fuzz src="book/figures/plots/ch07/fuzz.py" caption="Coverage against executions in the three campaigns. The decoder's curve goes flat early; the other two still climb at the end." alt="Three step plots with a logarithmic execution axis. Configuration coverage rises from 976 to 1,756 edges, the decoder from 83 to 101 and flat after about 7,755 executions, and the control protocol from 1,468 to 2,412 and still rising." width="100%" inputs="measurements/ch07/fuzz"}
```

### Inputs that are not bytes

Untrusted input is not only a buffer. The `configure` command accepts a path to a real-time
profile, and before this chapter the service opened it with `std::ifstream` and read to the end.
A client could name `/dev/zero`, and the control thread would read until memory ran out; or a
FIFO, and it would block forever. The fix opens the file first, then asks every question of the
open descriptor, not of the name, which another process could change in between (a
time-of-check to time-of-use race, CERT FIO45-C):

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="read_small_file"}
```

The test `ProfilePathMustBeASmallRegularFile` tries `/dev/zero`, a directory and a missing file;
Exercise 7.4 adds symbolic links, FIFOs and world-writable files. This fix decides what *kind* of
file a client may name. Since 3.0 the server also decides *where*: every path a client gives must
stay below its data root (`--data-root`, Chapter 17), so the server now refuses `/dev/zero` before
it opens anything.

::: box-mistakes
- **A target that only checks for crashes.** Add round trips, agreeing implementations and
  counts that add up.
- **Fuzzing without sanitizers.** Most memory errors do not crash; Exercise 7.2 shows five
  silent out-of-bounds reads.
- **Throwing away the crash input.** It is the best regression test you will ever get.
- **Fuzzing once.** Keep a short run in CI and the corpus in the repository, and run long
  campaigns before releases.
:::

## Compiler and linker hardening

### The intuition

Hardening flags do not make code correct. They make some memory errors harder to exploit, or
turn them into an immediate, clean stop instead of silent corruption. A stack canary stops a
function returning through an overwritten return address. `_FORTIFY_SOURCE` swaps `memcpy` and
friends for versions that check the destination size when the compiler knows it. Library
assertions check `operator[]` on standard containers. Position-independent executables load at a
random address. Read-only relocations stop calls being redirected through the global offset
table. For a medical device the clean stop often matters most: a defect that stops the
acquisition with a clear message beats one that writes a wrong value into the data.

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

A flag in a CMake file is a wish. Another file can override it, a toolchain can ignore it, and
one object compiled without it can remove a property like CET from the whole program.
`tools/check_hardening.py` reads the ELF files instead:

```{.python include="tools/check_hardening.py" snippet="checks"}
```

The `hardened` preset runs it as the test `build.hardening` on the five shipped programs. It
requires PIE, RELRO, immediate binding, a non-executable stack and, on x86-64, both CET
properties. It reports but does not require a canary and fortified calls, because a program with
no arrays on the stack legitimately has no canary.

Running it on the other presets is instructive. On the build machine (Ubuntu 26.04, GCC 15.2;
Ubuntu 24.04 with GCC 13.3 gave the same answers), plain `release` already passes: Ubuntu's GCC
enables the stack protector, stack-clash protection, `_FORTIFY_SOURCE`, PIE, RELRO, immediate
binding and CET by default. `clang-release` fails: Ubuntu's Clang 21, like Clang 18 before it,
enables PIE and RELRO but not immediate binding, canaries, fortification or CET. Same source, two
compilers from one distribution, two security profiles. That is why `Hardening.cmake` states
every flag instead of relying on defaults, and why the check reads the binary.

### What it costs

Hardening is cheap in principle and occasionally expensive in a hot loop, so measure it on the
code you ship. Three GCC 13.3 builds of the same source, all `-O2`, on Part I's 4-vCPU Xeon VM at
2.3 GHz:

- *none*: every protection switched off explicitly, including the distribution defaults
  (`-fno-stack-protector -fno-stack-clash-protection -fcf-protection=none -U_FORTIFY_SOURCE
  -fno-pie -no-pie -z lazy -z norelro`);
- *distro*: the `release` preset, which inherits Ubuntu's defaults;
- *hardened*: the `hardened` preset.

Five rounds, the three builds interleaved within each so that VM drift hits all alike. The table
gives the median of five and, in brackets, the change against *none*.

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

Most differences are inside this VM's noise. The five runs of one build often spread by 10% (the
AVX2 filter on *none* ranged from 4.5 to 6.9 µs), and a hardened pipeline 9% faster is not an
effect of hardening. One result is outside the noise: the sort, whose fastest hardened run was
slower than the slowest unhardened one. A fourth build, `release` plus only
`-D_GLIBCXX_ASSERTIONS`, reproduced it (median 34.5 µs against 31.7 µs in a second set of five
runs), so the cost comes from the library's precondition checks, not the compiler and linker
flags. Even so, the hardened sort costs about 36 µs per batch of 4,096, 8.8 ns per single. The
budget allows 100 ns per single at 10 M singles/s and 33 ns at 30 M singles/s
(`docs/performance-budget.md`, both rates assumption: confirm with team): margins of 11x and
3.8x, and no measurable cost in the whole pipeline. Measure again on the target hardware, where
the noise is lower and the cost may differ.

### Decision

ADR 0008 records it. Shipped builds use the `hardened` preset. Performance claims in this book and
the budget are measured on it from now on, or say they were not. The cost is re-measured when the
hot path changes. The measurements support keeping `_GLIBCXX_ASSERTIONS` in MiniDAQ's hot loops
today, and Chapter 5's performance gate will revisit that if it stops being true.

::: box-mistakes
- **Assuming the distribution's defaults.** They differ between compilers, distributions and
  releases. State the flags.
- **Checking the flags instead of the binary.**
- **`_FORTIFY_SOURCE` in a debug build.** It does nothing at `-O0` (GCC warns).
- **Treating hardening as a fix.** A canary that aborts has found a bug. Fix it.
- **Disabling hardening for speed without measuring.**
:::

## Dependency hygiene: pinned versions and the SBOM

### The intuition

Every third-party component is code you ship and did not write. You must know exactly which
version you shipped, be able to rebuild it, hear when a vulnerability is reported in it, and
decide what that means for your product. In medical device terms each such component is SOUP
(software of unknown provenance), and a software bill of materials (SBOM) is the
machine-readable list of them.

### Pinning

`cmake/Dependencies.cmake` pins each dependency so every build of a MiniDAQ version uses
byte-identical sources. GoogleTest and Google Benchmark are pinned by full git commit hash (a tag
can move; a commit cannot), nlohmann/json by the SHA-256 of its release archive. A build cannot
silently pick up a new version, and an upgrade is visible in review. Figure [](#fig-ch07-sbom) shows how the pins feed both the build and the SBOM.

```{.figure #fig-ch07-sbom src="book/figures/tikz/ch07/sbom.tex" caption="Dependency hygiene. One pinned file feeds both the build and the SBOM, so the two cannot drift; the SOUP list adds the reasons." alt="Flow from Dependencies.cmake, pinned by commit or hash, to two branches: the build of five shipped programs, and make_sbom.py producing a validated CycloneDX 1.5 document, which feeds the SOUP list. A side note names nlohmann/json as shipped and the test frameworks as excluded." width="88%"}
```

### Generating the SBOM

`tools/make_sbom.py` reads the pins from `cmake/Dependencies.cmake` and writes a CycloneDX 1.5 JSON
document. Facts the build file lacks, such as the license and whether a component ships, come
from a table in the script:

```{.python include="tools/make_sbom.py" snippet="known"}
```

The script refuses to run if a dependency in the build file has no entry in the table. So no new
dependency reaches a release without someone stating its license and scope: the unit test
`tools.sbom` fails until they do. GoogleTest and Google Benchmark have `"scope": "excluded"`: they
are in the repository but not in the shipped programs.

Three properties make the SBOM trustworthy:

- **It is generated, not written.** It comes from the file the build uses, so it cannot drift
  from what was built.
- **It is validated.** `--validate` checks it against the CycloneDX 1.5 JSON schema, vendored in
  `tools/sbom/schemas/` with its source, license and hashes, so validation works offline against
  a fixed schema. A wrong `scope` and an invalid SPDX license id make it fail with both errors
  named, as it should.
- **It is reproducible.** With `SOURCE_DATE_EPOCH` set, two runs give byte-identical files, and
  the serial number derives from the content. A release can be checked against its SBOM later.

The platform (C++ runtime, C library, kernel) is not in this SBOM: the repository does not pin
it, the target system does. Chapter 25 adds the platform definition, and a product SBOM must then
cover both.

### The SOUP list

The SBOM says *what* is in the product. `docs/regulatory/soup-list.md` says *why* and *with which
requirements*. For nlohmann/json, the only SOUP item in the shipped programs, it records:
identification, supplier and license; the MiniDAQ items that use it; why it was chosen (ADR
0004); the functional and performance requirements on it; how MiniDAQ verifies its use; the
anomaly found by fuzzing; and the procedure and record of the known-anomaly review. Development
items (test and benchmark frameworks, the schemas, compilers and analyzers) have lighter records,
listed separately: they do not ship, but a defect in them can hide one in MiniDAQ.

::: box-mistakes
- **Pinning by tag or branch.** Pin commits or archive hashes.
- **A hand-written SBOM.** It is wrong by the second release.
- **Leaving out components that "are only headers".** They are compiled into your binary.
- **An SBOM without a process.** Someone must check it against vulnerability reports, on a
  schedule and on demand, and record the result.
:::

::: box-regulated
Security is now part of medical device safety, and standards and regulators ask for evidence
of it across the life cycle.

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
- Curated clang-tidy found 175 findings on code that passed six chapters of tests, with real
  bugs behind them; cppcheck found two more in 4 seconds. Gate on both, at zero.
- Suppress line by line, each with a reason a reviewer can audit.
- Fuzz every input parser with properties, not just "no crash"; turn each crash into a corpus
  entry and a unit test.
- Untrusted input includes file names: open first, check the descriptor, limit the size.
- State hardening flags explicitly and check the binary; measure their cost (ADR 0008).
- Pin dependencies by commit or hash, generate and validate the SBOM, and keep a SOUP list
  with requirements and an anomaly review.

## Further reading {.unnumbered}

- SEI CERT C++ Coding Standard and SEI CERT C Coding Standard, Software Engineering Institute,
  Carnegie Mellon University, <https://wiki.sei.cmu.edu/confluence/display/seccode>.
- MISRA C++:2023, *Guidelines for the use of C++17 in critical systems*, MISRA, 2023
  (licensed; <https://misra.org.uk/>).
- Bjarne Stroustrup and Herb Sutter (editors), *C++ Core Guidelines*,
  <https://isocpp.github.io/CppCoreGuidelines/>.
- clang-tidy documentation, <https://clang.llvm.org/extra/clang-tidy/>; Cppcheck manual,
  <https://cppcheck.sourceforge.io/>; CodeQL documentation, <https://codeql.github.com/docs/>.
