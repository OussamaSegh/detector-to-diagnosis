# MiniDAQ coding standard

Version 13 (MiniDAQ 3.0.0). Status: approved as a correction after release 3.0.0, 2026-12-24, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-12-24 at 00:25 UTC; written for CR-0057. Version 12 was approved for release 3.0.0, 2026-11-30, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-11-30 at 07:00 UTC; written for CR-0043. Version 11 was approved for release 2.1.0, 2026-11-23, given by the author (software lead) in writing on 2026-11-23 at 00:25 UTC. Version 10 was approved for release 2.0.0, 2026-11-16, given by the coordinator under the software lead's standing delegation of 2026-11-15.

A coding standard is useful when each rule has a reason and a machine checks
it wherever a machine can. Every rule below says why it exists and what
enforces it: a compiler warning (`cmake/Warnings.cmake`, all warnings are
errors), a clang-tidy check (`.clang-tidy`), cppcheck, a sanitizer, a test, or
review. Rules that only review can enforce are marked *review*.

Rule identifiers in brackets refer to published rule sets: SEI CERT C and C++
(for example ERR34-C) and the C++ Core Guidelines (for example R.11). This
document cites them by identifier only; read the rule sets themselves for
their text. MiniDAQ does not claim conformance to any of them.

## 1. Language and build

1. C++23, as GCC 15 and Clang 21 with libstdc++ 15 accept it (ADR 0046); modules are not used. No
   compiler extensions (`CMAKE_CXX_EXTENSIONS OFF`). `std::unreachable` is not used where the
   value can come from outside the program (a register, a file, a datagram): a switch over
   such a value ends in a defined fallback, because an unexpected value must not become
   undefined behavior. *Enforced:* CMake, both compilers in CI; review for `std::unreachable`.
2. The code compiles without warnings under GCC and Clang with the flags in
   `cmake/Warnings.cmake`, including `-Wconversion -Wsign-conversion
   -Wold-style-cast -Wshadow -Wformat=2`. *Enforced:* `-Werror`.
3. Shipped builds use the hardened preset (ADR 0008). *Enforced:*
   `build.hardening` test reads the binaries.
4. C++ is formatted as `.clang-format` says (Google's style at 100 columns),
   so that a diff shows what changed and not how its author indents. A line a
   change adds or edits is formatted; lines it does not touch are left as they
   are, because reformatting every file at once would make every line's history
   point at the format change (ADR 0027). Format the staged lines with
   `git clang-format`. *Enforced:* the pre-commit hook (`tools/hooks/pre-commit`,
   installed with `git config core.hooksPath tools/hooks`) and the CI job
   `format` (`tools/check_format.py`).
5. The programs (`minidaq/apps/`) write their output with `std::print` and `std::println`, whose
   format string is checked against its arguments when the program is compiled, not with the
   `printf` family; a write whose result is checked (a CSV file the program reports a failure
   of) may keep `fprintf`. The formats keep the output the same text it was (CR-0043).
   *Enforced:* clang-tidy's `modernize-use-std-print`.

## 2. Errors

1. On the hot path (`minidaq_core`) functions report failure through return
   values (`Expected`, counts, `std::error_code`), never exceptions, because a
   stage thread that throws terminates the process. *Enforced:* review;
   `bugprone-exception-escape`.
2. In the control plane, exceptions from libraries (the JSON library,
   `std::bad_alloc`) are caught at the boundary that turns them into a result:
   the configuration reader, `handle_request`, `main`. *Enforced:* the fuzz
   targets; `bugprone-exception-escape` on `main`.
3. A return value that reports failure is checked, or discarded with `(void)`
   and a comment that says why that is safe [CERT ERR33-C]. MiniDAQ's own
   such functions are `[[nodiscard]]`. *Enforced:* `cert-err33-c`
   (the configured function list is in `.clang-tidy`), and the compilers'
   warnings for a discarded `[[nodiscard]]` result.
4. A lost record or sample is counted, never silent: dropped items, filtered
   items, late singles, failed audit writes. *Enforced:* tests that make each
   failure happen (`/dev/full` for the audit trail).

## 3. Untrusted input

Everything that crosses the process boundary is untrusted: configuration
files, control requests, file paths named in them, command-line arguments,
detector data. So is every file that MiniDAQ's own programs wrote earlier and
read again (run records, signed or not, list-mode metadata, the update store's
state): a person, a disk or another version may have changed it (CAPA-0005).

1. Parse strictly and completely. A number is valid only if the whole text is
   a number of the target type within its range: `minidaq::parse_number`,
   never `atoi`, `atof` or unchecked `strtol` [CERT ERR34-C]. *Enforced:*
   `cert-err34-c`.
2. Every input has a size limit, checked before the input is used: 64 KiB per
   control request, 64 KiB per profile file. *Enforced:* tests; fuzz targets.
3. A path from a client is opened first and checked through the open
   descriptor (regular file, size), not checked and then opened, which leaves
   a window for the file to be swapped [CERT FIO45-C]. *Enforced:* review;
   test `ProfilePathMustBeASmallRegularFile`.
4. Each parser of external input has a fuzz target that runs in CI; a reader
   of a JSON file joins `fuzz_documents` as a mode of its own.
   *Enforced:* `fuzz/`, CI job `fuzz-smoke`; review.
5. A value from an untrusted JSON document is read after its type is
   checked (`find` or `contains`, then `is_string()` and the like), never
   with `value(key, default)` or `get<T>()` alone, which throw on another
   type. A long-running process never lets a JSON exception escape a request;
   a one-shot tool may, if `main` reports it and exits with an error
   (CAPA-0003). *Enforced:* test `ControlProtocol.EveryFieldOfEveryTypeIsAnswered`
   (every field of a request with every JSON type; review adds each new
   field to it); fuzz targets.
6. A value is validated whole: its pattern must match the entire text
   (`std::regex_match`, Python `re.fullmatch`), never a search anchored with
   `^` and `$`, because Python's `$` also matches before a final newline
   (MDQ-PR-084). *Enforced:* review; tests that pass each validated value with
   a trailing newline (`tools/test_dicom.py`, `tools/test_make_update.py`).

## 4. Resources and types

1. Resources are owned by objects (RAII); no `new`/`delete` outside a smart
   pointer or container [R.11]. C handles (`FILE*`, descriptors) get an owning
   wrapper or a destructor. *Enforced:* `cppcoreguidelines-owning-memory`.
2. Rule of zero where possible; otherwise declare all five special members
   [C.21]. *Enforced:* `cppcoreguidelines-special-member-functions`.
3. Quantities carry units in their type (`Picoseconds`, `KeV`) and ids are
   not numbers (`CrystalId`) (Chapter 1). *Enforced:* the type system.
4. No casts that the compiler cannot check, except `reinterpret_cast` at C API
   boundaries (sockets, SIMD intrinsics), each marked with a reason.
   *Enforced:* `cppcoreguidelines-pro-type-reinterpret-cast`,
   `-Wold-style-cast`.

## 5. Concurrency

1. Stage threads never take a lock; they share only atomics and the channels
   between stages (Chapters 2 and 3). *Enforced:* review; ThreadSanitizer.
2. Every atomic operation that is not `seq_cst` states its memory order and,
   in a comment, what it synchronizes with. *Enforced:* review.
3. A callback is never called with a lock held that the callback could need
   (the state machine's listener, Chapter 6). *Enforced:* test
   `ListenerSeesEveryTransitionAndMayReadTheState`; ThreadSanitizer.
4. No functions that are not thread-safe (`strerror`, `localtime`, `getenv`
   after threads start) [CON33-C]. Use `std::system_category().message()`,
   `gmtime_r`. *Enforced:* `concurrency-mt-unsafe`.
5. A test never sleeps for a fixed time and then asserts that something has
   happened: it waits for the condition, with a deadline long enough that only
   a hang reaches it (`test_support::eventually`, `minidaq/tests/unit/eventually.hpp`).
   A sleep in a test states its reason, `// sleep: poll`, `minimum`, `device`
   or `hides only`, and a test of a timing requirement asserts the requirement,
   not the speed of the machine it runs on. A test that fails at random teaches
   people to rerun it, which hides the day it fails for a reason (CAPA-0001).
   A clock read in a test states its kind, `// clock: deadline`, `speed`,
   `measure`, `data` or `minimum`, and a `speed` test is a row of CAPA-0001's
   margin table, with a margin of at least 30%.
   *Enforced:* test `tests.waits`; the stress run of CAPA-0001.
6. A test that starts threads and then checks what they did first waits until
   each of them has started its work (a `std::latch` or `std::barrier`), and
   does not assume that a thread runs before the next statement of the thread
   that created it (MDQ-PR-028, CAPA-0001). A thread start in a test states
   why, `// threads: joined` (what the test checks is complete when the threads
   are joined) or `started` (it waits for the start). *Enforced:* test
   `tests.waits`; review (checklist item 4.6); the coverage build of the
   release checks, which starts threads slowly.

## 6. The hot path

1. No allocation after `start()` (Chapter 2). *Enforced:* test binary
   `minidaq_alloc_tests` counts allocations.
2. No logging, no system calls other than those a stage exists for, no
   unbounded loops without a stop check. *Enforced:* review; latency tests.
3. Performance claims come with a benchmark that states machine, compiler
   and flags. *Enforced:* review; `tools/perf_gate.py`.

## 7. Suppressions

A finding of a tool is fixed, or suppressed at the narrowest scope with a
reason a reviewer can check:

- one line: `// NOLINT(check-name): reason` or `NOLINTNEXTLINE`,
- a region: `NOLINTBEGIN(check-name)` / `NOLINTEND(check-name)`, with the reason above it,
- a whole check: disabled in `.clang-tidy` with the reason in the comment
  block there; for cppcheck, an entry in `tools/cppcheck-suppressions.txt`.

A suppression without a reason is a review finding. `tools/static_analysis.sh`
must report nothing before a change is merged.

## Changes

| Version | Change |
|---|---|
| 1 | First version (Chapter 7). |
| 2 | Rule 5.5 on waiting in tests (CAPA-0001), and this history (Chapter 16). |
| 3 | Rule 3.5 on reading untrusted JSON (CAPA-0003, problem report MDQ-PR-013). |
| 4 | Rule 5.6 on tests that start threads (CAPA-0001, problem report MDQ-PR-028). |
| 5 | Rule 1.4 on formatting, checked on changed lines (Chapter 32, ADR 0027, CR-0018). |
| 6 | Rules 5.5 and 5.6: clock reads and thread starts in tests state their kind, checked by `tests.waits` (CAPA-0001, MDQ-PR-047, MDQ-PR-048). |
| 7 | Approved by the software lead for release 1.1.0; the content is that of version 6 (MDQ-PR-066). |
| 8 | Rule 1: C++23, and when `std::unreachable` may not be used (CR-0028, ADR 0035). |
| 9 | Rule 3: a file MiniDAQ wrote earlier is untrusted input; rule 3.4 names `fuzz_documents` (CAPA-0005, MDQ-PR-074, MDQ-PR-075). |
| 10 | Approved for release 2.0.0, given by the coordinator under the software lead's standing delegation of 2026-11-15; the content is that of version 9. |
| 11 | Rule 3.6: a value is validated whole, with `fullmatch` (MDQ-PR-084, internal audit before release 2.1.0). Approved for release 2.1.0 by the author (software lead), in writing on 2026-11-23. |
| 12 | Rule 1: C++23 as GCC 15 and Clang 21 accept it; rule 1.5: `std::print` in the programs (CR-0043, ADR 0046). |
| 13 | Section 7: `NOLINTEND` names the check; clang-tidy rejects the bare form after a named `NOLINTBEGIN` (CR-0057). |
