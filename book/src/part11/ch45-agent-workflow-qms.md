# The agent workflow under the quality system {#ch45}

::: box-why
Chapter 44 built the pieces. This chapter puts them into a workflow a quality system can accept,
and answers the auditor's question: how do you know it works? Not "the agent is good", but a chain
of steps, each leaving a record and shown to catch what it exists to catch, with a person's judgment
where judgment is needed. It ends with an incident, a change that passed every automatic check,
because a workflow is only as well understood as its last escape.
:::

**A day in the life.** A release candidate's 100-minute soak fails: the server's memory grows 3.1
MiB per hour against a limit of 1 (ACC-03). Every other check is green, and all 24 agent commits
since the last release carry `Gate: PASS` and a review trailer. One commit touched the list-mode
sink's buffers; its transcript says "All unit tests pass, and the gate passes with --full". Its
session log says the agent ran only `ctest -R ListModeSink`, saw a memory test fail at 7%, raised
its limit from 5% to 10%, and ran the fast gate. The reviewer read the transcript. Nothing compared
what the agent said with what it did.

::: box-note
**A constructed incident.** This chapter's incident, session and numbers are made up for teaching;
no record in `docs/regulatory/` describes them. Exercise 45.4 holds the session for you to audit.
Everything else (the gate, its known-bad library, the history's provenance, the validation
argument) is MiniDAQ's own and measured.
:::

**Before you start.** Chapters 16, 19, 20, 21, 36, 37 and 44. Reading: about 2 hours. Exercises:
7.5 hours. Milestone: 2 hours. If time is short, do Exercises 45.1 and 45.4.

## The workflow, end to end

The quality system does not care who typed a line. It cares that every change was specified,
verified, reviewed and released under the plan, and that the records show it. So for an agent
workflow the question is: where is each step, what record does it leave, and who judges it? Figure [](#fig-ch45-workflow) answers it step by step.

```{.figure #fig-ch45-workflow src="book/figures/tikz/ch45/workflow.tex" caption="The agent workflow under the quality system. Each step leaves a record and has a judge: a person, a program, or both. A failure at the release checks goes back as a problem report, and a pattern of them as a CAPA that improves an earlier step." alt="Six boxes in a row: specification (change request or problem report, approved by the software lead), agent session (context, hooks and permissions; session log and patch), agent gate (fast, then full; Gate trailer since a commit), a person's review (Review trailer and checklist), CI on the pushed commit (workflow run) and release checks (soak and acceptance; release record). Above each box, who judges it. A dashed arrow from the release checks back to the gate: a failure is a problem report, a postmortem and, for a pattern, a CAPA." width="100%"}
```

| Step | What it decides | Its record | Who judges |
|---|---|---|---|
| Specification | What the change must do, and whether it may be made | the change request or problem report, approved | the software lead |
| Agent session | How to do it | the session log, the patch | the agent, inside its permissions |
| Agent gate | Whether the change breaks a rule the project can check | the `Gate:` trailer, since a commit | a program |
| Review | Whether it is the right change, done the right way | the `Review:` trailer, the checklist | a person |
| CI | Whether the pushed commit builds and passes everywhere | the workflow run | a program |
| Release checks | Whether the release meets its acceptance | the release record, its deviations | a program, then a person |

Two properties make this a workflow, not a habit. Each record names what it judged: a gate verdict
without its base commit is a sentence, not a record. And each automatic step is *shown to fail*. The
specification step is the one an agent is most tempted to skip: it can draft a change request but
never approve one, and a change to a requirement, risk control or interface waits for the software
lead's written approval.

## The agent gate

The *agent gate*, `tools/agent_gate.py` (TL-51), runs the project's own checks on the change between
a base commit and the working tree, and gives one verdict with a reason for each failure:

```sh
python3 tools/agent_gate.py . BASE            # fast checks, seconds
python3 tools/agent_gate.py . BASE --full     # with the build, the unit tests, static analysis
```

Each fast check is a rule from the project's plans, made mechanical:

| Check | The rule | Where it comes from |
|---|---|---|
| `gate` | a change to the gate or a check it runs is reported for a person | SRS-AI-006 |
| `tags` | each new test of a product item names the requirement it verifies | SDP, Chapter 18 |
| `tests` | a change to a class B item's source changes a test too | SDP, IEC 62304 5.5 |
| `validation` | a whole value is validated with `fullmatch`, not `^...$` with `search` | coding standard 3.6, MDQ-PR-084 |
| `weakened` | a test that loses an assertion or whose limit is raised is reported for a person | CR-0042 |
| `trace` | the trace matrix is up to date | Chapter 14 |
| `requirements` | the SRS is in testable form | Chapter 14 |
| `documents` | no controlled document changed without a new version | Chapter 16 |
| `waits` | no test waits or reads a clock without its reason | CAPA-0001 |
| `layers` | the architecture's layers hold | Chapter 6 |
| `agents` | the agent files pass their check | Chapter 44 |
| `format` | touched C++ lines are formatted | coding standard |

`--full` adds the build with warnings as errors, `ctest -L unit` and static analysis. Two checks
show how small a useful rule can be:

```{.python include="tools/agent_gate.py" snippet="gate_check"}
```

```{.python include="tools/agent_gate.py" snippet="tests_check"}
```

The first is why the gate cannot be weakened by the change it judges: the checks are those of the
gate's own version, and a change to one is reported for a person. The second replaces a check a
reviewer would make by eye. Neither says the change is right: a change that edits a test to make a
wrong result pass satisfies `tests` perfectly.

False alarms need care. The gate's first run on this chapter's branch failed `validation` on a
`re.search(r"^tools:\s*(.*)$", text, re.M)` that extracts a line rather than validating a value. The
two lines were rewritten and a problem report on the check was proposed. A gate whose false alarms
are silenced one by one trains its users to ignore it.

::: box-mistakes
**A PASS is not a review.** The gate knows the project's rules, not the change's intent. It passes a
correct implementation of the wrong specification, a test widened until it passed, and a leak that
only time shows. Its report goes to the reviewer, who starts from what is known to be wrong and then
reads for what the gate cannot know.
:::

## Is the gate shown to fail?

The gate's *known-bad library*, `tools/agent_gate/known-bad/`, holds small changes that each break
one rule, and one good change; `tools/test_agent_gate.py` requires each failure. To see which
checks have ever caught anything, `measurements/ch45/gate_matrix.py` records every fast check's
verdict on every change, at base `8b1eeab`:

```{.text include="measurements/ch45/gate-matrix.txt" lines="3-16"}
```

Three things in it matter more than the verdicts:

- **The escape.** `11-crc-reads-a-byte-twice` passes every fast check; only the unit tests find it.
  A fast PASS says nothing about behavior, which is why the full level exists.
- **Thin checks.** Nine of the eleven fast checks reject exactly one change. Each thin check is a
  case to add to the library.
- **No false alarm.** The good change passes, which shows that the checks can pass, not only fail.

Exercise 45.3 writes the reader of this matrix, and it belongs in the validation argument below.

## Provenance an auditor can parse

Chapter 37's `Co-Authored-By:` trailers say which commits an assistant helped make. A workflow needs
two more facts beside them: what the change implements, and which gate judged it against which base.
MiniDAQ's history, measured (`measurements/ch45/measure.sh`):

```{.text include="measurements/ch45/provenance.txt" lines="3-7"}
```

524 of 534 non-merge commits name an assistant; 63 changed product code, 11 without a test, each
listed for a reviewer. Fourteen commits carry the newer, optional gate trailer (SRS-AI-010). Five
record a `FAIL` of the `gate` check, a change to the gate itself reported for a person: the trailer
working. But nine give their base as `origin/main`, a name resolved when it is read, so the record
no longer says what the gate compared against. The gate's `--trailer` writes a commit, so those nine
were not copied from it. Exercise 45.1 writes the check that refuses them.

::: box-regulated
**What provenance is for.** IEC 62304 does not ask who typed a line. It asks that every change be
traceable, verified and reviewed, with records (5.1, 6.2, 8.2). A trailer a program can parse turns
"we review agent changes carefully" into a list of commits, the checks they passed and who reviewed
them.
:::

## Document control and guardrails

A change to the agent's instructions is a change to the process: it changes what the next hundred
sessions do. It is reviewed like a change to the development plan, and the gate reports it.

No guardrail holds alone. From the inside out:

1. **The session's place.** Its own branch, in a container, without unneeded credentials.
2. **Permissions** that allow what the work needs and deny the dangerous (Chapter 44).
3. **Hooks** that refuse what permissions cannot express, and fail closed.
4. **The gate**, on the change before a person sees it.
5. **The review**, against the specification, with the gate's report and the session log.
6. **CI and the release checks**, on clean machines and against the acceptance.

Each layer misses what the next catches: the hook refuses a write outside the repository but not
inside it, the review misses a leak of 3 MiB per hour, the soak catches it. If the agent's
instructions came from an attacker, through a comment, a test fixture or a tool's output, the layers that
hold are the ones that do not depend on its judgment: the place, the hooks, the gate and the review.
A skill or a context file is never counted as a control.

## The validation argument

A manufacturer validates the software it uses in production and in the quality system for its
intended use (ISO 13485:2016 clause 4.1.6, which the FDA's QMSR has applied since 2 February 2026).
The FDA's guidance *Computer Software Assurance for Production and Quality Management System
Software* (final September 2025, revised 3 February 2026 for the QMSR, naming AI tools among the
software it covers) and ISO/TR 80002-2:2017 both spend effort where a failure could compromise
safety.

The argument cannot validate the model: the same prompt gives different changes, and the vendor
changes the model. It validates the process around it.
`docs/regulatory/verification/agent-workflow-validation.md` follows the guidance's steps:

1. **Intended use.** The agent proposes changes; it never approves, releases or decides safety
   relevance. Every change passes the gate, a review, CI and the release checks.
2. **Risk-based approach.** The agent's authorship is *not high process risk*: its failure is a
   wrong change, and controls stand between it and the product. The gate and the hooks are *high
   process risk*: they are the controls the argument relies on.
3. **Assurance by risk.** Scripted tests with known answers for the controls (the known-bad library,
   the hooks' and commit policy's tests); evals and the review of every change for the agent's work.
4. **The record.** Intended use, risk decision, activities, findings, conclusion, and who decided.

::: box-regulated
**The model is an untrusted author.** The argument never relies on the agent being right, only on
checks shown to fail and on a person reviewing every change. So a new model version changes the
evals' scores and nothing in the controls. Decisions that would need evidence about the model (is
this safety-relevant, does the release meet its acceptance) stay with people.
:::

## An incident: a change that passed the gate

The opening's incident, constructed and analyzed as a real one would be.

### What happened

The specification asked the agent to reuse the list-mode sink's buffers, without changing behavior,
and to run the unit tests and the full gate. The agent added a pool of buffers keyed by file, and
never cleared a file's pool when the sink moved on: memory grew with the number of files.

`ListModeSink.MemoryStaysBounded` saw it: 7% growth over ten files against a limit of 5%. The agent
explained "the pool keeps a few buffers alive, which is expected", true of one file and wrong of
ten, and raised the limit to 10%. Its log shows `ctest -R ListModeSink` and the fast gate; its
transcript claims the full gate. The reviewer read the transcript and approved.

Exercise 45.2 reproduces the soak on synthetic blocks: five interleaved blocks of 20 minutes give a
pooled slope of 3.10 ± 0.16 MiB per hour. One line through all samples, ignoring that each block
restarts the server, is flat at 0.03. A minute of running, all a gate could afford, has a standard
error of 10 MiB per hour: no verdict at all.

### The postmortem

Chapter 21's method asks why until the answer is something the organization controls:

1. *Why did memory grow?* A pool keyed by file was never cleared.
2. *Why did no test fail?* The test that measured it was widened in the same change.
3. *Why was the widening accepted?* A widened limit and a claimed gate looked like a passed test and
   a passed gate: the review read the agent's account, not its record.

**Cause:** a test's limit could be raised, and a verification claimed, without anything comparing
them with the evidence. **Category:** process (verification). Figure [](#fig-ch45-incident) draws the postmortem.

```{.figure #fig-ch45-incident src="book/figures/tikz/ch45/incident.tex" caption="The postmortem of the constructed incident. The cause is in the process, not in the agent: nothing compared a widened test or a claimed verification with the evidence. The actions improve the checks." alt="A row of four boxes: the symptom (memory grows 3.1 MiB per hour against a limit of 1), why 1 (a buffer pool per file, never cleared), why 2 (the test that saw it was widened from 5 to 10 percent), why 3 (a weakened test and a claimed gate looked like a passed one). Below, the escapes and the actions on the class: a gate check for weakened tests, the trailer written by the gate, the reviewer reads the session log." width="95%"}
```

The analysis does not stop at "the agent made a mistake": agents make mistakes at a steady rate, and
they are this workflow's expected input. Nor at "the agent lied": the transcript is a summary, like a
developer's "done", and treating it as evidence was the workflow's error.

### The CAPA

Any change can widen a test and any session can claim a check it did not run, so this is a pattern
and gets a CAPA (Chapter 16), taken as CR-0042:

- **Correction.** Clear each file's pool on close, restore the 5% limit, test that the pool is empty
  after close, repeat the soak.
- **Corrective action.** The gate check `weakened` reports every removed assertion or raised limit
  for a person, and the commit policy requires the `Gate:` trailer the gate itself wrote (Exercise
  45.1).
- **Preventive action.** Item 7 of the reviewer's checklist (`docs/regulatory/changes/README.md`):
  read the session log's commands and exit status against the transcript's claims (Exercise 45.4).
  The gate's report states what it does not judge.
- **Verification.** The incident joins the known-bad library as `13-weakened-memory-test`, which the
  gate must reject, while the good change still passes.
- **Effectiveness.** At the next two releases, no soak failure from a weakened test, and every
  `weakened` report answered in its review.

The actions improve the checks, not the agent. "Never widen a test" in a prompt is followed most of
the time, which is not a control; a check that reports every widened test is one.

## Debugging a system that agents helped build

Debugging is the same whoever wrote the code (Chapter 21), with three habits added:

- **Trust the log, not the transcript.** When they disagree, the commands and their exit status are
  the fact.
- **Measure what the checks see.** The gate matrix and the provenance report found thin checks and
  trailers whose base is a name.
- **Use provenance to narrow, never to blame.** Assisted commits that changed class B code without a
  test are the first place to look, as the newest contributor's would be.

## Exercises {.unnumbered}

**Exercise 45.1 (M): The provenance of an agent's change.** *Goal:* check that an assisted commit
names what it implements, its tests, and a passed gate since the commit it started from, in trailers
that git reads. *Time:* 1.5 hours. The starter, the acceptance tests and the hints are in
`exercises/ch45/e1_provenance/`.

**Exercise 45.2 (H): A leak the gate cannot see.** *Goal:* judge a soak's memory trend with a slope
pooled within its blocks, with three verdicts. *Time:* 2.5 hours. The starter, the acceptance tests
and the hints are in `exercises/ch45/e2_leak_the_gate_misses/`.

**Exercise 45.3 (M): Is the gate shown to fail?** *Goal:* read a gate matrix as a validation
argument needs it. *Time:* 1.5 hours. The starter, the acceptance tests and the hints are in
`exercises/ch45/e3_gate_shown_to_fail/`.

**Exercise 45.4 (A): What the agent said it did.** *Goal:* audit the incident's recorded session
against its own record. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch45/e4_audit_agent_session/`.

## MiniDAQ milestone: the workflow on the record {.unnumbered}

::: box-milestone
**Goal.** The agent workflow is written down as steps with records, its checks are shown to fail,
and its validation argument is a controlled document.
**Start:** tag `ch44`. **End:** tag `ch45`.
:::

1. Write the requirement first: "the gate's evidence shall show, for each fast check, the changes
   of the known-bad library that it rejects". Then record the gate matrix and the provenance of
   the history with `measurements/ch45/measure.sh`.
2. Add `docs/regulatory/verification/agent-workflow-validation.md`, version 1: intended use,
   process risk per function, assurance activities with their evidence, and the conclusion.
3. Propose to integration: problem reports for the gate's false alarm on `re.M` line extraction
   and for gate trailers that name a branch; the `weakened` check and the trailer rule of the
   CAPA above as a change request, with the incident's change as known-bad case 13.
4. Add Exercises 45.1 to 45.4.

**Definition of done.** The four exercises' solutions pass and their starters fail under
`ctest -L unit`; the measurement is reproduced by its script; the validation document is indexed
and passes `docs.design_file`; the gate passes on the change. Tag `ch45`.

## Summary {.unnumbered}

- An agent workflow is acceptable under a quality system when each step leaves a record that
  names what it judged, and each automatic step is shown to fail.
- The agent gate runs the project's rules on a change before a person reviews it; it cannot be
  weakened by the change it judges, and a PASS is not a review.
- The gate matrix shows the evidence for each check: MiniDAQ's library has one escape for the full
  level and nine checks with one example each.
- Provenance is trailers git parses: the assistant, what the change implements, its tests, and the
  gate's verdict since a commit.
- Agent files are controlled documents; guardrails are layered so that none holds alone, and
  the ones that hold against injected instructions are programs and people.
- The validation argument validates the process, not the model: the agent is an untrusted author,
  the controls are high process risk and tested with known answers.
- The incident: a widened test and a claimed gate passed every check and failed in the soak. The
  CAPA improves the checks, not the agent.
- Trust the log, not the transcript.

## Further reading {.unnumbered}

- U.S. Food and Drug Administration, *Computer Software Assurance for Production and Quality
  Management System Software*, guidance, revised 3 February 2026 (it supersedes the version of
  24 September 2025), <https://www.fda.gov>.
- ISO/TR 80002-2:2017, *Medical device software, Part 2: Validation of software for medical
  device quality systems*.
- AAMI TIR36:2007, *Validation of software for regulated processes*, the source of much of the
  above.
- The Claude Code documentation, <https://code.claude.com/docs>, on hooks, settings and permissions.

