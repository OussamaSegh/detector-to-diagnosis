# The first 90 days: taking over a data acquisition codebase {#ch34}

::: box-why
Most engineers inherit a data acquisition system: some years old, written by people who have
partly left, running in hospitals under a quality system. The first months decide whether the
newcomer becomes the person who understands it or the one who breaks it with a small change. This
chapter turns the book's questions for your team into a method: what to do first, what to read,
where the risk is, how to change code you do not yet understand, and when you own it.
:::

**A day in the life.** In week two a new engineer gets a "small" ticket: the service display shows
a count rate of 0 for a dead detector block. The function returns 0 when the live time is zero; they change it to return the error code the
display shows as "---", add a test, and the review approves. A month later the nightly QC script
fails every scanner with a disconnected test block: it had read 0 as "no counts" and now reads -1
as corrupt. The change was correct by any reading of the code. Nobody had written down that three
other programs relied on the old behavior. The engineer lacked a map, not skill.

**Before you start.** None. This chapter can be read in your first week, before the rest of the
book. It leans on a few sections, which you can open when a step calls for them: Chapter 14,
["Software safety classification"](#software-safety-classification) (software items and safety
classes); Chapter 16, ["Change control and impact analysis"](#change-control-and-impact-analysis)
and ["Working in a QMS, day to day"](#working-in-a-qms-day-to-day) (the quality system's records);
Chapter 18, ["Mutation testing"](#mutation-testing) (tests strong enough to pin behavior); Chapter
21, ["Reviewing a change"](#reviewing-a-change) and ["Finding the change"](#finding-the-change)
(review and debugging); and Chapter 33, ["Every count, between every pair of
stages"](#every-count-between-every-pair-of-stages) (the chain end to end). Reading: about 3 hours.
Exercises: 6 hours. Milestone: 3 hours. If time is short, do Exercise 34.3.

## What you are taking over

You inherit four things, each needing a different kind of attention:

- **The product**: programs, firmware interface, configuration, data formats. In MiniDAQ, about 130
  source files in 22 software items.
- **The evidence**: requirements, classification, risk file, tests, problem reports, release
  records. A code change that leaves the evidence behind is incomplete.
- **The environment**: the build, the SOUP, the CI, the test benches with real hardware.
- **The people and the process**: who decides, who reviews, who knows the history. None of it is in
  the repository.

A data acquisition system adds three particulars. Its data cannot be acquired again, so silent loss
is the hazard the design guards against (H-01 in MiniDAQ). A millisecond added to a hot path can
break a budget no functional test checks. And an energy window or coincidence policy is a physics
decision before it is a line of code.

The 90 days fall into three phases, a guide rather than a contract:

| Phase | Days | Goal | Done when |
|---|---|---|---|
| Reproduce | 1 to 10 | build, run and reproduce the last release | your numbers match the release record |
| Map | 10 to 30 | know where the risk and the change are | you can say, for any file, which item and class it is, and why it changes |
| Own | 30 to 90 | change, release, answer for an item | you have taken a change and a problem report through the whole process |

## Days 1 to 10: build it, run it, reproduce one release

First make the system do on your machine what it did for the last release. Until then you cannot
tell your change's effect from your setup's.

**Build from a clean checkout.** Follow the written instructions exactly and note every gap: an
environment variable in someone's profile, a package installed once and forgotten. MiniDAQ's
handover notes record two traps: a shallow clone fails the change-record check, and the analysis
tests skip without the lock file's packages. Fixing the instructions is a safe first commit.

**Run the tests, all of them.** Every configuration CI runs, and the system tests. Note which are
skipped, and why: a test skipped on your machine is a test you are not running.

**Run the chain end to end.** Watch data pass through the system. Chapter 33's `tools/e2e.py` does
it for MiniDAQ in a minute. Without such a tool, replay data by hand, look at every file written,
and compare the counts; where the counts go teaches more than the architecture diagram.

**Reproduce the last release's evidence.** Run what the release record says was run and compare. For
MiniDAQ that is `tools/release_checks.sh` in five parts and `tools/acceptance.py` (Chapter 33). You
must be able to explain any difference. If you cannot reproduce the release, nobody can: that is a
finding for the team, not your failure.

To explain a difference, separate the machine from the code: run the last release and the current
commit side by side on one machine, twice, alternating. If both are equally far from the record,
the machine moved; if they differ from each other, the code did. MiniDAQ's releases 0.8.0 and 0.9.0
needed a deviation because 0.7.0's programs failed the same way that day, so CR-0025 made the
side-by-side comparison the gate (Chapter 33). The method costs an afternoon and turns "it is slower
on my machine" into a statement someone can act on.

## Reading the documents in an order that pays

Read a regulated project's documents in the order of the questions you will be asked first:

| Order | Document | The question it answers |
|---|---|---|
| 1 | Intended use | What is the product for, and what must it never do? |
| 2 | Architecture and software items | What are the parts, which safety class is each, and why? |
| 3 | Risk file (hazards and controls) | What can go wrong, and which code and tests control it? |
| 4 | Requirements of the items you will touch | What must the code do, and how is each verified? |
| 5 | Open problem reports | What is known to be wrong, and what was decided about it? |
| 6 | SOUP list | Which third-party code is in the product, at which version, with which anomalies? |
| 7 | The last release record and the CHANGELOG | What was verified, and what changed recently? |
| 8 | The decision records (ADRs) | Why is the system built this way, and what was rejected? |

An item's safety class decides how much rigor a change needs, so learn the classes early. The open
problem reports are the team's memory of what is fragile. MiniDAQ left several open deliberately:
MDQ-PR-006, a port fault noticed up to 20 ms late; MDQ-PR-007, the sorter holding its last 104 ns
of singles, closed in release 1.3.0; MDQ-PR-009, simulation code in the shipped server, closed in
2.0. Someone who "fixes" one in passing reopens a decision. The decision records come last: they
pay most once you can ask why something is as it is, usually in week two.

Figure [](#fig-ch34-reading) is the same order as a reading path.

```{.figure #fig-ch34-reading src="book/figures/tikz/ch34/reading.tex" caption="The order to read a regulated project's documents, each with the question it answers." alt="Eight boxes in two rows of four, numbered: intended use, architecture with items and classes, risk file, requirements; then open problem reports, SOUP list, release record and CHANGELOG, ADRs. Under each a question, such as what can go wrong for the risk file and why is it built this way for the ADRs." width="80%"}
```

## A survey of the codebase

The documents say what should happen; the history says what does. "Which class B item changes most
and has open problem reports?" needs both. MiniDAQ's records are machine-readable, so a tool joins
them: `tools/survey.py` (TL-43, SRS-SVY-001 to SRS-SVY-003). First it needs each file's software
item:

```{.python include="tools/survey.py" snippet="owners"}
```

The rule is `tools/check_items.py`'s since Chapter 14, "the longest prefix wins"; a survey with its
own mapping would disagree with the classification. The second input is the history per file:

```{.python include="tools/survey.py" snippet="churn"}
```

`git log --numstat` gives the lines added and deleted per file, newest first. Binary files show `-`,
and a rename shows as `src/{old => new}/a.cpp`; the file should count under its current name,
including its commits under old names. The first version missed the second half (MDQ-PR-083, found
by Exercise 34.4). Reading newest first, a map from old names to the current one is enough. The
survey then joins the two sources:

```{.python include="tools/survey.py" snippet="survey"}
```

For every item it reports the class, hazards, code lines, changes, requirements and problem reports.
Then the **hotspots**: files with the highest product of commits and code lines (A. Tornhill's
idea). A large file that changes often is where misunderstandings and defects gather, and where a
newcomer should read first.

On MiniDAQ at tag `ch34` (`measurements/ch34/survey.md`), the class B items with open problem
reports came first: the acquisition service, the simulator (class B until release 2.0, CR-0029) and
the sorter. The top hotspot is `acquisition_service.cpp`, 500 code lines changed by 13 commits.
Second is `minidaq_sim.cpp`, a tool that grew a feature in almost every Part.

### What the survey found in the map

The survey also checks the code map, and its first run found two things no other check had reported:

- **Two prefixes that claimed no file.** `metrics` and `processing` claimed paths for source files
  never created, since both components are header-only. CR-0021 removed them.
- **Two files owned through a longer prefix.** `hardware_config.hpp` and `.cpp` sit in the `config`
  item's directories but belong to `hw`. A reviewer of a change to `src/config/` would assume the
  wrong item's rigor, so the survey lists such files.

The survey decides nothing; it lists where to read first. Code lines are a rough measure, a
reformatting commit counts like a fix, and MiniDAQ's short history reflects the order the chapters
were written. On years of history the same view sharpens.

Figure [](#fig-ch34-treemap) draws the item table as one picture.

```{.figure #fig-ch34-treemap src="book/figures/plots/ch34/treemap.py" caption="The codebase survey as a treemap: each software item's area is its code lines, its color the commits that changed it since 2026-10-01. Where to read first, not where the bugs are." alt="A treemap of 22 software items. The largest areas are hw with 1,303 lines and 34 commits, tools with 1,108 lines, sim with 947 lines, format, service with 873 lines and 38 commits, update and pipeline. Service, hw and sim are the darkest. Small items such as audit, metrics, merger, platform and server are pale rectangles in a corner." width="100%" inputs="measurements/ch34/survey.json"}
```

## Files that change together

Two files that always change in the same commits have a dependency, whether or not the code shows
one. Exercise 34.1 computes this **change coupling** from `git log --name-only`: for every pair, the
shared commits and the share of the less-changed file's commits.

On MiniDAQ (`measurements/ch34/coupling.txt`) the strongest pairs are the expected ones: the two
CMake files (20 commits together), a header and its source, a source and its test. The interesting
pairs cross items. All five commits that changed `acquisition_config.hpp` also changed
`acquisition_service.cpp` (the exercise counts four, because the fifth touched 30 files and exceeds
its size limit). The architecture description does not show that dependency.

A commit touching many files makes every pair look coupled, so the exercise leaves out large
commits. Coupling can also come from habits or process rules, such as a CHANGELOG. Read the commits
before you draw an arrow in the architecture.

Figure [](#fig-ch34-coupling) shows the twenty pairs as a matrix.

```{.figure #fig-ch34-coupling src="book/figures/plots/ch34/coupling.py" caption="Files that change together: the twenty most coupled pairs of MiniDAQ's history, with the number of shared commits in each cell and the coupling as its color." alt="A symmetric grid of 17 files with labelled rows and columns. The darkest cell joins the two CMakeLists files with 20 shared commits. Other marked cells join headers with their sources, sources with their tests, and the configuration's header and source with acquisition_service.cpp, four shared commits each." width="60%" inputs="measurements/ch34/coupling.txt"}
```

## Before the first change: characterization tests

In the day in the life, the code's behavior was a contract with unlisted programs. The defense is
M. Feathers' technique for legacy code: before changing what the code does, run it and write down
what it does as tests. A **characterization test** pins today's behavior, so any change of behavior,
mistake or improvement, fails a test and becomes a decision instead of an accident.

Exercise 34.3 practices it on a live-time corrected count rate like the day in the life's. Seven
changes are seeded into it: five mistakes and two well-meant fixes (a dead block reported as an
error, the rate rounded instead of truncated). Your tests pass only when all seven fail them,
because to the programs reading the value, an undecided fix is as much a change as a mistake.

Three habits are worth keeping:

- **Find the boundaries in the code.** At every comparison, test both sides; at every integer
  division, find an input where truncation and rounding differ.
- **Name each test after the behavior it pins.** `ABlockDeadTheWholeIntervalShowsZeroNotAnError`
  tells the next person what they are about to change; `Case7` does not.
- **Pin a behavior that looks wrong, and report it.** The requirement's owner decides after an
  impact analysis; a fix in passing skips that.

For a whole program the same idea is a golden test (Chapter 19); for a chain, a reference
(Chapter 33). Exercise 34.3 is mutation testing (Chapter 18) where you write the tests and the
mutants are given.

Figure [](#fig-ch34-characterize) puts the technique in order.

```{.figure #fig-ch34-characterize src="book/figures/tikz/ch34/characterize.tex" caption="Characterization tests around a change. Pinning today's behavior first turns any change of behavior, a mistake or an undecided fix, into a failing test and a decision." alt="A flow: run the code at its boundaries, tests that pin today's behavior, make the change. Then either all pass, no behavior changed, or one fails, a mistake or a fix nobody decided, which leads to a problem report saying why it looks wrong and what depends on it. A note says a behavior that looks wrong is pinned too." width="95%"}
```

::: box-mistakes
- **Proposing a rewrite in the first month.** The code you do not yet understand encodes decisions
  you have not yet read. Earn the map first.
- **Keeping your questions to yourself.** A question asked in week one costs a minute; the same
  misunderstanding found in review costs a change.
:::

## The first change

The first change should be real, small, and taken through the whole process: real, because a
practice change triggers no reviews or records; small, because the point is the process. A problem
report with a known cause, a missing test, or a fix to the build instructions are typical.

Take it through every step, even those that seem excessive. In MiniDAQ that is the change control
checklist (items 1 to 7 since Chapter 45, named in every commit message): the change request and its
impact, the code and its tagged tests, the documents, the review and checks, and the CHANGELOG. At
each step, write down what you did not know and whom you asked: that list is the onboarding document
the team does not have.

When the change touches anything timed, run the relevant benchmark before and after on one machine
(in MiniDAQ, SRS-PERF-020 to SRS-PERF-022). It costs minutes and is the only answer to the reviewer
who asks.

## Days 30 to 90: from reader to owner

Owning an item means you can answer for it: what it does and why, how it is verified, what is
known to be wrong, and what a change would affect. Three pieces of work get you there.

**Own one item.** Pick, with the team, an item of moderate size and class. Read all its
requirements, tests, problem reports and history, run its measurements, and write what you would
tell a newcomer in ten minutes. Propose the paragraphs the architecture lacks and the tests that are
missing.

**Take a problem report end to end**, through reproduction, root cause, fix, verification and, if
systemic, a corrective action (Chapter 16's CAPA process). The "escape" field, why no test caught the defect, is where the
process improves.

**Run a release, or part of one.** A release exercises every record the project keeps, and shows
which are kept with care and which by habit.

Figure [](#fig-ch34-timeline) puts the three months on one line.

```{.figure #fig-ch34-timeline src="book/figures/tikz/ch34/timeline.tex" caption="The first 90 days as this chapter lays them out: reproduce before changing, read in the order of the questions, map the code and pin its behavior, then own one item, one problem report and one release." alt="A time line from day 1 to day 90. Above it: build, run and reproduce a release by day 10; read the documents in order and survey the code by day 30; own one item; take a problem report end to end; run a release. Below it: characterization tests and the first change. A note says the goal is to become someone who can answer for an item." width="95%"}
```

Throughout, keep asking. The book's questions for your team, grouped by area:

| Area | Ask |
|---|---|
| Product and use | What is the intended use? Which failure would harm a patient or an operator? Which data can never be acquired again? |
| Architecture | Which items are in which class, and why? Which items share a process without segregation? Where is the map of the code unclear? |
| Data path | Where can data be lost or altered? Which counters show it? Is there a chain test? |
| Timing | What are the real-time budgets, and which test or measurement checks each? |
| Hardware | Which firmware versions are supported? Which test benches exist, and who books them? |
| Verification | What does each test level cover? Which tests are skipped where, and why? |
| Release | Who accepts a release, against what? Can the last release be reproduced? |
| Problems | Which problem reports are open, and why were they left open? How does a field problem reach the team? |
| Changes | What does change control require for each class? Who reviews what? |
| SOUP and security | Which third-party code is in the product? Who watches its vulnerabilities? What is in the threat model? |
| People | Who decides the physics (energy windows, policies, limits)? Who knows the history of each item? |

Recording which have no answer is as useful as the answers.

**Write the handover you would have wanted.** At day 90, write the document that would have made
your first month a week. MiniDAQ's `HANDOFF.md`, kept current with every chapter, is one example; its
most useful sections are the rules that bit and the exact commands.

## Working with the hardware and the physicists

Two groups decide things the code implements: those who build the detectors and electronics, and
those who use the data.

With the hardware team, learn the interface first: the readout format, the link's error behavior,
the firmware versions in the field. A boundary defect is found only when both sides look at the same
data (Chapters 9, 22 and 24). Ask for bench time early: a simulator teaches the software, a bench
teaches the system.

With the physicists, learn what the numbers mean. An energy window or a dead-time model was chosen
for a reason that lives in a notebook or a design review. When a value looks arbitrary, ask before
changing it, and record the answer next to the value. Chapter 50 covers how to talk to each group.

## What this leaves out

This chapter is about the codebase, not the job: the working relationships are in Chapters 50 and
51, and M. Watkins' book covers the first 90 days in any role. On a larger codebase the method
scales and the numbers do not.

::: box-regulated
- **Competence and training.** ISO 13485 expects the competence of personnel who affect product
  quality to be determined, and training to be provided and recorded (clause 6.2; how your company
  records it is an assumption: confirm with team). The first 90 days are part of that: record what
  was learned and how competence was confirmed, for instance by the first change and problem report
  taken through the process.
- **Maintenance.** IEC 62304's maintenance process expects modifications to be analyzed for their
  effect on the existing software, the risk controls and the documents before they are made (IEC
  62304 clauses 6 and 9). The survey, the coupling and the characterization tests are ways to do
  that analysis honestly when you do not yet know the code.
- **Behavior is a contract.** A change of observable behavior, even a fix, goes through change
  control with an impact analysis on everything that reads the output; a characterization test
  makes the change visible.
- **The item map is part of the classification.** A file without an item, or with an unclear one,
  has no defined rigor; `check_items.py` and the survey keep the map honest.
- **Records.** CR-0021 (the survey and the two prefixes removed from the map), ADR 0029, TL-43, SRS
  version 23 (SRS-SVY-001 to SRS-SVY-003), the threat model version 9 (reviewed: no new element of
  the running system).
:::

::: box-askteam
1. Is there a written way to build and run the system from a clean checkout? When did someone new
   last follow it, and what was missing?
2. Can the last release's evidence be reproduced on a developer's machine? Who last tried?
3. Which items change most, and which have open problem reports? Does anyone track that?
4. Which files change together across items, and does the architecture say why?
5. Which behaviors of the code look wrong but are relied on by other programs? Where is that
   written?
6. What would be a good first change: small, real, and taken through the whole process?
7. Which item could I own by the end of the third month, and who owns it now?
8. Who decides the physics values in the code, and where are their reasons recorded?
:::

## Exercises {.unnumbered}

**Exercise 34.1 (E): Files that change together.** *Goal:* from `git log --name-only`, list the
pairs of files changed in the same commits, with the number of shared commits and the share of the
less often changed file's commits. *Time:* 60 minutes. The starter, the acceptance tests and the
hints are in `exercises/ch34/e1_change_coupling/`.

**Exercise 34.2 (M): Who owns this file?** *Goal:* give every file its software item by the longest
matching prefix, and report what the item map gets wrong. *Time:* 2 hours. The starter, the
acceptance tests and the hints are in `exercises/ch34/e2_item_map/`.

**Exercise 34.3 (M): Pin down what legacy code does.** *Goal:* write characterization tests of a
legacy count-rate function strong enough that each of seven changes, mistakes and well-meant fixes
alike, fails them. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch34/e3_characterize/`.

**Exercise 34.4 (M): Hotspots, and what a threshold leaves out.** *Goal:* rank files by commits
times code lines without the commits that touch everything, following each file through its renames,
within a window. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch34/e4_hotspots/`.

## MiniDAQ milestone: a map for the next maintainer {.unnumbered}

::: box-milestone
**Goal.** A new maintainer of MiniDAQ can see in a second which items matter most, which change,
which have open problems and where the map of the code is unclear; the map has no prefix that
claims nothing. **Start:** tag `ch33`. **End:** tag `ch34`.
:::

1. Write change request CR-0021 and ADR 0029; add SRS-SVY-001 to SRS-SVY-003 (SRS version 23) and
   TL-43 to the tool list; review the threat model (version 9).
2. Add `tools/survey.py`, its tests and the test `tools.survey`.
3. Run the survey on the repository; remove the two prefixes that claim no file from the item map;
   keep the survey and the change coupling in `measurements/ch34/`.
4. Add Exercises 34.1 to 34.4.
5. Bring `HANDOFF.md` up to date as the handover the next maintainer needs.

**Definition of done.** `ci/run_all.sh` is green on all six presets; `tools.survey`,
`docs.trace`, `docs.baseline` (the three new requirements named by CR-0021) and `check_items.py`
pass; the survey reports no unowned file, no ambiguous owner and no dead prefix; every starter of
the chapter fails. Tag `ch34`.

## Summary {.unnumbered}

- Reproduce the last release before changing anything; run old and new side by side to separate
  the machine from the code.
- Read the documents in the order of the questions, classes and open problem reports early.
- Hotspots and change coupling from the history show where to read first.
- Characterization tests pin what legacy code does, so a change of behavior becomes a decision.
- Own one item, one problem report and one release, then write the handover you wanted.

## Further reading {.unnumbered}

- M. Feathers, *Working Effectively with Legacy Code*, Prentice Hall, 2004: characterization tests,
  seams, and changing code you do not understand.
- A. Tornhill, *Your Code as a Crime Scene*, Pragmatic Bookshelf (2nd edition 2024), and *Software
  Design X-Rays*, Pragmatic Bookshelf, 2018: hotspots and change coupling from version control.
- D. Spinellis, *Code Reading: The Open Source Perspective*, Addison-Wesley, 2003, on reading large
  codebases systematically.
- M. Watkins, *The First 90 Days*, updated edition, Harvard Business Review Press, 2013, on the
  transition into a new role.

