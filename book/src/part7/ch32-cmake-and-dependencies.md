# CMake and dependency management: the build as an interface {#ch32}

::: box-why
A physicist points their own C++ program at MiniDAQ's build tree:
`-I/home/them/minidaq/recon/include` and `-L/home/them/minidaq/build/release/recon`. A colleague's
machine cannot build it, so they copy the projector's sources, and when MiniDAQ fixes a bug in the
projector, the copy keeps it for a year. MiniDAQ had never said how its library is meant to be used
from outside. Once others use it, the build is an interface and needs a contract, tests and
versions. This chapter gives it those, measures where build time goes, and keeps new code in one
style.
:::

**Before you start.** Chapter 1 (the CMake project and its presets), Chapter 7 (the warnings and
static analysis) and Chapter 14 (the SOUP list). Also Chapter 20 (the tool list, reproducible builds
and the gate self-test) and Chapter 29 (the projector and its Python module). What the compiler and
the linker do, static and shared libraries, symbols and the run path are in Chapter F3, which this
chapter builds on. Reading: about 3 hours. Exercises: 3 hours. Milestone: 5 hours. If time is short,
do Exercise 32.1.

## Targets and what they pass on

Chapter 1 wrote CMake as a recipe. This chapter reads it as a graph of targets, each with
properties that say how to compile it and how to use it. A property set with `PRIVATE` applies to
the target's own sources; with `INTERFACE`, only to targets that link it; with `PUBLIC`, to both.
These are the target's *usage requirements*, and CMake propagates the public ones transitively
along every `target_link_libraries` edge.

MiniDAQ's control library shows each kind in one call:

```{.cmake include="minidaq/CMakeLists.txt" from="target_link_libraries(minidaq_control PUBLIC" to="PRIVATE OpenSSL::SSL OpenSSL::Crypto minidaq::warnings)"}
```

- **The core, the signing library and the JSON library are public**, because `minidaq_control`'s
  headers include theirs (`with_default_adapters` takes a `signing::SigningKey`).
- **OpenSSL is private**, because only `.cpp` files use it. A user still gets it linked, since a
  static library's private dependencies must reach the final program, but not its headers.
- **The warnings are private**: they are how MiniDAQ compiles its own code.

The warnings target is the pattern for every build setting that should not leak:

```cmake
# cmake/Warnings.cmake, shortened
add_library(minidaq_warnings_no_error INTERFACE)   # the set as warnings: exercise starters
target_compile_options(minidaq_warnings_no_error INTERFACE
  -Wall -Wextra ... -Woverloaded-virtual)
add_library(minidaq_warnings INTERFACE)            # the same set as errors: MiniDAQ's own code
target_link_libraries(minidaq_warnings INTERFACE minidaq_warnings_no_error)
# with MINIDAQ_WARNINGS_AS_ERRORS, the default:
target_compile_options(minidaq_warnings INTERFACE -Werror)
```

An `INTERFACE` library has no sources; it carries usage requirements. Linked privately, its options
reach one target's sources and nothing else. The older directory commands (`add_compile_options`,
`include_directories`, `add_definitions`) apply to everything below, third-party code included.
MiniDAQ uses them only for options that every object needs: the instruction set, the sanitizers, the
hardening and the reproducible paths. Its warnings never go there (Chapter 7), which is why
GoogleTest never sees its `-Wconversion`.

Figure [](#fig-ch32-targets) draws the call as a graph, leaving out the signing library, which
follows the core.

```{.figure #fig-ch32-targets src="book/figures/tikz/ch32/targets.tex" caption="What minidaq_control passes on. Its public dependencies reach every program that links it; its private ones stay with its own sources, except that a static library's private libraries must still be linked." alt="minidaq_control in the middle with solid arrows labelled PUBLIC to minidaq::core and nlohmann_json, and dashed arrows labelled PRIVATE to OpenSSL::SSL and minidaq::warnings. Below, a program that links it gets core's and json's include directories and links, OpenSSL linked but not its headers, and none of the warnings." width="90%"}
```

The rule: state each requirement on the target that has it, private unless a header needs it. A
wrongly public requirement is no compiler error; every user silently depends on it. Exercise 32.1's
starter makes the definition `PULSE_CHECKED` public, and its consumer refuses to compile. A
definition that changed a type's layout would give the library and its users two types under one
name, which the linker does not report.

### Generator expressions

Some values are unknown when `CMakeLists.txt` is read: a target's output path, a flag for the
Debug configuration only, an include directory that differs once installed. Generator expressions,
the `$<...>` syntax, are evaluated when CMake writes the build files, once per configuration.

Three kinds cover most uses:

- `$<TARGET_FILE:minidaq_server>` is a target's file path, which the tests use to run programs;
- `$<$<CONFIG:Debug>:-Og>` is `-Og` when the condition is 1 and empty otherwise;
- `$<BUILD_INTERFACE:...>` and `$<INSTALL_INTERFACE:...>` give a value for the target as built and
  as installed.

Generator expressions fail quietly. `if()` does not evaluate them, so `if($<CONFIG:Debug>)` is false
even in Debug, and `if(var)` on a variable holding one is true everywhere. `message()` prints them
unevaluated, and a misspelled configuration name silently gives an empty string. Use
`file(GENERATE OUTPUT ... CONTENT "$<...>")` to see what one evaluates to, per configuration.

## Presets, workflows and toolchains

Chapter 1 introduced `CMakePresets.json`. MiniDAQ has ten configurations (debug, release, profile,
clang-release, hardened, product, asan-ubsan, tsan, fuzz and coverage), and CI runs seven on every
push. To know whether a change would pass the `tsan` job, a developer had to know three commands and
their order.

A workflow preset (presets file version 6, CMake 3.25) names the steps as one:

```json
{
  "name": "tsan",
  "steps": [
    {"type": "configure", "name": "tsan"},
    {"type": "build", "name": "tsan"},
    {"type": "test", "name": "tsan"}
  ]
}
```

`cmake --workflow --preset tsan` configures, builds and tests, stopping at the first failure: one
configuration's whole gate, the same on a laptop as in CI. `tools/check_presets.py` (test
`docs.presets`, SRS-BLD-002) checks that every visible configuration has build, test and workflow
presets of its name, run in that order, and that every preset the CI matrix names exists. Its
failure test removes the `tsan` workflow.

Presets inherit. A hidden preset `base` sets the generator (Ninja), the build directory and the
shared FetchContent directory; hidden presets `gcc` and `clang` choose the compiler. They used to
set `CMAKE_CXX_COMPILER`; they now name a toolchain file each:

```cmake
# cmake/toolchains/clang.cmake
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
```

For a native build the two are equivalent. A toolchain file is read by the first `project()` call,
before CMake looks for the compiler, and it is the one place for what describes the target platform.
A cross build for an ARM acquisition computer would add `CMAKE_SYSTEM_NAME`, a sysroot in
`CMAKE_SYSROOT` and the `CMAKE_FIND_ROOT_PATH_MODE_*` settings, so `find_package` never searches the
build machine's `/usr`. That build is now a new file and a new preset, not a change to every preset.

A developer's own settings go in `CMakeUserPresets.json`, which is not committed. Exercise 32.2's
`asan` configuration must find a read past an array. Its starter compiles with `-fsanitize=address`
but does not link with it, and the build fails: a sanitizer is a runtime library as well as
instrumentation.

Figure [](#fig-ch32-presets) shows the whole set.

```{.figure #fig-ch32-presets src="book/figures/tikz/ch32/presets.tex" caption="MiniDAQ's configure presets, from CMakePresets.json. Three hidden presets carry the shared settings and the two compilers; the ten visible ones each inherit base and one compiler (product through hardened) and have a workflow of their own." alt="A tree. The hidden preset base, with Ninja and the shared deps directory, above the hidden presets gcc and clang. Under gcc: debug, release, profile and hardened, and under hardened, product. Under clang: clang-release, asan-ubsan, tsan, fuzz and coverage. A note says each visible preset has a workflow that configures, builds and tests." width="85%"}
```

## Installing a library as a package

The physicist needed the headers, the library, and how to use them. The third is what a CMake
package provides: `find_package(recon)` creates an *imported target* `recon::projector` with the
same usage requirements as in MiniDAQ's build. The user writes three lines:

```{.cmake include="recon/tests/consumer/CMakeLists.txt" snippet="consumer"}
```

and gets the include directory, C++23 and the thread library, wherever the package was installed.
That took four pieces in `recon/CMakeLists.txt`, which the box lists and the paragraphs below
explain.

::: {.box-steps #steps-ch32 title="On the job: install a library as a CMake package"}
1. **State usage requirements that are true in both places**, with `BUILD_INTERFACE` and
   `INSTALL_INTERFACE`.
2. **Install an export set, a configuration file and a version file** together.
3. **Name a component** in every `install()`, so that
   `cmake --install build --component recon_dev` installs the package alone.
4. **Test that the package works** from someone else's project (the test `cmake.consumer`).
:::

**Usage requirements that are true in both places.** The include directory was an absolute path of
the source tree. The target now states one path per context:

```{.cmake include="recon/CMakeLists.txt" snippet="usage"}
```

`BUILD_INTERFACE` applies inside this build; `INSTALL_INTERFACE` is written into the installed
package, relative to wherever it lands. CMake rightly refuses the old form when the target is
exported:

```text
CMake Error in recon/CMakeLists.txt:
  Target "recon_projector" INTERFACE_INCLUDE_DIRECTORIES property contains
  path:

    "<source tree>/recon/include"

  which is prefixed in the source directory.
```

The snippet's other change is subtler. A static library's private dependency is still exported as
a link dependency, and `minidaq::warnings` is not installed:

```text
CMake Error: install(EXPORT "reconTargets" ...) includes target "recon_projector" which requires
target "minidaq_warnings" that is not in any export set.
```

`$<BUILD_INTERFACE:minidaq::warnings>` keeps it in this build and out of the package.

**An export set, a configuration file and a version file.** These are installed together:

```{.cmake include="recon/CMakeLists.txt" snippet="install"}
```

`install(TARGETS ... EXPORT reconTargets)` records the target in an export set, and
`install(EXPORT ...)` writes it as `reconTargets.cmake` with relative paths. The configuration file
is what `find_package` looks for:

```{.cmake include="recon/cmake/reconConfig.cmake.in"}
```

`find_dependency` (here `find_dependency(Threads)`) finds the package's public dependencies before
`reconTargets.cmake` names `Threads::Threads`. `configure_package_config_file` makes the file
relocatable. The version file decides which requests the package satisfies. MiniDAQ chose
`SameMinorVersion` before 1.0 and kept it: 3.0.0 satisfies `find_package(recon 3.0)` and refuses 2.3
and 3.1. `SameMajorVersion` is what semantic versioning promises, the rule once the interface is a
promise; `AnyNewerVersion` promises more than most libraries keep.

**Components.** Every `install()` names the component `recon_dev`, so
`cmake --install build --component recon_dev` installs this package alone.

**A test that the package works.** A package mistake shows only in someone else's project, so the
test `cmake.consumer` (SRS-BLD-001) is someone else's project:

```{.cmake include="recon/tests/consumer_test.cmake" snippet="test"}
```

It installs the component into an empty prefix, checks that no installed `.cmake` file names this
build's or source tree's paths, then builds `recon/tests/consumer` against that prefix alone. The
program checks that `<Ax, y>` equals `<x, A^T y>` for random `x` and `y`. It runs on every
build without sanitizers or fuzzing. Exercise 32.1 also moves the installation before using it.

Figure [](#fig-ch32-package) puts the installed files next to what each one does.

```{.figure #fig-ch32-package src="book/figures/tikz/ch32/package.tex" caption="An installed CMake package and what find_package does with it: the version file decides, the configuration file finds the package's public dependencies, and the export set creates the imported target." alt="Left, the installed tree: include/recon/joseph.hpp, lib/librecon_projector.a, and lib/cmake/recon with reconConfig.cmake, reconConfigVersion.cmake and reconTargets.cmake. Right, a chain: find_package(recon 3.0), version SameMinorVersion, find_dependency(Threads), imported recon::projector, each linked by a dotted line to the file that provides it. A note says the cmake.consumer test builds someone else's project against the installation." width="85%"}
```

## Dependencies: pinned, found, reviewed

MiniDAQ's dependency policy is unchanged since Chapter 1. Each third-party library built into the
project is fetched by FetchContent at an exact pin, a git commit or an archive with its SHA-256:

```cmake
FetchContent_Declare(nlohmann_json
  URL      https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  SYSTEM)
```

A tag is not a pin: a tag can be moved. A commit or archive hash names bytes, which the SOUP list
must identify. `SYSTEM` keeps MiniDAQ's warnings out of the dependency's headers. The presets share
one `.deps` directory (`FETCHCONTENT_BASE_DIR`) and set `FETCHCONTENT_UPDATES_DISCONNECTED`, so a
configure stays off the network once the sources are there.

OpenSSL is not fetched: the operating system image provides it and its security updates
(Chapter 17), and `find_package(OpenSSL 3.0 REQUIRED)` finds it. The rule is about who owns the
updates. A library whose fixes arrive with the operating system is found; one whose exact version
is part of the verified product is pinned. `MINIDAQ_USE_SYSTEM_DEPS=ON` finds the pinned ones too,
for a distribution's offline build, at the cost of the pins.

`tools/check_soup.py` (test `docs.soup`) reads the pins from `cmake/Dependencies.cmake` and fails if
the SOUP list lacks one's version and pin or a current review; the gate self-test changes
GoogleTest's pin and expects the failure. `tools/make_sbom.py` writes the SBOM from the same pins
(Chapter 17).

A package manager, Conan or vcpkg, is the better tool for dozens of dependencies on several
platforms. MiniDAQ has four, all built from source and reviewed as SOUP; a second system resolving
versions would be one more tool to validate. ADR 0027 records the decision and what would change
it: dependencies needing prebuilt binaries for several platforms.

Figure [](#fig-ch32-deps) sorts them by who owns their updates.

```{.figure #fig-ch32-deps src="book/figures/tikz/ch32/deps.tex" caption="MiniDAQ's dependencies, from cmake/Dependencies.cmake. Four are fetched at an exact pin and built with the project's flags; two are found on the platform, whose image owns their updates." alt="Two rows. Fetched at a commit or hash: nlohmann_json 3.12.0 in the product, pybind11 3.1.0 for the projector module, GoogleTest 1.15.2 for tests only, Google Benchmark 1.9.1 for benchmarks only. Found on the platform: OpenSSL 3.0 for TLS and signatures, Python 3 for the module's headers. A note says each is on the SOUP list and in the SBOM." width="95%"}
```

::: box-mistakes
- **Setting `CMAKE_CXX_FLAGS` in a `CMakeLists.txt`.** It overrides what presets and users pass and
  reaches every target. Put flags on targets.
- **Linking another target by its file path.** The usage requirements are lost; link the target by
  name.
:::

## A wheel from the same project

Chapter 29's module `recon_cpp` is imported from the build directory. A physicist who wants
`import recon_cpp` in their own environment needs a wheel: a zip of the module and its metadata,
which `pip` installs.

The usual wheel build is setuptools with a `build_ext` step, a second build system for the same
module: a flag added in CMake goes missing from the wheel, and nothing notices until a number
differs. scikit-build-core is a Python build backend that runs CMake instead, here MiniDAQ's own
project:

```{.toml include="recon/python/pyproject.toml" snippet="skbuild"}
```

`cmake.source-dir` points at the repository's top. The defines switch off tests, benchmarks and
exercises, and `build.targets` and `install.components` select the one target and the one component,
defined only under scikit-build-core:

```cmake
if(SKBUILD)
  install(TARGETS recon_cpp LIBRARY DESTINATION . COMPONENT recon_python)
endif()
```

The wheel is 119 kB, holding `recon_cpp.cpython-313-x86_64-linux-gnu.so` (263 kB) and its metadata.

The test `recon.wheel` (SRS-BLD-003) installs the wheel with `pip --target` into an empty directory
and runs `tools/test_recon_cpp.py` against it. Its first version passed for the wrong reason: CTest
runs in the build directory, Python puts the current directory on the path, and the tests imported
the build's own module. The test now runs from an empty directory and checks which file it
imported. The CI job `python` runs it with scikit-build-core 1.1.2 from Chapter 31's lock file
(tool TL-38).

The wheel's tag is `linux_x86_64`, for this machine's platform only. Wheels for other Linux machines
are built in a `manylinux` container and repaired with `auditwheel`; `cibuildwheel` automates that.
MiniDAQ does not take the step, because its users build from source (ask your team
how the physics group installs tools on its analysis machines).

## Where the build time goes

A minute's rebuild after every header change is a minute not spent testing. Measure first.
`measurements/ch32/build_times.py` times a clean build, a no-op build, and the rebuild after
touching each of four files. It ran on the book's machine with Ubuntu 24.04 (4 CPUs, GCC 13.3,
Ninja, 4 jobs). The reference platform uses GCC 15.2, so measure again before you rely on the
numbers:

| Step | Time | Commands |
|---|---|---|
| Configure, sources present | 6.4 s | |
| Clean build of every target | 156.6 s | 453 |
| Build with nothing to do | 2.1 s | 2 |
| After touching `core/expected.hpp` | 84.5 s | 253 |
| After touching `core/crc32.hpp` | 12.7 s | 141 |
| After touching `src/core/crc32.cpp` | 2.9 s | 129 |
| After touching `apps/minidaq_send.cpp` | 1.6 s | 2 |

`expected.hpp` is included directly by 39 files and, through other headers, by most of the code, so
touching it costs 84.5 s of a 156.6 s clean build. Touching `crc32.cpp` compiles one file but
relinks 128 executables, because the core is a static library.

Ninja knows what to rebuild because the compiler tells it: with `-MD -MF` it writes every header it
opened into a dependency file. The dependency graph is exact, so every `#include` in a header is
paid by every file that includes it, at every change to anything it includes.

The cure is physical design (Lakos's book in Further reading). A header includes what its
declarations need. A type used only by reference or pointer gets a forward declaration
(`struct Config;`) and is defined where it is used. A large, often-changing header is split from the stable
declarations most files need. In Exercise 32.3, after the change, touching `config.hpp` compiles
three files instead of eleven; the test counts them with `ninja -n`.

ccache, precompiled headers, unity builds and the mold linker trade other costs for speed. Each
changes how the product is built, which means a tool review and a reproducibility check
(Chapter 20). MiniDAQ uses none yet; these numbers are the baseline.

Figure [](#fig-ch32-buildtime) draws the measurement.

```{.figure #fig-ch32-buildtime src="book/figures/plots/ch32/buildtime.py" caption="Where the build time goes. Touching expected.hpp rebuilds more than half of the clean build; touching one source of the core library compiles one file and relinks 128 executables." alt="Horizontal bars in seconds: clean build 156.6 s with 453 commands, nothing to do 2.1 s with 2, touch core/expected.hpp 84.5 s with 253, touch core/crc32.hpp 12.7 s with 141, touch core/crc32.cpp 2.9 s with 129, touch minidaq_send.cpp 1.6 s with 2." width="85%" inputs="measurements/ch32/build-times.txt"}
```

## Formatting, checked on the lines you touch

MiniDAQ's coding standard (Chapter 7) had no formatting rule, and the code was consistent within a
file, not across files. A reformatted line can hide the one real change in a diff.

The usual remedy is to run `clang-format` on every file once. MiniDAQ measured that first, with
Google's style at 100 columns:

```yaml
BasedOnStyle: Google
ColumnLimit: 100
DerivePointerAlignment: false
PointerAlignment: Left
IncludeBlocks: Preserve
```

`clang-format` would rewrite 1,883 lines in 308 of 619 C++ files, about 3.4% of the 54,616 lines
(`measurements/ch32/format-cost.txt`, measured after release 0.7.0). Small, but `git blame` would
show the format commit on each of those lines. A line's history answers "why is this here?"
(Chapter 21), and a reformatting commit buries it. `IncludeBlocks: Preserve` avoids moving 75 more
lines in five more files.

So `.clang-format` is checked on changed lines only (coding standard rule 1.4, ADR 0027).
`git clang-format` formats the lines that differ from a commit, and `tools/check_format.py` wraps it
as a check (SRS-BLD-004): with `--staged`, what the next commit adds; with two commits, what differs
between them. It prints the fixing diff. A file never edited again keeps its history.

The CI job `format`, the gate, runs it on the lines of the push or the pull request. A pre-commit
hook, `tools/hooks/pre-commit`, finds the same problem one push earlier and checks three more things
on the staged changes (SRS-BLD-005):

- whitespace errors and conflict markers (`git diff --cached --check`);
- ruff on the staged Python files of the analysis package;
- an e-mail address in an added line, other than a placeholder (`example.com`, `example.invalid`) or
  a no-reply address.

The last is there because the repository is public, and removing an address means a history
rewrite. A hook is installed per clone (`git config core.hooksPath tools/hooks`) and can be skipped
with `--no-verify`, so CI's job is the gate and the hook a convenience.

The hook's first day found a defect in itself. Its address pattern matched `+@unittest.skipUnless`
on an added line and refused Exercise 32.3's test; the part before `@` must now start with a letter
or digit. The hook's own test builds its sample address at run time, or the hook refuses it.

Both tools are verified as Chapter 20 verifies tools whose output is evidence: scratch repositories,
a planted fault that must fail, clean input and untouched old lines that must pass. The gate
self-test gained the fault `format`. clang-format's output differs between major versions, so its
version is in the tool list (TL-37, 21.1.8) and CI checks it.

## When a change to the build breaks something else

Two failures in this chapter came from the build change, not the code, and both earned problem
reports.

**A release tool lost the compiler (MDQ-PR-049).** A toolchain file's compiler is not in
`CMakeCache.txt`. `tools/release_bundle.py` read it from there, and the CI job `reproducible-build`
stopped with `KeyError: 'CMAKE_CXX_COMPILER'`. Every local run had passed, because old build
directories kept the old entry. The tool now falls back to
`CMakeFiles/<version>/CMakeCXXCompiler.cmake`. A change to how a build is configured is verified in
a fresh build directory, which CI has and a developer's machine does not.

**A test that depended on the load (MDQ-PR-048).** Exercise 21.3's concurrent snapshot test failed
249 times in 300 under six busy processes on four CPUs: its 20,000 snapshots finished before the
writer had recorded anything. It is MDQ-PR-028's defect, found at release 0.4.0, in the exercise's
copy of the test, which the search for other instances missed. The writer now counts down a
`std::latch` after its first event, and the test passed 300 times under the same load. CAPA-0001
counts it at the 0.7.0 effectiveness check.

::: box-regulated
- **The build is part of the software's configuration.** IEC 62304 expects the tools and the
  environment that build the software to be identified and controlled. Pinned dependencies, a SOUP
  list that a test keeps in agreement with the pins, toolchain files and presets under version
  control, and a reproducibility check are how MiniDAQ meets that (IEC 62304 clauses 8 and 5.8;
  ask your team how it meets them).
- **Tools in the tool list.** clang-format (TL-37) touches source code and scikit-build-core (TL-38)
  builds a module whose output becomes images; each has a class, a version check where it has one,
  and a test that shows it can fail. A formatting tool's change is reviewed, compiled and tested
  like any other edit.
- **Requirements of the build.** SRS-BLD-001 to SRS-BLD-005 state what the installed package, the
  presets, the wheel, the formatting check and the hook must do, each verified by a test that
  `docs.trace` finds.
- **An interface is a promise.** The installed package's targets, namespace and version
  compatibility are an interface for every project that uses it; a change to them goes through
  change control like a change to a file format.
- **Change records.** CR-0018 records the change and ADR 0027 the decisions, with the alternatives
  that were not taken (a package manager, reformatting the whole tree, a second build for the
  wheel).
:::

::: box-askteam
1. How do other projects use our libraries: an installed package, a copy of the sources, or the
   build tree's paths? Who would notice a copy that keeps an old bug?
2. Which configurations does CI run, and can a developer run exactly one of them with one command?
3. How are third-party libraries pinned, and does a check keep the pins and the SOUP list in
   agreement?
4. Which libraries come from the operating system, and who decides when they are updated?
5. How long does a rebuild take after changing the most included header? Has anyone measured it?
6. Is there a formatting rule, and is it checked? Was the codebase reformatted at once, and what
   happened to `git blame`?
7. Are the pre-commit hooks shared and versioned, or does each developer have their own?
:::

## Exercises {.unnumbered}

**Exercise 32.1 (M): Make a library installable.** *Goal:* turn the library `pulse` into a CMake
package that another project finds with `find_package(pulse 1.2 REQUIRED)` and links as
`pulse::pulse`, from any directory it is installed to. *Time:* 60 minutes. Files:
`exercises/ch32/e1_install/`.

**Exercise 32.2 (E): One command per configuration.** *Goal:* write the presets of a small project
so that `cmake --workflow --preset dev` and `cmake --workflow --preset asan` each configure, build
and test it. *Time:* 30 minutes. Files:
`exercises/ch32/e2_presets/`.

**Exercise 32.3 (M): A header that costs a rebuild.** *Goal:* make a change to `config.hpp`
recompile only the three sources that use the configuration. *Time:* 30 minutes. Files:
`exercises/ch32/e3_rebuild/`.

**Exercise 32.4 (M): A dependency pinned by its bytes.** *Goal:* fetch a library pinned by the
SHA-256 of its archive, with its headers outside the project's warnings. *Time:* 60 minutes. Files:
`exercises/ch32/e4_pin/`.

## MiniDAQ milestone: the build as an interface {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ's projector library installs as a CMake package that a test uses from outside.
Every configuration is one workflow command, and the projector's module builds as a wheel from the
same project. The build's times are measured, and every changed C++ line is checked against
`.clang-format` in CI and in a pre-commit hook. **Start:** tag `ch31`. **End:** tag `ch32`.
:::

1. Write change request CR-0018 and ADR 0027. Add SRS-BLD-001 to SRS-BLD-005 (SRS version 21), and
   TL-37 and TL-38 to the tool list. Add rule 1.4 to the coding standard (version 5) and the
   formatting check to the development plan (version 11). Update the architecture description
   (version 18) and review the threat model (version 6).
2. Install `recon::projector` with an export set, `recon/cmake/reconConfig.cmake.in` and a version
   file in the component `recon_dev`; add `recon/tests/consumer`, `consumer_test.cmake` and the test
   `cmake.consumer`.
3. Add workflow presets for every configuration and `cmake/toolchains/`; add
   `tools/check_presets.py` with its tests and the test `docs.presets`.
4. Add `recon/python/pyproject.toml`, the `recon_python` install rule and the test `recon.wheel`,
   run in the CI job `python`.
5. Add `.clang-format`, `tools/check_format.py`, `tools/hooks/pre-commit`, their tests, the CI job
   `format` and the gate self-test's fault `format`.
6. Add `measurements/ch32/build_times.py` and its results; add Exercises 32.1 to 32.4 with the
   helper `minidaq_cmake_exercise`.

**Definition of done.** `ci/run_all.sh` is green on all six presets. The CI jobs `format` and
`python` pass, and so do `cmake.consumer` and `recon.wheel`. The gate self-test catches `format` for
its reason, and the reproducibility check gives identical archives. The trace matrix shows
SRS-BLD-001 to SRS-BLD-005 tested, and every starter of the chapter fails. Tag `ch32`.

## Summary {.unnumbered}

- State each usage requirement on its target, private unless a header needs it.
- Every configuration has one workflow command; an installed package is proven by building someone
  else's project against an empty prefix.
- Pin dependencies by bytes and check them against the SOUP list; find platform libraries.
- Includes in headers are paid by every includer: `expected.hpp` costs 84.5 s of a 156.6 s build.
- Check formatting on changed lines only, and test a build change in a fresh build directory. Left
  out: C++20 modules (MiniDAQ sets `CMAKE_CXX_SCAN_FOR_MODULES OFF` for clang-tidy's sake),
  shared-library versioning (`SOVERSION`, symbol visibility; Chapter F3) and a cross build; a
  package manager, a compiler cache and `include-what-you-use` are reasonable next steps.

## Further reading {.unnumbered}

- The CMake documentation: `cmake-buildsystem(7)` for targets and usage requirements,
  `cmake-generator-expressions(7)`, `cmake-presets(7)`, `cmake-toolchains(7)`, `cmake-packages(7)`,
  and the modules `CMakePackageConfigHelpers`, `CMakeFindDependencyMacro` and `FetchContent`.
- C. Scott, *Professional CMake: A Practical Guide*, Crascit, updated with each CMake release.
- J. Lakos, *Large-Scale C++ Software Design*, Addison-Wesley, 1996, on physical design: the
  dependencies between files and what they cost a build.
- The scikit-build-core documentation, on the `[tool.scikit-build]` settings, and the Python
  Packaging User Guide, on wheels and platform tags; PEP 600 for `manylinux` tags.

