# How to use this book {.unnumbered #how-to-use}

This book teaches you to build the data acquisition software of a PET scanner in modern C++, and
to build it the way regulated medical device software must be built. It is practice-heavy: every
chapter grows MiniDAQ, a simulated PET data acquisition system with its own regulated software
file, and every code listing is compiled and tested from the companion repository.

Figure [](#fig-front-journey) is the system in one picture: the path of one event from the
decay to the hospital's archive, with the chapters that teach each step, and the chapters that
surround every step.

```{.figure #fig-front-journey src="book/figures/tikz/front/journey.tex" caption="One event's journey through MiniDAQ, with the chapters that teach each step. The chapters on C++ and Linux, the regulated life cycle and the team apply to every step." alt="Ten boxes in two rows joined by arrows, each with its chapters. Top row, left to right: a decay and two photons, Chapter 8; crystals and SiPMs, Chapter 8; the front-end board, time and energy, Chapters 9, 24 and 38; the link, UDP packets, Chapters 9 and 23; the sorter, coincidences, Chapters 10 and 11. Bottom row, right to left: list mode and sinograms, Chapter 12; calibration and corrections, Chapters 26 and 27; reconstruction with OSEM and TOF, Chapters 28, 29 and 39; image quality, Chapter 30; DICOM to the PACS, Chapter 35. Three gray bands below name what surrounds every step: Parts I and V, Parts III and IV, and Parts VII to X." width="100%"}
```

## How a chapter is built {.unnumbered}

Every chapter has the same shape:

1. **Why it matters**, a short scene from the daily work, the learning objectives, and the
   prerequisites with an estimate of the reading, exercise and milestone time.
2. **Sections** that go from the intuition to a worked example. Boxes mark common mistakes, what
   changes in regulated work, and the questions worth asking your own team.
3. **Exercises**, marked E (easy), M (medium) or H (hard). Each has a goal, a starter, acceptance
   tests and a time estimate. At least one chapter of each Part, and every chapter of Parts 0, XI
   and XII, also has an audit, marked A: an agent's
   change to review with tests (see "A second path: by skill" below). Every starter fails
   its acceptance tests until you have done the work; the solutions manual and the repository
   hold a solution that passes them.
4. **A MiniDAQ milestone** with a definition of done.
5. **Check yourself** questions, a summary, and the references.

Two kinds of statement need care. Where a claim depends on a source that changes, such as the
current edition of a standard or the revision of a guidance, the text says "at the time of
writing" or names the source to cite; where the book could not check something, such as a
result on bare metal, it says so in the sentence. The marker *assumption: confirm with team*
marks a number or a practice that is typical but differs between scanners and companies, such
as a hardware rate or who approves a change: ask the people who own it for the value that
applies to your system.

## Choosing your path {.unnumbered}

If the book is with you on the job rather than in a course, start from the task in front of you:
[Find it fast](#find-it-fast), before this page, names the sections to open for the common
situations of the work, and the index at the end lists the terms.

The time estimates add up to a lot of work, more than most readers will do in one pass. Two
paths through each chapter help:

- **The core path** is the reading and the milestone. It is what you need to follow the next
  chapters and to keep MiniDAQ complete.
- **The full path** adds every exercise. Do the exercises in the order the chapter lists them;
  several chapters say which ones to keep when time is short, and the ones marked H and the
  extras can wait.

The Parts are printed in the order MiniDAQ grew, and three of them can be taken out of that
order:

- **Part 0** is the on-ramp. Each of its chapters ends where a chapter of Part I starts. If you
  use C++, Linux and threads every day, answer a chapter's Check yourself questions and skip the
  chapter when you can; start at Chapter 1 and come back when a prerequisite sends you.
- **Part XI** continues Chapter 37. It needs the sorter and the list mode (Chapters 10 and 12),
  Parts III and IV, and Chapters 23 and 36; it does not need Part VI, Part VIII or Part X.
- **Part XII** continues the reconstruction of Part VI. Chapters 46 to 48 need Chapters 3, 5,
  28, 29 and 32, and Chapter 48 needs Chapter 39 for its section on list mode; Chapter 49 needs
  Chapters 28, 30 and 31. None of them needs Part XI.

Parts XI and XII, and Appendix C with them, go beyond what a typical data acquisition or C++
role asks for in its first year: a team's own agent tooling under a quality system (Chapters 44
and 45, Appendix C), GPU programming (Chapters 47 and 48) and deep learning (Chapter 49). If
your time is short, they can wait until the work calls for them. The parts of them that apply
to most teams are Chapters 41 to 43 (requirements that are hard to misread, verifying code you
did not write, deciding an interface before it is built) and Chapter 46 (OpenMP with
reproducible results).

If you read selectively, protect Parts I and II and Chapter 14 (IEC 62304): together they are
the data acquisition system, its C++ and the regulated life cycle that every other chapter
builds on. Keep a list of the exercises you skip. A real system you work on later is often the
best reason to come back to one.

Answer the Check yourself questions from memory a day or two after you read a chapter, and keep
a short learning log: the numbers you measured on your own machine, the questions you could not
answer, and what to revisit. The solutions manual, a separate book, has model answers to the
Check yourself questions of Part 0, of Chapters 1 to 17 and of Chapters 50 and 51; compare yours
with them after you have answered. For the other chapters, each question asks for a point the
chapter makes, and the chapter's summary gathers those points.

### A second path: by skill {.unnumbered}

The chapters follow the system, from the detector to the archive. You can also read the book by
the skills it trains: the nine skills of an engineer whose team uses AI agents, such as
specifying, reviewing code you did not write, reasoning about risk and working with the people
around the code. Appendix B, the skills
map, links each skill to its chapters, exercises and records. Read by skill in this order, each
step resting on the one before; the skill's number is its number in Appendix B, which lists the
skills in another order:

1. **Domain and foundations** (skill 8): Chapters 8, 1 to 3 and 10, and the chapters of Part 0 you
   need. You cannot judge a coincidence window or a lock-free queue you do not understand.
2. **Specify** (skill 1): Chapters 14, 18 and 41, then 33's acceptance.
3. **Review and verify** (skill 2): Chapters 21, 37 and 42, and the audit exercises, marked A, of every
   Part: in each, you receive a change as an agent proposed it, with its specification and
   its session, and write the tests that reject it and accept the corrected change. These
   sessions were written for the book and are frozen in the repository, so that every reader
   audits the same change; none is the log of a particular agent. The defects are real: in
   Parts I to X each one is taken from MiniDAQ's own problem reports.
4. **Risk and safety** (skill 4): Chapters 15, 17 and 42.
5. **Architecture and interfaces** (skill 3): Chapters 6 and 43, and Appendix A.
6. **Tools under the quality system** (skill 5): Chapters 16, 20 and 45.
7. **Debug and measure** (skill 6): Chapters 5, 21 and 23.
8. **Agent workflows** (skill 7): Chapters 37, 36, 44 and 45, and Appendix C.
9. **Communicate and work in a team** (skill 9): Chapters 50 and 51, then 34 and 21 again with them in
   mind.

On this path, do the audit exercises even when time is short: they take an hour or less each,
and they train the judgment the rest of the work depends on. Appendix B ends with a
self-assessment to tell you where to go back.

## The companion repository {.unnumbered}

Everything the book builds is in the companion repository,
<https://github.com/OussamaSegh/detector-to-diagnosis>. Each release of the book also comes with
a zip of the code at the same version on the download page,
<https://oussamasegh.github.io/detector-to-diagnosis/>. This section takes you from nothing to a
working MiniDAQ and your first exercise; do it before the first chapter you read, Chapter F1 or
Chapter 1.

### What you need {.unnumbered}

MiniDAQ is Linux software: it uses Linux interfaces (real-time scheduling, CPU affinity, `eventfd`,
batched socket receives, the kernel's network counters, systemd), so it builds and runs on Linux
only. Ubuntu 26.04 LTS is the reference, on x86-64 or on 64-bit ARM (aarch64), with GCC 15,
Clang 21 and OpenSSL 3.5: the book's code is built and tested there in every run of its
continuous integration. (Up to version 2.3 the reference was Ubuntu 24.04, and a measurement made
then says so; Ubuntu 24.04's GCC 13 and Clang 18 cannot build the code as written, because it
uses C++23 that their standard library lacks.) Another recent distribution works with its own package names. A virtual
machine works for everything; the one thing it changes is the timing measurements of Chapters 4,
5 and 23, whose numbers then include the hypervisor (the shapes of the results still show). On
Windows, use WSL2 with an Ubuntu 26.04 distribution. Plan for 4 GB of memory and 15 GB of disk.

**On a Mac with Apple silicon.** Work in an Ubuntu 26.04 virtual machine for 64-bit ARM, which runs
at native speed. Two free ways to get one:

- **OrbStack** (<https://orbstack.dev>, free for personal use at the time of writing): install it,
  then in the macOS terminal run `orb create ubuntu:resolute minidaq` once, and `orb -m minidaq`
  each time to open a shell in the machine.
- **UTM** (<https://mac.getutm.app>): create a virtual machine with "Virtualize", Linux, and the
  Ubuntu 26.04 Server image for ARM64 from <https://ubuntu.com/download/server/arm>.

Give the machine at least 4 CPUs and 8 GB of memory if your Mac has it to spare, keep the
repository in the machine's own file system (your Linux home directory) rather than in a folder
shared with macOS, which builds much more slowly, and edit with any editor that can open files in
the machine (VS Code's remote extensions can). Then follow the Linux instructions below in the
machine's shell. What changes on ARM is small and the book points it out where it matters:

- The SIMD listings of Chapter 5 (AVX2 and AVX-512) are x86-64 instructions. On ARM, MiniDAQ uses
  its portable branchless filter instead, and the SIMD tests check that the fallback gives the
  same results; read the listings, and expect your own measurements to show the fallback.
- Exercise 4.5 reads the x86 time-stamp counter. On ARM its solution returns 0, as the exercise
  asks, and its two timing tests report themselves as skipped.
- The control-flow protection of the hardened build (Chapter 7, `-fcf-protection`, Intel CET)
  exists only on x86-64, so the hardening check does not ask for it on ARM.
- Inside a virtual machine, `perf` may not see the processor's hardware counters. If `perf stat`
  prints `<not supported>` for cycles, use the software event `-e cpu-clock`, which works
  everywhere.
- Every benchmark number in the book was measured on an x86-64 server. Yours will differ; compare
  the ratios and the shapes, not the absolute numbers.

Install the compilers and build tools once:

```bash
sudo apt-get install -y build-essential cmake ninja-build git python3 python3-numpy \
  python3-scipy python3-matplotlib python3-dev clang clang-tidy clang-format libclang-rt-dev \
  libssl-dev
```

SciPy and Matplotlib are for the end-to-end system test (`system.e2e`), which runs the daily quality
control of Chapter 31 on the data it acquires; without them that one test fails.

A few chapters use one more tool, and say so in their prerequisites: `linux-tools-generic` for
`perf` (Chapter 5), `gdb` (Chapter 21), `iverilog` for the firmware listing (Chapter 24,
optional). Everything else, such as GoogleTest, nlohmann/json and pybind11, is
downloaded by CMake at a pinned version the first time you configure.

### Get the code and build it {.unnumbered}

```bash
git clone https://github.com/OussamaSegh/detector-to-diagnosis.git
cd detector-to-diagnosis
cmake --preset debug                 # configure into build/debug
cmake --build --preset debug         # compile MiniDAQ, its tools and the tests
ctest --preset debug -LE starter     # run every test; all must pass
```

The first configure takes a few minutes because it fetches the dependencies; a full build takes a
few more. Other presets build the same code in other ways and are introduced where the book needs
them: `release` for measurements, `asan-ubsan` and `tsan` for the sanitizers (Chapters 2 and 3),
`coverage` (Chapter 18). `ci/run_all.sh` runs every configuration the continuous integration
runs, which is what you do before you call a change finished.

### Run MiniDAQ {.unnumbered}

The programs are in `build/debug/minidaq/apps/`, and each prints its usage when it is given
`--help`. A first session with the acquisition server and its command-line client, in two
terminals:

```bash
# terminal 1: the server, with an audit trail of every command
build/debug/minidaq/apps/minidaq_server --audit audit.jsonl

# terminal 2: configure a two-second run, start it, wait for its end, read the status
build/debug/minidaq/apps/minidaq_ctl configure minidaq/configs/short-run.json
build/debug/minidaq/apps/minidaq_ctl start
build/debug/minidaq/apps/minidaq_ctl wait configured 30
build/debug/minidaq/apps/minidaq_ctl status
```

The client finds the server's access token by itself (Chapter 17 explains how). Stop the server
with Ctrl+C. Do not worry if MiniDAQ is larger than the chapter you are reading: the repository's
main branch holds the finished system, and the chapter tags described next show it as it grows.

### Follow MiniDAQ chapter by chapter {.unnumbered}

The repository has one git tag per chapter: `ch00` is the empty starting point, and `chNN` is
the repository at the end of Chapter NN. To work on a chapter's milestone from the end of the
chapter before it, make a branch of your own at that tag:

```bash
git switch -c my-ch08 ch07     # Chapter 8's milestone, starting from the end of Chapter 7
# ... your work, with commits ...
git diff ch08 -- minidaq/      # compare with the book's milestone when you are done
```

Your branch keeps your work; `git switch main` brings back the finished system. Book releases are
tagged `book-vX.Y.Z`, and the code of a release matches the book of the same version.

### Do the exercises {.unnumbered}

Every exercise lives in `exercises/chNN/eM_name/` (`exercises/fN/eM_name/` for Part 0) with
four parts: `README.md` states the goal and the acceptance criteria, `starter/` is where you
work, `tests/` holds the acceptance tests, and `solution/` holds a solution that passes them. The starters are not built by default, because
their tests fail until you have done the work. Build them in a directory of their own:

```bash
cmake --preset debug -B build/mine -DMINIDAQ_BUILD_STARTERS=ON
cmake --build build/mine
ctest --test-dir build/mine -L starter -R ch01/e1     # your work: red until it is done
ctest --test-dir build/mine -L solution -R ch01/e1    # the reference solution: always green
```

Edit the files in `starter/`, rebuild, and run the starter's tests again until they pass. The
tests are the acceptance criteria, so do not change them to make them pass. A few exercises
are written in Python or are measurements; their README says how to run them. The solutions
manual, a separate book, explains every solution: the key points, and the wrong answers people
commonly give. Read it after you have tried, not before.

### Measurements, documents and the book itself {.unnumbered}

A number the book quotes from a measurement has its raw results and the script that produced
it under `measurements/chNN/`. For Chapters 2 and 3, whose first runs were not kept, the folder
holds a rerun of the chapter's benchmarks at its tag, next to the values printed. Run the script
to measure your own machine, and expect different numbers with the same shape. The architecture, the decision records and, from Part III, the
regulatory file are under `docs/`. The book and the solutions manual are built from `book/` with
`book/build.sh`; the repository README lists the packages that needs.

### When something does not work {.unnumbered}

- **A test fails on a fresh clone.** Check that you are on a tag or on `main` with no local
  changes (`git status`), then rebuild from scratch with `rm -rf build/debug`. If it still
  fails, the failure is worth reporting as an issue on the repository, with the output of
  `ctest --output-on-failure`.
- **Real-time settings are refused.** `SCHED_FIFO` and locked memory need permissions an
  ordinary user does not have; Chapter 4 explains which, and how to grant them.
- **The disk fills up.** Each preset has its own build directory; delete the ones you no longer
  use.
- **The book seems wrong.** The download page lists the errata of every released version,
  with what to read instead. An error that is not there is worth reporting with the
  repository's "Erratum in the book" issue form: the version, the place and what it should say.
