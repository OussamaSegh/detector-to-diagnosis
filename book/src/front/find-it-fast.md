# Find it fast: by task {.unnumbered #find-it-fast}

This book is built to be opened at work, in the middle of a task, as well as read in
order. This page is the way in for that. Find the situation you are in, read the
section named first, and add the others when you need more. Each chapter can be opened on its
own; the sections it relies on are named in its prerequisites. The index at the end of the
book lists the terms, and in the EPUB every chapter, exercise and index entry is a link.

Four habits make the book useful on the job:

- **Open the section, not the chapter.** The table of contents lists the sections of every
  chapter, under its Part.
- **Try an idea on MiniDAQ, not on the product.** MiniDAQ is a model. See the idea work in the
  companion repository, then find how your own codebase does it; the differences are often
  what is most worth learning.
- **Keep Part 0 for the basics that feel shaky.** Chapters F1 to F7 refresh C++, Linux,
  concurrency, design patterns and data structures, each ending where a chapter of Part I
  starts.
- **Let Parts XI and XII wait when time is short.** They go beyond what a typical data
  acquisition or C++ role asks for in its first year: a team's own agent tooling (Chapters 44
  and 45, and Appendix C with them), GPU programming (Chapters 47 and 48) and deep learning
  (Chapter 49). Chapters 41 to 43 and 46 are the parts of them that apply to most teams, and
  the situations below name them where they help.

## A term you know by name {.unnumbered}

- **Start with** the index at the end of the book. It lists the terms of the work, from
  `SO_RCVBUF`, `fsync` and CMake presets to sinograms, DICOM UIDs and CAPA, with
  subentries under the larger topics. In the EPUB each entry links to the first place that
  each chapter uses the term; in the PDF it gives the pages.
- **Then** the table of contents, which lists every section under its chapter, for a topic
  rather than a single term.

## Your first weeks on a codebase {.unnumbered}

- **Steps, on the job:** [find why a service does not start](#steps-f3) (Chapter F3); and [reproduce
  the last release](#steps-ch34) (Chapter 34).
- **Start with** Chapter 34, ["Days 1 to 10"](#days-1-to-10-build-it-run-it-reproduce-one-release),
  ["Reading the documents in an order that pays"](#reading-the-documents-in-an-order-that-pays),
  ["A survey of the codebase"](#a-survey-of-the-codebase) and
  ["Files that change together"](#files-that-change-together).
- **Then** Chapter 32 to read the build, Chapter 36 for the team's Git workflow, Chapter 6 to
  name the layers you find, and Chapter 14 to read the software development plan.
- **Refresher:** Chapter F3, Linux and the toolchain.

## Your first change {.unnumbered}

- **Steps, on the job:** [fix a linker error](#steps-f1) (Chapter F1); [check whether the compiler
  has a feature](#steps-f2) (Chapter F2); and [install a library as a CMake package](#steps-ch32)
  (Chapter 32).
- **Start with** Chapter 34,
  ["Before the first change: characterization tests"](#before-the-first-change-characterization-tests)
  and ["The first change"](#the-first-change).
- **Then** Chapter 18 for the unit tests, and Chapter 16,
  ["Working in a QMS, day to day"](#working-in-a-qms-day-to-day).

## A data acquisition or coincidence-sorting ticket {.unnumbered}

- **Steps, on the job:** [count coincidences by truth](#steps-ch08) (Chapter 8); [check a sorter's
  properties](#steps-ch10) (Chapter 10); [budget the chain from crystal to disk](#steps-ch11)
  (Chapter 11); and [make a file durable](#steps-ch12) (Chapter 12).
- **Start with** Chapter 10, coincidence sorting.
- **Then** Chapter 9 for where the data comes from, Chapter 11 for what changes at a high count
  rate, Chapter 12 for where the data goes, and Chapter 41,
  ["The merge, specified twice"](#the-merge-specified-twice), when the data comes from several
  readout nodes.
- **Physics background:** Chapters 8 and 39.
- **Refresher:** Chapter F7, data structures to lock-free.

## A timing, latency or throughput problem {.unnumbered}

- **Steps, on the job:** [find false sharing](#steps-ch02) (Chapter 2); [read a latency
  report](#steps-ch04) (Chapter 4); [prove a speedup is real](#steps-ch05) (Chapter 5); [tune a
  receive host](#steps-ch23) (Chapter 23); [move a hot loop from Python to C++](#steps-ch29)
  (Chapter 29); and [measure clock shifts from the coincidences](#steps-ch38) (Chapter 38).
- **Start with** Chapter 5, ["Benchmark hygiene"](#benchmark-hygiene) and
  ["Finding where the time goes: perf and flame graphs"](#finding-where-the-time-goes-perf-and-flame-graphs):
  measure before you change anything. Then Chapter 4,
  ["Measuring latency"](#measuring-latency).
- **Then** Chapter 3 for the pipeline and its queues, Chapter 22 for CPU affinity and the
  hardware, Chapter 2 for memory and caches, and Chapter 46 to spread work over cores.
- **If the problem is a time stamp, not a speed:** Chapter 38, clock distribution.
- **If data goes missing on the network:** Chapter 23,
  ["Every drop has a counter"](#every-drop-has-a-counter).
- **Refresher:** Chapters F4 and F5.

## A crash, a hang or a race {.unnumbered}

- **Steps, on the job:** [make a signal handler safe](#steps-f4) (Chapter F4); [fix a queue built on
  a condition variable](#steps-f5) (Chapter F5); [fix a callback that deadlocks its event
  bus](#steps-f6) (Chapter F6); [fix a use after free in a lock-free queue](#steps-f7) (Chapter F7);
  [hunt undefined behavior with the sanitizers](#steps-ch01) (Chapter 1); [write a stress test for
  concurrent code](#steps-ch03) (Chapter 3); [read a core dump](#steps-ch21) (Chapter 21); and [find
  a race in parallel code](#steps-ch46) (Chapter 46).
- **Start with** Chapter 21, ["Reading a crash"](#reading-a-crash),
  ["Root cause analysis"](#root-cause-analysis) and
  ["Finding the change"](#finding-the-change).
- **Then** Chapter 3,
  ["Testing concurrent code: TSan, stress tests, latches and barriers"](#testing-concurrent-code-tsan-stress-tests-latches-and-barriers);
  Chapter 7 for undefined behavior and the sanitizers; Chapter 42 for a node that stops.
- **If a service will not start:** Chapter F3,
  ["Worked example: the service that does not start"](#worked-example-the-service-that-does-not-start).

## Hardware, firmware, or the interface between them {.unnumbered}

- **Steps, on the job:** [review an event-word specification](#steps-ch09) (Chapter 9); [keep a
  board's gain constant](#steps-ch22) (Chapter 22); [follow firmware from source to
  bitstream](#steps-ch24) (Chapter 24); and [order the writes of an update](#steps-ch25) (Chapter
  25).
- **Start with** Chapter 24, ["The interface control document"](#the-interface-control-document)
  and ["Handshakes and back-pressure"](#handshakes-and-back-pressure).
- **Then** Chapter 22,
  ["Timeouts, retries and the order of failure"](#timeouts-retries-and-the-order-of-failure);
  Chapter 43 for versioning an interface; Chapter 25 for the embedded platform; Chapter 9 for
  the readout.
- **Talking with the people who build it:** Chapter 50,
  ["Talking with hardware and firmware engineers"](#talking-with-hardware-and-firmware-engineers).

## A calibration to design or to check {.unnumbered}

- **Steps, on the job:** [calibrate the crystals](#steps-ch26) (Chapter 26); and [fix the sign of
  τ](#steps-ch39) (Chapter 39).
- **Start with** Chapter 26, ["Making the table: the procedure"](#making-the-table-the-procedure)
  and ["Acceptance criteria"](#acceptance-criteria).
- **Then** Chapter 38 for timing calibration, Chapter 27 for normalization and dead time, and
  Chapter 19 to prove it with data.

## Reconstruction or analysis {.unnumbered}

- **Steps, on the job:** [correct a run's counts](#steps-ch27) (Chapter 27); [test a
  reconstruction](#steps-ch28) (Chapter 28); [write an image quality specification](#steps-ch30)
  (Chapter 30); [run the QC on an acquisition](#steps-ch31) (Chapter 31); [send a series through an
  outbox](#steps-ch35) (Chapter 35); [debug a GPU result that disagrees](#steps-ch48) (Chapter 48);
  and [review a learned component](#steps-ch49) (Chapter 49).
- **Start with** Chapter 28.
- **Then** Chapter 29 for C++ behind a Python binding, Chapter 31 for the analysis package,
  Chapter 27 for the corrections, and Chapter 30 for image quality measurements.
- **On a GPU or with a neural network:** Chapters 47 to 49, beyond a typical data acquisition
  role, so they can wait until the work needs them. The book's GPU code is tested
  without a GPU; Chapter 47,
  ["Testing a kernel without a GPU"](#testing-a-kernel-without-a-gpu), says what that tests and
  what it does not.
- **Images that leave the scanner:** Chapter 35.

## Test data, and component or system tests {.unnumbered}

- **Steps, on the job:** [make a test count as evidence](#steps-ch18) (Chapter 18); [write a system
  test plan](#steps-ch19) (Chapter 19); and [fix a test that fails only in CI](#steps-ch20) (Chapter
  20).
- **Start with** Chapter 19, ["Golden data and reproducibility"](#golden-data-and-reproducibility)
  and ["Test protocols and reports"](#test-protocols-and-reports).
- **Then** Chapter 18, Chapter 42 for fuzzing and oracles, Chapter 30 for phantom
  measurements, and Chapter 12 for recording data.

## A requirement, a change request or a design note to write {.unnumbered}

- **Steps, on the job:** [record an architecture decision](#steps-ch06) (Chapter 6); [change a
  verified requirement](#steps-ch33) (Chapter 33); [check that an interface change is
  compatible](#steps-ch43) (Chapter 43); [write a design note](#steps-ch50) (Chapter 50); and
  [review an architecture](#steps-app-architecture) (Appendix A).
- **Start with** Chapter 41,
  ["What makes a requirement hard to misread"](#what-makes-a-requirement-hard-to-misread).
- **Then** Chapter 16, ["Change control and impact analysis"](#change-control-and-impact-analysis);
  Chapter 6 for decision records; Chapter 50,
  ["The bottom line first"](#the-bottom-line-first) and
  ["Numbers people decide with"](#numbers-people-decide-with).

## A change that touches safety or risk {.unnumbered}

- **Steps, on the job:** [classify a software item](#steps-ch14) (Chapter 14); and [take a design
  choice through the risk file](#steps-ch15) (Chapter 15).
- **Start with** Chapter 15, ["From hazard to harm"](#from-hazard-to-harm) and
  ["Risk control"](#risk-control).
- **Then** Chapter 14, ["Software safety classification"](#software-safety-classification),
  and Chapter 40, ["From a field report to a decision"](#from-a-field-report-to-a-decision).

## Anything about security {.unnumbered}

- **Steps, on the job:** [decide on a vulnerability finding](#steps-ch17) (Chapter 17).
- **Start with** Chapter 17, ["Threat modeling"](#threat-modeling) and
  ["The SBOM and vulnerability management"](#the-sbom-and-vulnerability-management).
- **Then** Chapter 7, Chapter 20 for the dependency checks of the pipeline, and Chapter 14,
  ["SOUP"](#soup).

## A code review, given or received {.unnumbered}

- **Steps, on the job:** [suppress a static-analysis finding](#steps-ch07) (Chapter 7); [review an
  assistant's change](#steps-ch37) (Chapter 37); [review an agent's change](#steps-ch42) (Chapter
  42); and [review a kernel](#steps-ch47) (Chapter 47).
- **Start with** Chapter 21, ["Reviewing a change"](#reviewing-a-change).
- **Then** Chapter 51, ["Giving and receiving review"](#giving-and-receiving-review), and
  Chapter 20, ["Can each gate fail?"](#can-each-gate-fail).
- **If an AI assistant wrote the change:** Chapter 37,
  ["Reviewing an assistant's change"](#reviewing-an-assistants-change), and Chapter 45.

## An audit, a release or a problem report {.unnumbered}

- **Steps, on the job:** [decide what a field report triggers](#steps-ch13) (Chapter 13); [write a
  CAPA](#steps-ch16) (Chapter 16); [bring a fix to a released version](#steps-ch36) (Chapter 36);
  and [patch an older release](#steps-ch40) (Chapter 40).
- **Start with** Chapter 16, ["Problem reports and CAPA"](#problem-reports-and-capa) and
  ["Audits"](#audits).
- **Then** Chapter 20,
  ["The release package and its evidence"](#the-release-package-and-its-evidence); Chapter 40;
  and Chapter 13 for the regulations behind them.

## A disagreement with a physicist, a clinician or quality {.unnumbered}

- **Start with** Chapter 50, the section for that person:
  ["Talking with physicists"](#talking-with-physicists),
  ["Talking with clinicians and application specialists"](#talking-with-clinicians-and-application-specialists)
  or ["Talking with quality and regulatory specialists"](#talking-with-quality-and-regulatory-specialists).
- **Then** Chapter 51, ["Disagreement"](#disagreement). For the physicist's side of the
  argument, read the physics chapter of the topic: Chapter 8, 27 or 39.

## An estimate, a plan, or a meeting with your lead {.unnumbered}

- **Steps, on the job:** [grow toward technical lead](#steps-ch51) (Chapter 51).
- **Start with** Chapter 51, ["Working with your lead"](#working-with-your-lead),
  ["Estimates, commitments and plans"](#estimates-commitments-and-plans) and
  ["Meetings that decide"](#meetings-that-decide).

## AI coding tools at work {.unnumbered}

- **Steps, on the job:** [give a specification to an agent](#steps-ch41) (Chapter 41); [write a
  guardrail hook](#steps-ch44) (Chapter 44); [validate an agent workflow](#steps-ch45) (Chapter 45);
  and [add an agent file](#steps-app-agent-patterns) (Appendix C).
- **Start with** Chapter 37 and your employer's policy for these tools.
- **Then** Chapter 45 for the workflow under a quality system, Chapter 44 for your own agent
  tooling, and Appendix C for the patterns and templates. These three go beyond a typical data
  acquisition role and can wait until your team builds its own agent tooling.

## The first 90 days, at a glance {.unnumbered}

The job sets the order, not the book. Open the book when a step calls for it.

| When           | What the work asks                                          | Where to look                                         |
|:---------------|:------------------------------------------------------------|:------------------------------------------------------|
| Weeks 1 and 2  | Build the product, run its tests, read the plans, learn who owns what | Chapters 34, 32 and 14                       |
| Weeks 3 and 4  | A first small change with its test, through review and change control | Chapters 34, 18 and 21                       |
| Month 2        | A real ticket; the hardware and the people around it        | The situations above; Chapters 50 and 51              |
| Month 3        | Own a part of the system; a first change request or design note | Chapters 41, 16 and 6                             |
| Day 90         | Look back                                                   | The self-assessment at the end of Appendix B          |
