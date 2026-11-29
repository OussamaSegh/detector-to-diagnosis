# 0046. Ubuntu 26.04 LTS as the one platform, and C++23 without the shim

Date: 2026-11-29
Status: Accepted

Approved with CR-0043 (2026-11-29). Supersedes ADR 0035.

## Context

ADR 0035 made C++23 the baseline "within what GCC 13 and Clang 18 accept" on Ubuntu 24.04: Clang
18 with libstdc++ 13 has no `std::expected`, so ADR 0006's shim stayed for the Clang presets, and
`std::print`, explicit object parameters and `std::ranges::to` were left out. Ubuntu 26.04 LTS
ships GCC 15.2, Clang 21.1 and libstdc++ 15, which provide all of them to both compilers, and
OpenSSL 3.5, the long-term support release that CR-0033 planned to move to with the next
platform. 3.0.0 is the final release of the book and of MiniDAQ.

## Options

1. **Stay on 24.04.** Nothing to verify again; the product ships on an OpenSSL out of its
   project's support, the Clang presets keep testing a shim the shipped build does not use, and
   the book teaches a 2024 toolchain from 2027 on.
2. **Support both 24.04 and 26.04** (a CI matrix over both, the shim kept for 24.04's Clang).
   Two platform definitions, two SBOMs, two sets of SOUP reviews, and the shim stays, for a
   release after which no other is planned.
3. **Move to 26.04 alone.** One platform, `minidaq-platform-2`; the shim removed; the C++23
   features used where they make the code clearer; the released 2.x versions keep their own
   records and platform (`minidaq-platform-1`) as released.

## Decision

Option 3. `minidaq::Expected` stays as an alias of `std::expected` in every build, so call sites
do not change and a reader sees the standard type. `std::print` replaces `printf` in the
command-line programs; explicit object parameters and `std::ranges::to` are used where they
replace duplicated or hand-written code, and not as a style rule. Modules stay out. The CUDA
workflow, optional and outside the product, stays on 24.04 while nvcc does not accept GCC 15.
The product's instruction set is stated by the build, not inherited from the distribution's
compiler default: `-march=x86-64 -mtune=generic` on x86-64 (`MINIDAQ_X86_64_ARCH` in the
top-level `CMakeLists.txt`), the amd64 baseline that `minidaq-platform-2` promises, because an
acquisition PC is plain amd64 and Ubuntu 26.04's amd64v3 packages make GCC default to x86-64-v3
(MDQ-PR-115). It is part of the build's interface: a change to it is a change to the platform.

## Consequences

### Positive

- One implementation of the error type, tested by every preset, the sanitizers and the fuzzers.
- Output code whose format strings are checked against their arguments at compile time.
- OpenSSL supported by its project until 2030; the platform supported by Canonical until 2031.
- The book's toolchain is the one a reader installs.

### Negative

- Every program is rebuilt by new compilers and linked to new runtimes; the whole verification
  is repeated, and the shipped bits change.
- An acquisition PC on `minidaq-platform-1` cannot take 3.0.0 as an update bundle: it is
  installed again on 26.04.
- Readers on Ubuntu 24.04 can no longer build the book's code as written; Chapter 1 says which
  versions it needs, and "How to use this book" how to get them.
