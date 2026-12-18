# The first 90 days: taking over a data acquisition codebase {#ch34}

::: box-why
Most engineers never write a data acquisition system from the first line, as this book did. They
inherit one: some years old, written by people who have partly left, running on hardware already in
hospitals, under a quality system with its own records and habits. The first months decide whether
the newcomer becomes the person who understands the system or the one who breaks it with a small
change. This chapter turns the book's questions for your team into a method: what to do in which
order, what to read first, where the risk and the change are, how to change code you do not yet
understand without changing what it does, and when you can say you own it.
:::

**A day in the life.** An engineer joins the team that maintains a scanner's acquisition software.
In week two they get a "small" ticket: the service display shows a count rate of 0 for a dead
detector block, which looks like a quiet block. They find the function, which returns 0 when the
live time is zero, and change it to return the error code the display already shows as "---". They
add a test, and the review approves the two-line change. A month later the field team reports that
the nightly QC script fails every scanner with a disconnected test block. The script read 0 as "no
counts" with a special case for it, and now reads -1 as a corrupt value. The change was correct by
any reading of the code. Nobody had written down that three other programs relied on the old
behavior. What the engineer lacked was not skill but a map.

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

A data acquisition codebase is more than its source. List what you inherit before day one, because
each part needs a different kind of attention:

- **The product.** The programs on the acquisition computer, the firmware interface, the
  configuration files, the data formats. In MiniDAQ: the server, the control client, the update
  tool, about 130 source files in 22 software items.
- **The evidence.** Requirements, architecture and its safety classification, the risk file, tests
  and their reports, measurements, problem reports, release records. In a regulated product the
  evidence is maintained too: a code change that leaves the evidence behind is incomplete.
- **The environment.** The build, its pinned dependencies (the SOUP list), the CI, the test benches
  with real detector hardware, the release-check machines.
- **The people and the process.** Who decides requirements, acceptance and releases, who reviews,
  who knows the history, how a field problem reaches the team. None of it is in the repository, and
  all of it decides how a change goes.

A data acquisition system adds its own particulars:

- the data cannot be acquired again: a patient run is not repeated because the software lost a
  packet, so silent loss is the hazard the whole design guards against (H-01 in MiniDAQ);
- timing matters: a millisecond added to a hot path can break a real-time budget no functional test
  checks;
- the numbers' meaning belongs to physicists: a count rate, an energy window or a coincidence policy
  is a physics decision before it is a line of code.

The 90 days fall into three phases. The days are a guide, not a contract: a small codebase moves
faster, a large one with unfamiliar hardware slower.

| Phase | Days | Goal | Done when |
|---|---|---|---|
| Reproduce | 1 to 10 | build, run and reproduce the last release | your numbers match the release record |
| Map | 10 to 30 | know where the risk and the change are | you can say, for any file, which item and class it is, and why it changes |
| Own | 30 to 90 | change, release, answer for an item | you have taken a change and a problem report through the whole process |

## Days 1 to 10: build it, run it, reproduce one release

The first goal is modest and decisive: make the system do on your machine what it did for the last
release. Until then you cannot tell whether a later difference comes from your change or your setup.

**Build from a clean checkout.** Follow the written instructions exactly, and note every missing or
wrong step. A project built on the same three machines for years usually has gaps nobody notices: an
environment variable in someone's shell profile, a package installed once and forgotten, a tag that
must be fetched. MiniDAQ's handover notes record two such traps. A fresh clone is shallow, and a
check of the change records fails until the full history is fetched. And the analysis tests skip,
rather than fail, without the lock file's packages. Each missing step is your first useful
contribution, and fixing the instructions is a safe first commit.

**Run the tests, all of them.** Not the fast subset: every configuration CI runs, the system tests,
the exercises if there are any. Note how long each takes, which are skipped, and why. A test skipped
on your machine is a test you are not running.

**Run the chain end to end.** The best introduction to a data acquisition system is to watch data
pass through it. Chapter 33's `tools/e2e.py` does it for MiniDAQ in a minute: decays simulated, sent
over a socket, sorted, written, binned and reconstructed, with every count checked between stages.
If your system has nothing like it, assemble one by hand in the first weeks: generate or replay
data, acquire it, look at every file written, and compare the counts. Where the counts go teaches
more about the structure than the architecture diagram.

**Reproduce the last release's evidence.** Run what the last release record says was run: the
release checks, the benchmarks, the soak. Compare your numbers with the record. For MiniDAQ that is
`tools/release_checks.sh` in five parts and, since Chapter 33, `tools/acceptance.py`, which says
directly whether your evidence would accept the release. A difference need not be a problem (your
machine is not the reference machine), but you must be able to explain it. If you cannot reproduce
the release, nobody can: that is a finding for the team, not your failure.

To explain a difference, separate the machine from the code. Build the last release and the current
commit side by side, and run their benchmarks on one machine, twice, alternating. Compare them with
each other as well as with the recorded baseline. If both are equally far from the record, the
machine moved; if they differ from each other, the code did. MiniDAQ's release 0.8.0 needed exactly
this. Its performance gate and latency limit failed against the recorded figures, and release
0.7.0's measurements, made on the same machine that day, failed the same way (the release record's
deviation). Release 0.9.0 needed the same deviation. A criterion that fails for the machine at every
release tells nobody anything, so change request CR-0025 made the side-by-side comparison the gate
itself and kept the recorded baseline as a trend to explain. The method costs an afternoon and turns
"it is slower on my machine" into a statement someone can act on.

## Reading the documents in an order that pays

A regulated project has more documents than anyone reads in a week. Read them in the order of the
questions you will be asked first, each with a question in mind:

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

Two things make this order pay. An item's safety class decides how much rigor a change needs, so
knowing the classes early tells you where to be careful before you know why. And the open problem
reports are the team's memory of what is fragile. MiniDAQ left several open deliberately, each with
its reason:

- MDQ-PR-006, a port fault noticed up to 20 ms late;
- MDQ-PR-007, the sorter holding its last 104 ns of singles until more data arrives, closed in
  release 1.3.0 by its own change request;
- MDQ-PR-009, simulation code linked into the shipped server, closed in 2.0 by a product build
  without it.

Someone who "fixes" one in passing reopens a decision.

The decision records come last for a reason. They are the most interesting documents and the easiest
to read for pleasure, but they pay most once you know enough to ask why something is as it is,
usually in week two.

Figure [](#fig-ch34-reading) is the same order as a reading path.

```{.figure #fig-ch34-reading src="book/figures/tikz/ch34/reading.tex" caption="The order to read a regulated project's documents, each with the question it answers." alt="Eight boxes in two rows of four, numbered: intended use, architecture with items and classes, risk file, requirements; then open problem reports, SOUP list, release record and CHANGELOG, ADRs. Under each a question, such as what can go wrong for the risk file and why is it built this way for the ADRs." width="80%"}
```

## A survey of the codebase

The documents say what should happen; the history says what does: which files change, how often, and
with which others. A question such as "which class B item changes most and has open problem
reports?" needs both, and a tool can join them when the records are machine-readable. MiniDAQ's are,
so this chapter's code is a survey: `tools/survey.py` (TL-43, SRS-SVY-001 to SRS-SVY-003).

First it needs each file's owner: the software item, and through it the safety class and hazards.

```{.python include="tools/survey.py" snippet="owners"}
```

The rule is not the survey's own. It is the rule `tools/check_items.py` has applied since Chapter
14, "the longest prefix wins"; a survey with its own mapping would disagree with the classification.
The second input is the history per file:

```{.python include="tools/survey.py" snippet="churn"}
```

`git log --numstat` gives, for every commit, newest first, the lines added and deleted per file. A
first version gets two details wrong: renames, and binary files (`-` instead of numbers). Git writes
a rename as `src/{old => new}/a.cpp`. The file should count under its current name, including the
commits made under its old names. The survey's first version did only the first half, and Exercise
34.4 found it (MDQ-PR-083). Reading newest first, a rename comes before the older commits, so a map
from old names to the current one is enough. The survey then joins the two sources:

```{.python include="tools/survey.py" snippet="survey"}
```

For every item it reports the class, the hazards, the files and code lines, and the commits and
lines changed in the window. It adds the requirements, those verified by test and those a test
actually names, and the problem reports, with those still open. Then the **hotspots**: files with
the highest product of commits and code lines. The idea comes from A. Tornhill's work on code as a
record of behavior. A large file that never changes is read once and trusted. A small file that
changes often is cheap to re-read. A large file that changes often is where misunderstandings and
defects gather, and where a newcomer should read first.

On MiniDAQ at tag `ch34` (`measurements/ch34/survey.md`), the class B items with open problem
reports came first: the acquisition service, the simulator (class B until release 2.0 took it out of
the product, CR-0029) and the sorter. The top hotspot is `acquisition_service.cpp`, 500 code lines
changed by 13 commits: every chapter that added a run feature touched its state machine. Second is
`minidaq_sim.cpp`, a tool, not a product item, which grew a feature in almost every Part. Neither
surprises the book's author; both would help someone who did not write it.

### What the survey found in the map

The survey also checks the code map itself, and its first run found three things no other check had
reported:

- **Two prefixes that claimed no file.** The item `metrics` claimed `minidaq/src/metrics/`, and
  `processing` claimed `minidaq/src/processing/count_rates`. Both components are header-only; the
  prefixes were written for source files never created. Harmless, since nothing was misclassified,
  but a map naming nonexistent paths has drifted from the code. CR-0021 removed them.
- **Two files owned through a longer prefix.** `hardware_config.hpp` and `.cpp` sit in the `config`
  item's directories but belong to `hw`, whose prefix names them. Correct by the rule, and invisible
  in a directory listing: a reviewer of a change to `src/config/` would assume the configuration
  item's rigor and reviewers. The survey lists such files so the team can move them or document
  them in the architecture.
- **No requirement verified by test that no test names.** The trace matrix already enforces that,
  and the survey agrees; a disagreement would have meant a bug in one of the two.

The survey decides nothing; it lists where to read first and what to ask. It states its limits. Code
lines are a rough measure of complexity (a long table of constants scores like a long function), and
a reformatting commit counts like a fix. MiniDAQ's history is short, so its commit counts reflect
the order the chapters were written as much as anything. On years of history the same view sharpens.

Figure [](#fig-ch34-treemap) draws the item table as one picture.

```{.figure #fig-ch34-treemap src="book/figures/plots/ch34/treemap.py" caption="The codebase survey as a treemap: each software item's area is its code lines, its color the commits that changed it since 2026-10-01. Where to read first, not where the bugs are." alt="A treemap of 22 software items. The largest areas are hw with 1,303 lines and 34 commits, tools with 1,108 lines, sim with 947 lines, format, service with 873 lines and 38 commits, update and pipeline. Service, hw and sim are the darkest. Small items such as audit, metrics, merger, platform and server are pale rectangles in a corner." width="100%" inputs="measurements/ch34/survey.json"}
```

## Files that change together

The survey looks at files one at a time. The history also shows which files change in the same
commits. Two files that always change together have a dependency, whether or not the code shows one,
and a change to one that leaves the other alone deserves a second look. Exercise 34.1 computes this
**change coupling** from `git log --name-only`: for every pair of files, the commits that changed
both, and the share of the less-changed file's commits that also changed the other.

On MiniDAQ's history (`measurements/ch34/coupling.txt`) the strongest pairs are the expected ones:
the two CMake files (20 commits together, because every new source brings its test), a header and
its source, a source and its test. The interesting pairs cross items. All five commits that changed
`acquisition_config.hpp`, the configuration's interface, also changed `acquisition_service.cpp` (the
exercise counts four, because the fifth touched 30 files and exceeds its size limit). That
dependency is not in the architecture description, and the next configuration change's reviewer
should look for it.

Two cautions keep coupling honest. A commit touching many files (a rename, a reformat, a tree-wide
version bump) makes every pair of its files look coupled, so the exercise leaves out commits above a
size. And coupling can come from people rather than code: a developer who habitually changes two
files together, or a process rule that does (a CHANGELOG, a committed generated file). Read the
commits before you draw an arrow in the architecture.

Figure [](#fig-ch34-coupling) shows the twenty pairs as a matrix.

```{.figure #fig-ch34-coupling src="book/figures/plots/ch34/coupling.py" caption="Files that change together: the twenty most coupled pairs of MiniDAQ's history, with the number of shared commits in each cell and the coupling as its color." alt="A symmetric grid of 17 files with labelled rows and columns. The darkest cell joins the two CMakeLists files with 20 shared commits. Other marked cells join headers with their sources, sources with their tests, and the configuration's header and source with acquisition_service.cpp, four shared commits each." width="60%" inputs="measurements/ch34/coupling.txt"}
```

## Before the first change: characterization tests

In the first weeks you will need to change code you do not fully understand. The day in the life
shows what goes wrong: the code's behavior was a contract with unlisted programs, and the change
broke it. The defense is M. Feathers' technique for legacy code: before changing what the code does,
find out by running it, and write that down as tests. A **characterization test** does not say what
the code should do but what it does today. Any change of behavior, mistake or improvement, then
fails a test and becomes a decision instead of an accident.

Exercise 34.3 practices it on a function like the day in the life's: an older acquisition program's
live-time corrected count rate. It has an error code for a missing interval, another for a corrupt
counter, 0 for a dead block, a clamp of the live time to the interval, a truncating division and a
display limit. Seven changes are seeded into it. Five are mistakes (an error code changed, a clamp
dropped, a limit mistyped, a division done before the scaling). Two are well-meant fixes: a dead
block reported as an error, and the rate rounded instead of truncated. The exercise accepts your
tests only when all seven fail them, because to the programs reading the value, an undecided fix is
as much a change as a mistake.

The technique has three habits worth keeping:

- **Find the boundaries in the code, not in a specification.** At every comparison, one more or one
  less changes the answer; test both sides. At every integer division, truncation and rounding
  differ; find an input that shows it.
- **Name each test after the behavior it pins.** `ABlockDeadTheWholeIntervalShowsZeroNotAnError`
  tells the next person exactly what they are about to change; `Case7` does not.
- **Pin a behavior that looks wrong, and report it.** The test records it, a problem report says why
  it looks wrong and what depends on it, and the requirement's owner decides after an impact
  analysis. Fixing it in passing, inside an unrelated change, skips all three.

For a whole program the same idea is a golden test of its output (Chapter 19); for a whole chain, a
comparison with a reference (Chapter 33). Mutation testing (Chapter 18) checks that your
characterization tests would notice a change: Exercise 34.3 is a mutation exercise where you write
the tests and the mutants are written for you.

Figure [](#fig-ch34-characterize) puts the technique in order.

```{.figure #fig-ch34-characterize src="book/figures/tikz/ch34/characterize.tex" caption="Characterization tests around a change. Pinning today's behavior first turns any change of behavior, a mistake or an undecided fix, into a failing test and a decision." alt="A flow: run the code at its boundaries, tests that pin today's behavior, make the change. Then either all pass, no behavior changed, or one fails, a mistake or a fix nobody decided, which leads to a problem report saying why it looks wrong and what depends on it. A note says a behavior that looks wrong is pinned too." width="95%"}
```

::: box-mistakes
- **Changing before reproducing.** Without the last release reproduced on your machine you cannot
  tell your change's effect from your setup's.
- **Reading every document front to back.** Read in the order of the questions you will be asked;
  the safety classes and the open problem reports first.
- **Trusting the directory layout as the item map.** A file can belong to another item through a
  longer prefix. Ask the map, not the folder.
- **Fixing a quirk in passing.** A behavior that looks wrong may be a contract with programs
  nobody listed. Pin it with a test, report it, and let its owner decide.
- **Reading hotspots as a verdict.** A hotspot is where to read, not where the bugs are. A mass
  reformat or a young history inflates the numbers.
- **Drawing an architecture arrow from coupling alone.** Read the commits; coupling can come from
  habits and process rules.
- **A first change that is too large.** The first change teaches the process; make it small enough
  that the process is the hard part.
:::

## The first change

The first change should be real, small, and taken through the whole process. Real, because a
practice change teaches nothing about the reviews and records a real one triggers. Small, because
the point is the process, and a large change hides it behind the code. Typical first changes are a
problem report with a known cause, a missing test for a requirement, or a fix to the build
instructions found in week one.

Take it through every step the project requires, even those that seem excessive for its size. In
MiniDAQ that is the change control checklist (items 1 to 7 since Chapter 45, named in every commit
message):

- the change request, with its impact on requirements, items and classes, risk, SOUP and
  interfaces;
- the code and its tests with their requirement tags;
- the documents that change with it;
- the review, the trace matrix and the other document checks, and the CHANGELOG.

At each step, write down what you did not know how to do and whom you asked. That list is the
onboarding document the team does not have.

Measure before and after when the change touches anything timed. A data acquisition system has
performance requirements (in MiniDAQ, SRS-PERF-020 to SRS-PERF-022 and their acceptance criteria),
and a functionally correct change can still move a benchmark. The relevant benchmark before and
after, on one machine, costs minutes and is the only answer to the reviewer who asks.

## Days 30 to 90: from reader to owner

Owning an item means you can answer for it: what it does and why, how it is verified, what is known
to be wrong, and what a change would affect. Months two and three turn the map into that knowledge
through three pieces of work.

**Own one item.** With the team, pick one software item of moderate size and class: not the largest
hotspot, not a trivial one. Read all its requirements and tests, run its measurements, and read its
problem reports, closed and open, and its history. Then write what you would tell a newcomer about
it in ten minutes. Where the architecture description says less, propose the missing paragraphs;
where a requirement has no test that really checks it, write one.

**Take a problem report end to end.** Take a report from the field or a test through reproduction,
root cause, fix, verification and, if the cause is systemic, a corrective action (Chapter 16's CAPA
process). The five whys of MiniDAQ's problem reports and their "escape" field (why no test caught
the defect) teach the most: the escape is where the process, not the code, improves.

**Run a release, or part of one.** Release checks, the acceptance report, the release record, the
SOUP review. A release exercises every record the project keeps, and whoever has run one knows which
are kept with care and which by habit.

Figure [](#fig-ch34-timeline) puts the three months on one line.

```{.figure #fig-ch34-timeline src="book/figures/tikz/ch34/timeline.tex" caption="The first 90 days as this chapter lays them out: reproduce before changing, read in the order of the questions, map the code and pin its behavior, then own one item, one problem report and one release." alt="A time line from day 1 to day 90. Above it: build, run and reproduce a release by day 10; read the documents in order and survey the code by day 30; own one item; take a problem report end to end; run a release. Below it: characterization tests and the first change. A note says the goal is to become someone who can answer for an item." width="95%"}
```

Throughout, keep asking. The book's questions for your team become a checklist here, grouped by
area:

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

Not all have answers, and recording which do not is as useful as the answers.

**Write the handover you would have wanted.** At day 90, write the document that would have made
your first month a week: how to build and run, the traps, the reading order, the map of items and
what each is for, the open questions. MiniDAQ's `HANDOFF.md`, kept current with every chapter so any
new contributor (human or not) could continue the work, is one example. Its most useful sections are
the least glamorous: the rules that bit, and the exact commands.

## Working with the hardware and the physicists

A data acquisition codebase sits between two groups a software newcomer meets less often than the
software team: those who build the detectors and electronics, and those who use the data. Both
decide things the code implements.

With the hardware team, learn the interface before the implementation: the readout format and its
versions, the link's error behavior, the firmware versions in the field and on the test bench. A
boundary defect (a misread word, a wrapping counter) is found only when both sides look at the same
data; Chapter 9's timestamp unwrapping, Chapter 22's register maps and Chapter 24's interface
control document are where MiniDAQ met those boundaries. Ask for bench time early: a simulator
teaches the software, a bench teaches the system.

With the physicists, learn what the numbers mean. An energy window, a coincidence window, a
multiples policy, a dead-time model: each was chosen for a reason that lives in a physicist's
notebook or a design review, and appears in the code as a constant or configuration value. When a
value looks arbitrary, ask before changing it, and record the answer next to the value. Acceptance
criteria (Chapter 33) come from the physicists and the system requirements, not the software team.
Chapter 50 covers how to write and talk to each group so they can act on what you say.

## What this leaves out

This chapter is about the codebase, not the job: planning, writing, reviewing, estimating and the
working relationships that make questions welcome are in Chapters 50 and 51, and team organization
in other books (M. Watkins' on the first 90 days in any new role is the classic). A real scanner's
codebase is larger, with more history, people and hardware: the method scales, the numbers do not,
and a rewritten, squashed or mixed history tells the survey less.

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

- You take over a product, its evidence, its environment and its people and process.
- First build, run and reproduce the last release; separate the machine from the code by running
  both releases side by side.
- Read the documents in the order of the questions: intended use, items and classes, risk,
  requirements, open problem reports, SOUP, release record, decision records.
- `tools/survey.py` (TL-43) puts each item's records beside its history and lists the hotspots;
  change coupling shows dependencies the code does not state.
- Characterization tests pin what legacy code does, so a change of behavior becomes a decision.
- The first change is real, small and taken through the whole process.
- Ownership comes from owning one item, taking a problem report end to end and running a release;
  end with the handover you would have wanted.

## Further reading {.unnumbered}

- M. Feathers, *Working Effectively with Legacy Code*, Prentice Hall, 2004: characterization tests,
  seams, and changing code you do not understand.
- A. Tornhill, *Your Code as a Crime Scene*, Pragmatic Bookshelf (2nd edition 2024), and *Software
  Design X-Rays*, Pragmatic Bookshelf, 2018: hotspots and change coupling from version control.
- D. Spinellis, *Code Reading: The Open Source Perspective*, Addison-Wesley, 2003, on reading large
  codebases systematically.
- M. Watkins, *The First 90 Days*, updated edition, Harvard Business Review Press, 2013, on the
  transition into a new role.

