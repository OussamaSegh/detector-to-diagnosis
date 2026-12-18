# CMake and dependency management: the build as an interface {#ch32}

::: box-why
A build that works is not a build others can use. MiniDAQ's CMake project has built the server, the
tests, a C++ projector with a Python module and almost 150 exercises since Chapter 1, but only one
way: from this repository, on a machine set up like the CI runners. The day another group wants the
projector in its own C++ tool, a new colleague must run what CI runs, or the Python module must be
installed without a MiniDAQ build, the build becomes an interface. An interface needs what code
needs: a contract, tests and versions. This chapter treats the build that way, measures where its
time goes, and adds the tooling that keeps new code in one style.
:::

**A day in the life.** A physicist in the reconstruction group wants to try a 3D projector variant in
their own C++ program. They clone MiniDAQ, build it, and point their program at the build tree:
`-I/home/them/minidaq/recon/include` and `-L/home/them/minidaq/build/release/recon`. It works. A
month later a colleague's machine cannot build it, because the paths exist only on the first
machine. So they copy the projector's sources into their own repository. That works too, until
MiniDAQ fixes a bug in the projector and the copy keeps it for a year, because nobody remembers the
copy. Neither did anything unusual. MiniDAQ had never said how its library is meant to be used from
outside.

**Before you start.** Chapter 1 (the CMake project and its presets), Chapter 7 (the warnings and
static analysis), Chapter 14 (the SOUP list), Chapter 20 (the tool list, reproducible builds and the
gate self-test) and Chapter 29 (the projector and its Python module). What the compiler and the
linker do, static and shared libraries, symbols and the run path are in Chapter F3, which this
chapter builds on. Reading: about 3 hours. Exercises: 3 hours. Milestone: 5 hours. If time is short,
do Exercise 32.1.

## Targets and what they pass on

Chapter 1 wrote CMake as a recipe that worked. This chapter reads it as a graph: every library and
executable is a target, with properties that say how to compile it and how to use it. The second
half matters for an interface. A property set with `PRIVATE` applies to the target's own sources;
with `INTERFACE`, only to targets that link it; with `PUBLIC`, to both. These are the target's *usage
requirements*. CMake propagates them along every `target_link_libraries` edge, transitively, as far
as they are public.

MiniDAQ's control library shows each kind in one call:

```{.cmake include="minidaq/CMakeLists.txt" from="target_link_libraries(minidaq_control PUBLIC" to="PRIVATE OpenSSL::SSL OpenSSL::Crypto minidaq::warnings)"}
```

- **The core, the signing library and the JSON library are public**, because `minidaq_control`'s
  headers include theirs. A program that includes `acquisition_config.hpp` must find
  `nlohmann/json.hpp`, and must link the core and signing libraries whose types appear in the
  control library's functions (`with_default_adapters` takes a `signing::SigningKey`).
- **OpenSSL is private**, because only `.cpp` files use it. A program linking the control library
  gets OpenSSL linked (a static library's private dependencies must still reach the final program),
  but not its include directories, so it cannot include OpenSSL's headers by accident.
- **The warnings are private**: they are how MiniDAQ compiles its own code, not something a user of
  the library should inherit.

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

An `INTERFACE` library has no sources; it carries usage requirements. Linking it privately applies
its options to one target's sources and nothing else. Chapter 7 chose this over the older directory
commands (`add_compile_options`, `include_directories`, `add_definitions`), which apply to every
target in the directory and below, including FetchContent's third-party code. GoogleTest does not
compile cleanly under MiniDAQ's `-Wconversion`, and need not: the warnings never reach it.

Figure [](#fig-ch32-targets) draws the call as a graph, leaving out the signing library, which
follows the core.

```{.figure #fig-ch32-targets src="book/figures/tikz/ch32/targets.tex" caption="What minidaq_control passes on. Its public dependencies reach every program that links it; its private ones stay with its own sources, except that a static library's private libraries must still be linked." alt="minidaq_control in the middle with solid arrows labelled PUBLIC to minidaq::core and nlohmann_json, and dashed arrows labelled PRIVATE to OpenSSL::SSL and minidaq::warnings. Below, a program that links it gets core's and json's include directories and links, OpenSSL linked but not its headers, and none of the warnings." width="90%"}
```

The rule is short. State each requirement on the target that has it, with the narrowest true scope:
private unless a header needs it. A requirement that is wrongly public is not a compiler error. It is
a dependency every user silently takes on, and that breaks them when it changes. Exercise 32.1's
starter makes the library's build definition `PULSE_CHECKED` public, and its consumer refuses to
compile with it. A definition that changed a type's layout in a header would give the library and
its users two types under one name, which no tool reports.

### Generator expressions

Some values are unknown when `CMakeLists.txt` is read. A target's output path depends on the
generator and configuration; a debug flag applies only to the Debug configuration of a
multi-configuration generator; an include directory differs between the build tree and an installed
copy. Generator expressions, the `$<...>` syntax, are evaluated when CMake writes the build files,
once per configuration.

Three kinds cover most uses:

- `$<TARGET_FILE:minidaq_server>` is a target's file path, which MiniDAQ's tests use to run its
  programs without knowing the build directory's layout;
- `$<$<CONFIG:Debug>:-Og>` applies only under a condition: `$<cond:value>` is `value` when `cond`
  is 1 and empty otherwise;
- `$<BUILD_INTERFACE:...>` and `$<INSTALL_INTERFACE:...>` give a value for the target as built and
  as installed, which the next sections need.

Generator expressions also fail quietly. They are not evaluated in `if()`, so `if($<CONFIG:Debug>)`
sees the text itself, neither a true constant nor a variable name, and is false in every
configuration, Debug included. Put the expression in a variable and `if(var)` is true everywhere
instead, since the string is not a false constant. Either way the condition ignores the
configuration. `message()` prints them unevaluated, and a misspelled one is often an empty string,
not an error. Use `file(GENERATE OUTPUT ... CONTENT "$<...>")` to see what an expression evaluates
to, per configuration.

## Presets, workflows and toolchains

Chapter 1 introduced `CMakePresets.json`: named configurations with their generator, build directory
and cache variables, so `cmake --preset release` configures the same build everywhere. Building and
testing were two more commands with their own presets. MiniDAQ has nine configurations (debug,
release, profile, clang-release, hardened, asan-ubsan, tsan, fuzz and coverage), and CI runs six of
them on every push. To know whether a change would pass the `tsan` job, a developer had to know three
commands and their order.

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

`cmake --workflow --preset tsan` configures, builds and tests that configuration, stopping at the
first failing step. It is one configuration's whole gate, the same on a laptop as in CI, and every
configuration has one. Two mistakes could break that: a test preset naming another configuration's
build directory, and a later configuration without a workflow. `tools/check_presets.py` (test
`docs.presets`, SRS-BLD-002) checks that every visible configuration has build, test and workflow
presets of its name, that each workflow runs exactly those three in order, and that every preset the
CI matrix names exists. Its failure test removes the `tsan` workflow and expects the error that names
it.

Presets inherit, so MiniDAQ does not repeat itself. A hidden preset `base` sets the generator
(Ninja), the build directory and the shared FetchContent directory; hidden presets `gcc` and `clang`
choose the compiler; `release` inherits `base` and `gcc` and adds its build type. Until this chapter,
`gcc` and `clang` set the cache variable `CMAKE_CXX_COMPILER`. They now name a toolchain file each:

```cmake
# cmake/toolchains/clang.cmake
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
```

For a native build the two are equivalent. The reason to change is the next step. A toolchain file
is read before the first `project()` call, where CMake inspects the compiler, and it is the one place
for what describes the target platform rather than the project. A cross toolchain file for an ARM
acquisition computer would add `CMAKE_SYSTEM_NAME` and `CMAKE_SYSTEM_PROCESSOR`, a `CMAKE_SYSROOT`
with the target's headers and libraries, and `CMAKE_FIND_ROOT_PATH_MODE_*` settings so that
`find_package` searches the sysroot, never the build machine's `/usr`. With the compilers already in
toolchain files, that build is a new file and a new preset, not a change to every preset.

The presets file is shared and reviewed. A developer's own settings (a local compiler, a ccache
launcher, another build directory) go in `CMakeUserPresets.json`, which may inherit the project's
presets and is not committed. Exercise 32.2 writes the presets of a small project whose `asan`
configuration must find a read past an array that no normal-build test sees. Its starter compiles
with `-fsanitize=address` but does not link with it, and the build fails: a sanitizer is a runtime
library as well as instrumentation, and the preset needs both.

Figure [](#fig-ch32-presets) shows the whole set.

```{.figure #fig-ch32-presets src="book/figures/tikz/ch32/presets.tex" caption="MiniDAQ's configure presets, from CMakePresets.json. Three hidden presets carry the shared settings and the two compilers; the nine visible ones each inherit base and one compiler and have a workflow of their own." alt="A tree. The hidden preset base, with Ninja and the shared deps directory, above the hidden presets gcc and clang. Under gcc: debug, release, profile and hardened. Under clang: clang-release, asan-ubsan, tsan, fuzz and coverage. A note says each visible preset has a workflow that configures, builds and tests." width="85%"}
```

## Installing a library as a package

The physicist in the opening story needed three things: the headers, the library, and how to use
them (include directory, other libraries, C++ standard). The first two are files. The third is what
a CMake package provides: a file that another project's `find_package(recon)` reads, creating an
*imported target* `recon::projector` with the same usage requirements as in MiniDAQ's build. The user
writes three lines:

```{.cmake include="recon/tests/consumer/CMakeLists.txt" snippet="consumer"}
```

and gets the include directory, the C++23 requirement and the thread library, wherever the package
was installed. That took four pieces in `recon/CMakeLists.txt`.

**Usage requirements that are true in both places.** The target's include directory was the source
tree's `recon/include`, an absolute path that may not exist once installed. The target now states
one path per context:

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

The snippet's other change is subtler. The warnings target is linked privately, but a static
library's private dependency is still exported as a link dependency, because the user's program must
link whatever the library's objects need. `minidaq::warnings` is not installed, so the export would
name a target the user cannot have:

```text
CMake Error: install(EXPORT "reconTargets" ...) includes target "recon_projector" which requires
target "minidaq_warnings" that is not in any export set.
```

`$<BUILD_INTERFACE:minidaq::warnings>` keeps it in this build and out of the package. It is a
compile setting, not a link dependency, and the export now says so.

**An export set, a configuration file and a version file.** These are installed together:

```{.cmake include="recon/CMakeLists.txt" snippet="install"}
```

`install(TARGETS ... EXPORT reconTargets)` installs the archive and records the target in an export
set. `install(EXPORT ...)` writes the set as `reconTargets.cmake`, which creates `recon::projector`
as an imported target with paths relative to its own location. The configuration file is what
`find_package` looks for, and it is short:

```{.cmake include="recon/cmake/reconConfig.cmake.in"}
```

`find_dependency(Threads)` is there because the target's interface names `Threads::Threads`, which
must exist before the user's project reads `reconTargets.cmake`; the package finds its own public
dependencies first. `@PACKAGE_INIT@` and `check_required_components` come from
`configure_package_config_file`, which makes the file relocatable and reports a requested component
the package lacks. The version file decides which requests the package satisfies. MiniDAQ chose
`SameMinorVersion` before 1.0, when a minor version could change an interface, and kept it: 3.0.0
satisfies `find_package(recon 3.0)` and refuses 2.3 and 3.1. `SameMajorVersion` says what semantic
versioning promises, and is the rule to adopt once the projector's interface is a promise;
`AnyNewerVersion` promises more than most libraries keep.

**Components.** Every `install()` names the component `recon_dev`, so
`cmake --install build --component recon_dev` installs this package alone; the next section's wheel
installs a different component of the same build.

**A test that the package works.** None of this shows in MiniDAQ's own build, which uses the target
directly; a package mistake shows only in someone else's project. So the test `cmake.consumer`
(SRS-BLD-001) is someone else's project:

```{.cmake include="recon/tests/consumer_test.cmake" snippet="test"}
```

It installs the component into an empty prefix and searches every installed `.cmake` file for this
build's and source tree's paths. It then configures `recon/tests/consumer` with only that prefix on
its search path, builds and runs it. The program checks the projector's defining property, that
`<Ax, y>` equals `<x, A^T y>` for random `x` and `y`. It runs on every uninstrumented build (a
sanitizer's flags would have to be the consumer's too). Exercise 32.1 goes further: it copies the
installation elsewhere before using it, which a relocatable package must survive.

Figure [](#fig-ch32-package) puts the installed files next to what each one does.

```{.figure #fig-ch32-package src="book/figures/tikz/ch32/package.tex" caption="An installed CMake package and what find_package does with it: the version file decides, the configuration file finds the package's public dependencies, and the export set creates the imported target." alt="Left, the installed tree: include/recon/joseph.hpp, lib/librecon_projector.a, and lib/cmake/recon with reconConfig.cmake, reconConfigVersion.cmake and reconTargets.cmake. Right, a chain: find_package(recon 3.0), version SameMinorVersion, find_dependency(Threads), imported recon::projector, each linked by a dotted line to the file that provides it. A note says the cmake.consumer test builds someone else's project against the installation." width="85%"}
```

## Dependencies: pinned, found, reviewed

MiniDAQ's dependency policy is unchanged since Chapter 1, and this chapter keeps it after weighing
the alternatives. Each third-party library built into the project is fetched by FetchContent at an
exact pin, a git commit or an archive with its SHA-256:

```cmake
FetchContent_Declare(nlohmann_json
  URL      https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  SYSTEM)
```

A tag is not a pin: a tag can be moved, and a branch moves by design. A commit or archive hash names
bytes, which the SOUP list must identify and a reproducible build needs. `SYSTEM` marks the
dependency's headers as system headers, so MiniDAQ's warnings do not fire inside them. The presets
set `FETCHCONTENT_BASE_DIR` to one `.deps` directory for every configuration, and
`FETCHCONTENT_UPDATES_DISCONNECTED`, so ten build directories share one download and a configure
stays off the network once the sources are there.

Not everything is fetched. OpenSSL is a platform library: the operating system image provides it and
its security updates (Chapter 17). It is found with `find_package(OpenSSL 3.0 REQUIRED)`, and the
SBOM records the version found. The rule is about who owns the updates. A library whose security
fixes must arrive with the operating system is found; one whose exact version is part of the
product's verified state is pinned. `MINIDAQ_USE_SYSTEM_DEPS=ON` switches the pinned ones to
`find_package` too, for a distribution's offline build, at the cost of the pins.

Two checks keep the policy true. `tools/check_soup.py` (test `docs.soup`) reads the pins from
`cmake/Dependencies.cmake`. It fails if the SOUP list lacks any one's version and pin, or if a
shipped item lacks a review for the current minor version; the gate self-test changes GoogleTest's
pin and expects the failure. And `tools/make_sbom.py` writes the CycloneDX SBOM from the same pins,
which CI scans for known vulnerabilities (Chapter 17).

A package manager, Conan or vcpkg, would manage the same pins with a lock file and binary caches. For
dozens of dependencies on several platforms it is the better tool. MiniDAQ has four pinned C++
dependencies, all built from source with the project's flags and reviewed as SOUP. A second system
resolving versions would add a tool to validate and a place where a version could change outside the
SOUP list. Conan was proposed when Chapter 31 chose its tools and was not approved. ADR 0027 records
the decision with the condition that would change it: dependencies needing prebuilt binaries for
several platforms.

Figure [](#fig-ch32-deps) sorts them by who owns their updates.

```{.figure #fig-ch32-deps src="book/figures/tikz/ch32/deps.tex" caption="MiniDAQ's dependencies, from cmake/Dependencies.cmake. Four are fetched at an exact pin and built with the project's flags; two are found on the platform, whose image owns their updates." alt="Two rows. Fetched at a commit or hash: nlohmann_json 3.12.0 in the product, pybind11 3.1.0 for the projector module, GoogleTest 1.15.2 for tests only, Google Benchmark 1.9.1 for benchmarks only. Found on the platform: OpenSSL 3.0 for TLS and signatures, Python 3 for the module's headers. A note says each is on the SOUP list and in the SBOM." width="95%"}
```

::: box-mistakes
- **A dependency pinned by tag or branch.** It names a moving reference, not bytes. Pin a commit or
  an archive hash.
- **`include_directories()` and `add_compile_options()` at the top level.** They apply to every
  target below, third-party code included. State requirements on targets.
- **Everything `PUBLIC`.** Every user then depends on everything. Private unless a header needs it.
- **An absolute path of the source tree in an exported target.** It names one machine. Use
  `BUILD_INTERFACE` and `INSTALL_INTERFACE`.
- **A package that is never used from outside in a test.** Its mistakes show only in someone else's
  project. Install it into an empty prefix and build a consumer against it.
- **A sanitizer in the compile flags only.** Its runtime is a library: link with it too.
- **A generator expression in `if()`.** It is unevaluated text there, so the test does not depend
  on the configuration: `if($<CONFIG:Debug>)` is false even in Debug. Keep the condition inside
  the generator expression, `$<$<CONFIG:Debug>:...>`.
:::

## A wheel from the same project

Chapter 29 built the projector's Python module, `recon_cpp`, as a target of the main build, imported
by CTest from the build directory. That serves MiniDAQ's tests, not a physicist who wants
`import recon_cpp` in their own environment without a MiniDAQ build. For that Python has the wheel:
a zip of the module and its metadata, which `pip` installs.

The usual way to build a C++ extension's wheel is setuptools with a `build_ext` step that compiles
the sources itself, with its own files, flags and include directories. That is a second build system
for the same module, and the two drift: a flag added in CMake is missing from the wheel, and nothing
notices until a number differs. scikit-build-core is a Python build backend that runs CMake instead.
`recon/python/pyproject.toml` uses it to run MiniDAQ's own project:

```{.toml include="recon/python/pyproject.toml" snippet="skbuild"}
```

`cmake.source-dir` points at the repository's top, so the same `CMakeLists.txt` files build the
wheel. The defines switch off the tests, benchmarks and exercises, so the build fetches only pybind11
and compiles only the projector. `build.targets` builds the one target and `install.components`
installs the one component, which `recon/CMakeLists.txt` defines only under scikit-build-core:

```cmake
if(SKBUILD)
  install(TARGETS recon_cpp LIBRARY DESTINATION . COMPONENT recon_python)
endif()
```

scikit-build-core sets `SKBUILD`, so the install rule exists only in a wheel build, and the module
lands at the wheel's root. The result is 119 kB, holding one file of 263 kB uncompressed,
`recon_cpp.cpython-313-x86_64-linux-gnu.so`, and its metadata.

The test `recon.wheel` (SRS-BLD-003) builds the wheel with the build directory's Python, installs it
with `pip --target` into an empty directory, and runs the projector's existing tests,
`tools/test_recon_cpp.py`, against the installed module with nothing of the build tree on the path.
Its first version passed for the wrong reason. Python puts the current directory on the module path,
CTest runs tests in the build directory, and the tests imported the build's own `recon_cpp` from
there. The test now runs from its empty work directory and checks that the imported module's file is
the installed one. The CI job `python` runs it with scikit-build-core from Chapter 31's lock file,
pinned at 1.1.2 (tool TL-38).

The wheel's tag is `linux_x86_64`: it is built for this machine's platform and Python, and pip
installs it only on a match. A wheel for other Linux machines is built in a `manylinux` container
against an old C library and repaired with `auditwheel`, which copies the shared libraries it needs
into it; `cibuildwheel` automates that for several Python versions. The projector needs no shared
libraries beyond the C and C++ runtimes, so the step is small, but MiniDAQ does not take it, because
its users build from source (assumption: confirm with team how the physics group installs tools on
its analysis machines).

## Where the build time goes

Build speed shapes how a team works: a minute's rebuild after every header change is a minute not
spent testing. Measure before changing anything. `measurements/ch32/build_times.py` configures a
fresh build directory with the release preset, then times a clean build, a no-op build, and the
rebuild after touching each of four files. On the book's machine with Ubuntu 24.04 (4 CPUs, GCC 13.3,
Ninja, 4 jobs; the reference platform builds with GCC 15.2, so measure again before you rely on the
numbers):

| Step | Time | Commands |
|---|---|---|
| Configure, sources present | 6.4 s | |
| Clean build of every target | 156.6 s | 453 |
| Build with nothing to do | 2.1 s | 2 |
| After touching `core/expected.hpp` | 84.5 s | 253 |
| After touching `core/crc32.hpp` | 12.7 s | 141 |
| After touching `src/core/crc32.cpp` | 2.9 s | 129 |
| After touching `apps/minidaq_send.cpp` | 1.6 s | 2 |

Two lines explain most of it. `expected.hpp` is included directly by 39 files and, through other
headers, by most of the code, so touching it rebuilds more than half of everything: 84.5 s of a 156.6
s clean build. Touching `crc32.cpp` compiles one file but runs 129 commands: the core is a static
library, so every program and test executable that links it is relinked, 128 links in under 3 s. A
leaf source, `minidaq_send.cpp`, compiles itself and links one program.

Ninja knows what to rebuild because the compiler tells it. CMake compiles each file with `-MD -MF`,
the compiler writes every header it opened into a dependency file, and Ninja moves those lists into
its log after each compile. A header is a dependency because the compiler opened it, not because a
`CMakeLists.txt` names it. The dependency graph is exact, so the cost of an include is visible: every
`#include` in a header is paid by every file that includes it, at every change to anything it
includes.

The cure is physical design, an old subject (Lakos's book in Further reading is the classic). A
header includes what its declarations need and no more. A type used only by reference or pointer in
a header can be declared there (`struct Config;`) and defined where used. A large, often-changing
header is split from the small, stable declarations most files need. Exercise 32.3 makes the change
on a small program whose `geometry.hpp` includes `config.hpp` to hold a copy of the configuration.
Afterwards, touching `config.hpp` compiles three files instead of eleven; the test counts them with a
Ninja dry run (`ninja -n`).

Other tools trade a different cost for speed: a compiler cache (ccache) reuses objects across clean
builds and branches, precompiled headers and unity builds compile shared headers once, and a linker
such as mold shortens links. Each changes how the product is built, which for a shipped build means a
tool review and a reproducibility check (Chapter 20). MiniDAQ uses none yet; these measurements are
the baseline to judge one by.

Figure [](#fig-ch32-buildtime) draws the measurement.

```{.figure #fig-ch32-buildtime src="book/figures/plots/ch32/buildtime.py" caption="Where the build time goes. Touching expected.hpp rebuilds more than half of the clean build; touching one source of the core library compiles one file and relinks 128 executables." alt="Horizontal bars in seconds: clean build 156.6 s with 453 commands, nothing to do 2.1 s with 2, touch core/expected.hpp 84.5 s with 253, touch core/crc32.hpp 12.7 s with 141, touch core/crc32.cpp 2.9 s with 129, touch minidaq_send.cpp 1.6 s with 2." width="85%" inputs="measurements/ch32/build-times.txt"}
```

## Formatting, checked on the lines you touch

MiniDAQ's coding standard (Chapter 7) has rules for errors, untrusted input, resources and
concurrency, each enforced by a tool or test. It had no formatting rule, and after 31 chapters the
code shows it: mostly consistent within a file, not across files. That costs more than it looks. A
reformatted line can hide the one real change in a diff, and two developers whose editors format
differently produce diffs of each other's whitespace.

The usual remedy is to choose a style, run `clang-format` on every file once, and check every file
from then on. MiniDAQ measured that first. With Google's style at 100 columns (the code's width),
pointers to the left, and include blocks preserved:

```yaml
BasedOnStyle: Google
ColumnLimit: 100
DerivePointerAlignment: false
PointerAlignment: Left
IncludeBlocks: Preserve
```

`clang-format` would rewrite 1,883 lines in 308 of 619 C++ files, about 3.4% of the 54,616 lines
(`measurements/ch32/format-cost.txt`, measured after release 0.7.0). Small, but spread over half the
files, and `git blame` would show the format commit on each of those lines instead of the change that
wrote it. A line's history is how a regulated team answers "why is this here?" (Chapter 21 used
bisect to find a regression's commit), and a reformatting commit buries it. `IncludeBlocks: Preserve`
was chosen for the same reason: Google's include regrouping would move 75 more lines in five more
otherwise untouched files.

So `.clang-format` is checked on changed lines only (coding standard rule 1.4, ADR 0027). Git ships
the tool: `git clang-format` runs clang-format on the lines that differ between the working tree, or
the staged changes, and a commit. `tools/check_format.py` wraps it as a check (SRS-BLD-004). With
`--staged` it checks what the next commit adds; with two commits, the lines that differ between them.
It fails when clang-format would change any of those lines, and prints the fixing diff, which `git
clang-format` applies. Untouched lines are not checked, so code is formatted as it is edited, and a
file never edited again keeps its history.

The check runs in two places. The CI job `format`, the gate, runs it on the lines of the push or the
pull request: the commit before the push and the pushed commit, or the pull request's base and head,
or the last commit alone when a new branch has no "before". The second place is a pre-commit hook,
`tools/hooks/pre-commit`. It finds the same problem one push earlier and checks three more things on
the staged changes (SRS-BLD-005):

- whitespace errors and conflict markers (`git diff --cached --check`);
- ruff on the staged Python files of the analysis package;
- an e-mail address in an added line, other than a placeholder (`example.com`, `example.invalid`) or
  a no-reply address.

The last is there because the repository is public: a committed address is published with its
history, and removing it means a history rewrite. A hook is installed per clone
(`git config core.hooksPath tools/hooks`), can be skipped with `git commit --no-verify`, and does
nothing where it is not installed. That is why CI's job is the gate and the hook a convenience.

The hook's first day found a defect in itself. Its address pattern matched `+@unittest.skipUnless`,
a Python decorator on an added line in a diff, and refused the commit of Exercise 32.3's test. The
pattern now requires the part before `@` to start with a letter or digit, and a test commits a
decorator. The hook's own test also had to build its sample address at run time: written as a
literal, the hook refused to commit its own test.

Both tools are verified as Chapter 20 verifies tools whose output is evidence.
`tools/test_check_format.py` and `tools/test_pre_commit.py` run them in scratch repositories with the
project's `.clang-format`, showing each check failing on a planted fault and passing on clean input;
an unformatted line in an untouched old file must pass. The gate self-test gained the fault `format`,
an unformatted function added to `crc32.cpp`, which the check must catch for its reason.
clang-format's output differs between major versions, so its version is in the tool list (TL-37,
18.1.3) and the static analysis job checks it.

## When a change to the build breaks something else

Two failures in this chapter came from the build change, not the code, and both earned problem
reports.

**A release tool lost the compiler (MDQ-PR-049).** Moving the compilers into toolchain files changed
where CMake records them. A preset's cache variable is in `CMakeCache.txt`; a toolchain file's
variable is not. `tools/release_bundle.py` read the compiler's path from the cache to record its
version in the release bundle, and the CI job `reproducible-build` stopped with `KeyError:
'CMAKE_CXX_COMPILER'`. Every local run had passed, because local build directories were configured
before the change and their caches kept the old entry. The tool, and the system test report's script
that read the same entry, now fall back to the value CMake records in the build tree
(`CMakeFiles/<version>/CMakeCXXCompiler.cmake`), and two checkouts give identical archives again. A
change to how a build is configured is verified in a fresh build directory, which CI has and a
developer's machine does not.

**A test that depended on the load (MDQ-PR-048).** Running every release-build test with four jobs,
while the new exercise tests built small projects in parallel, failed Exercise 21.3's concurrent
snapshot test once. Under six busy processes on four CPUs it failed 249 times in 300: its 20,000
snapshots took about a millisecond, finishing before the writer thread had recorded anything. It is
MDQ-PR-028's defect, found in the product's flight recorder test at release 0.4.0, in the exercise's
copy of that test, which the search for other instances missed. The writer now counts down a
`std::latch` after its first event, and the test passed 300 times under the same load. CAPA-0001
counts it at the 0.7.0 effectiveness check.

## What this leaves out

C++20 modules (MiniDAQ uses none and sets `CMAKE_CXX_SCAN_FOR_MODULES OFF`, because clang-tidy cannot
read the scan's compile commands), shared-library versioning (`SOVERSION`, run paths, symbol
visibility) and an actual cross build are left out; the toolchain files are ready for the last. A
package manager, a compiler cache, a faster linker and `include-what-you-use` are each a reasonable
next step with the costs named above; `clang-tidy` is in Chapter 7.

::: box-regulated
- **The build is part of the software's configuration.** IEC 62304 expects the tools and the
  environment that build the software to be identified and controlled. Pinned dependencies, a SOUP
  list that a test keeps in agreement with the pins, toolchain files and presets under version
  control, and a reproducibility check are how MiniDAQ meets that (IEC 62304 clauses 8 and 5.8; how
  your team meets them is an assumption: confirm with team).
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
`pulse::pulse`, from any directory it is installed to. *Time:* 60 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch32/e1_install/`.

**Exercise 32.2 (E): One command per configuration.** *Goal:* write the presets of a small project
so that `cmake --workflow --preset dev` and `cmake --workflow --preset asan` each configure, build
and test it. *Time:* 30 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch32/e2_presets/`.

**Exercise 32.3 (M): A header that costs a rebuild.** *Goal:* make a change to `config.hpp`
recompile only the three sources that use the configuration. *Time:* 30 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch32/e3_rebuild/`.

**Exercise 32.4 (M): A dependency pinned by its bytes.** *Goal:* fetch a library pinned by the
SHA-256 of its archive, with its headers outside the project's warnings. *Time:* 60 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch32/e4_pin/`.

## MiniDAQ milestone: the build as an interface {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ's projector library installs as a CMake package that a test uses from outside,
every configuration is one workflow command, the projector's module builds as a wheel from the same
project, the build's times are measured, and every changed C++ line is checked against
`.clang-format` in CI and in a pre-commit hook. **Start:** tag `ch31`. **End:** tag `ch32`.
:::

1. Write change request CR-0018 and ADR 0027; add SRS-BLD-001 to SRS-BLD-005 (SRS version 21), TL-37
   and TL-38 to the tool list, rule 1.4 to the coding standard (version 5) and the formatting check
   to the development plan (version 11); update the architecture description (version 18) and review
   the threat model (version 6).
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

**Definition of done.** `ci/run_all.sh` is green on all six presets; the CI jobs `format` and
`python` pass; `cmake.consumer` and `recon.wheel` pass; the gate self-test catches `format` for its
reason; the reproducibility check gives identical archives; the trace matrix shows SRS-BLD-001 to
SRS-BLD-005 tested; every starter of the chapter fails. Tag `ch32`.

## Summary {.unnumbered}

- A target's usage requirements are what it passes on: `PRIVATE` for its own sources, `INTERFACE`
  for its users, `PUBLIC` for both. Private unless a header needs it; build settings such as
  warnings live in `INTERFACE` libraries linked privately.
- Generator expressions are evaluated at generation, per configuration; `BUILD_INTERFACE` and
  `INSTALL_INTERFACE` give a target one value in the build and another once installed.
- Every configuration has a workflow preset, the whole gate in one command; `docs.presets` keeps the
  presets and the CI matrix consistent. Compilers come from toolchain files, where a cross build
  adds its system, sysroot and search modes.
- `recon::projector` installs as a CMake package (export set, configuration file with
  `find_dependency`, `SameMinorVersion` version file, component `recon_dev`); `cmake.consumer`
  installs it into an empty prefix and builds and runs a project that uses it.
- Dependencies are pinned by commit or archive hash, shared in one download directory, checked
  against the SOUP list and scanned through the SBOM; platform libraries are found. No package
  manager, for four reviewed dependencies.
- scikit-build-core builds the projector's wheel from the main project, one target and one
  component; `recon.wheel` tests the installed module with nothing of the build tree on the path.
- A clean build takes 156.6 s; touching a header included by most of the code costs 84.5 s, a leaf
  source 1.6 s. Includes in headers are paid by every includer; forward declarations and smaller
  headers cut the cost.
- `.clang-format` is checked on changed lines, by a pre-commit hook and the CI job `format`;
  reformatting the tree would have rewritten 1,883 lines in 308 files and buried their history.
- A change to the build is tested in a fresh build directory (MDQ-PR-049), and a test that starts a
  thread waits for it to start (MDQ-PR-048).

## Further reading {.unnumbered}

- The CMake documentation: `cmake-buildsystem(7)` for targets and usage requirements,
  `cmake-generator-expressions(7)`, `cmake-presets(7)`, `cmake-toolchains(7)`, `cmake-packages(7)`,
  and the modules `CMakePackageConfigHelpers`, `CMakeFindDependencyMacro` and `FetchContent`.
- C. Scott, *Professional CMake: A Practical Guide*, Crascit, updated with each CMake release.
- J. Lakos, *Large-Scale C++ Software Design*, Addison-Wesley, 1996, on physical design: the
  dependencies between files and what they cost a build.
- The scikit-build-core documentation, on the `[tool.scikit-build]` settings, and the Python
  Packaging User Guide, on wheels and platform tags; PEP 600 for `manylinux` tags.

