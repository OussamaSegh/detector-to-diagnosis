# Detector to Diagnosis: the companion code, version {{VERSION}}

This zip is the companion of the book *Detector to Diagnosis: The On-the-Job Guide to Medical
Imaging Software in Modern C++*. It holds MiniDAQ, the simulated PET data acquisition chain that the book
builds, and every exercise of the book with its starter, its solution, its tests and its data.

It was made from commit `{{COMMIT}}` of the book's repository, dated {{DATE}}, by
`tools/companion_zip.py`: {{FILES}} files and {{EXERCISES}} exercises. The same commit always
gives the same zip, byte for byte; its SHA-256 is in the release record of version {{VERSION}}
(`docs/regulatory/releases/`) and on the book's download page.

MiniDAQ is a learning project, not a medical device. The code is under the MIT license (`LICENSE`).

## What is inside

| Path | What |
|---|---|
| `minidaq/` | The acquisition library, the server, the command-line client and their tests |
| `recon/`, `analysis/` | The reconstruction and the analysis package in Python and C++ |
| `exercises/chNN/eK_name/` | Each exercise: `README.md`, `starter/`, `solution/`, `tests/` and its data |
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/` | The build and its presets (`debug`, `release`, `clang-release`, ...) |
| `tools/`, `ci/`, `benchmarks/`, `fuzz/` | The project's checks and generators, CI scripts, benchmarks and fuzzers |
| `docs/` | The architecture, the decision records and the regulatory file the book writes |
| `hw/`, `packaging/`, `platform/` | The board's register map and firmware listing, the system units, the platform |

The book's own sources, the raw measurements behind its numbers and the project's internal
handover note are not in the zip: they are
not needed to build or to do the exercises, and they are in the book's repository. The tests
that read the repository's git history are labeled `repository`; they cannot run here and are
left out with `-LE repository`.

## 1. Install the toolchain (Ubuntu 26.04)

MiniDAQ builds on Linux, x86-64 or aarch64, with GCC 15 or Clang 21 (C++23). On a Mac with Apple
silicon, work in an Ubuntu 26.04 ARM64 virtual machine; on Windows, in WSL2 with Ubuntu 26.04.
The book's front matter, *How to use this book*, has the details.

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git unzip python3 python3-numpy \
  python3-scipy python3-matplotlib python3-dev clang clang-tidy clang-format libclang-rt-dev \
  libssl-dev
```

The first configure downloads GoogleTest, Google Benchmark, nlohmann/json and pybind11 at the
versions the build pins, so it needs a network connection. Offline, install
`libgtest-dev libgmock-dev libbenchmark-dev nlohmann-json3-dev pybind11-dev` and configure with
`-DMINIDAQ_USE_SYSTEM_DEPS=ON`.

## 2. Build and run the unit tests

```bash
unzip {{TOP}}.zip && cd {{TOP}}
cmake --preset debug                 # configure into build/debug
cmake --build --preset debug         # MiniDAQ, its tools, the tests and the exercise solutions
ctest --preset debug -L unit -LE repository
```

Every test must pass. The system tests (`ctest --preset debug -L system`) run the programs as an
operator would and take a few minutes more.

## 3. A first MiniDAQ session

In two terminals:

```bash
# terminal 1: the server, with an audit trail of every command
build/debug/minidaq/apps/minidaq_server --audit audit.jsonl

# terminal 2: configure a two-second run, start it, wait for its end, read the status
build/debug/minidaq/apps/minidaq_ctl configure minidaq/configs/short-run.json
build/debug/minidaq/apps/minidaq_ctl start
build/debug/minidaq/apps/minidaq_ctl wait configured 30
build/debug/minidaq/apps/minidaq_ctl status
```

## 4. Do an exercise

Each exercise's `README.md` gives its goal, its time and its acceptance tests. The starters are
built in their own directory, and their tests fail until you complete them:

```bash
cmake -S . -B build/starters -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DMINIDAQ_BUILD_EXERCISES=ON -DMINIDAQ_BUILD_STARTERS=ON
cmake --build build/starters
ctest --test-dir build/starters -L starter -R '^ch02/e2_aos_soa/'   # fails: the TODOs are yours
```

Edit the files in the exercise's `starter/`, build again and run the same `ctest` line until it
passes. The `solution/` beside it passes the same tests (`ctest --preset debug -L solution`);
read it after your own attempt.
