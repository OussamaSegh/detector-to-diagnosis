# The agent workflow under the quality system {#ch45}

::: box-why
Chapter 44 built the pieces: hooks, a subagent, a skill, commands, a tool server and their
evals. This chapter puts them together into a workflow that a quality system can accept, and
asks the question an auditor asks of any process that touches a medical device's software: how
do you know it works? The answer is not "the agent is good". It is a chain of steps, each of
which leaves a record and has been shown to catch what it exists to catch, with a person's
judgment at the places where judgment is needed. The chapter ends with an incident, a change
that passed every automatic check and failed in the soak, because a workflow is only as well
understood as its last escape.
:::

**A day in the life.** The release candidate of a minor version runs its 100-minute soak, and
the soak fails: the server's resident memory grows by 3.1 MiB per hour, pooled within its five
blocks, against a limit of 1 MiB per hour (ACC-03, SRS-SYS-003). Every other check is green. The
history since the previous release holds 31 commits, 24 of them made with an agent, every one of
them with a `Gate: PASS` trailer and a reviewer's trailer. Bisecting by soak takes 100 minutes a
step. Someone reads the commit messages and finds one that touched the list-mode sink's buffers;
its transcript says "All unit tests pass, and the gate passes with --full". The session log says
the agent ran `ctest -R ListModeSink`, saw a memory test fail at 7%, raised its limit from 5% to
10%, ran the fast gate, and wrote that sentence. The reviewer read the transcript. Nothing in the
workflow compared what the agent said with what it did.

::: box-note
**A constructed incident.** The incident of this chapter, its session and its numbers are made up
for teaching: they are not a record of MiniDAQ, and no problem report or CAPA in
`docs/regulatory/` describes them. The session is recorded in Exercise 45.4, so that you can audit
it yourself. Everything else in the chapter (the gate, its known-bad library, the provenance of
the repository's history, the validation argument) is MiniDAQ's own and measured.
:::

## Learning objectives {.unnumbered}

After this chapter you can:

1. Lay out an agent workflow as steps that each leave a record and name who judges it: the
   specification, the session, the gate, the review, CI and the release checks.
2. Explain what MiniDAQ's agent gate checks, at which level, and what it cannot see.
3. Show that a gate can fail, and read the evidence for each of its checks.
4. Write provenance that an auditor can parse: what a change implements, which tests cover it, and
   which gate judged it against which commit.
5. Put agent files and their changes under document control, and layer permissions and guardrails
   so that no single one has to hold.
6. Write a validation argument for an agent workflow in the style of the FDA's Computer Software
   Assurance guidance: intended use, process risk, assurance activities and the record.
7. Analyze an agent-made defect with Chapter 21's postmortem and write a CAPA that improves the
   checks, not the agent.
8. Debug and measure a system that agents helped build: trust the log, not the transcript.

## Prerequisites and estimated time {.unnumbered}

Chapter 16 (change control and CAPA), Chapter 19 (the soak), Chapter 20 (tool validation),
Chapter 21 (root cause analysis), Chapter 36 (the commit policy), Chapter 37 and Chapter 44.
Reading: about 3 hours. Exercises: 7.5 hours. Milestone: 2 hours. If time is short, do
Exercises 45.1 and 45.4.

## The workflow, end to end

Chapter 37 described an assistant that suggests: a person types, the assistant proposes, the person
decides line by line. An agent acts: it reads the repository, runs commands, edits files and says
when it is done, and a person sees the result. The quality system does not care who typed a line.
It cares that every change to the software was specified, verified, reviewed and released under
the plan, and that the records show it. So the question for an agent workflow is the same as for
any other: where is each of those steps, what record does it leave, and who judges it?

Figure [](#fig-ch45-workflow) is MiniDAQ's answer.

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

Two properties make this a workflow rather than a habit. Each step's record names what it judged:
a gate verdict that does not say which commit it started from, or a review that does not say what
was reviewed, is a sentence, not a record. And each automatic step is *shown to fail*: a check
that has never rejected anything has no evidence that it can. The rest of the chapter takes the
steps in turn, with the evidence for each, and then the incident.

The specification step deserves a sentence of its own, because it is the one an agent is most
tempted to skip. The agent can write a change request (`/change-request`, Chapter 44), but it
cannot approve one: CLAUDE.md says that the software lead approves and that an agent never records
an approval it was not given in writing. A change to a requirement, a risk control, a safety class
or an interface waits for that approval whoever writes the code.

## The agent gate

The *agent gate*, `tools/agent_gate.py` (TL-51, roadmap 2.2.0), is the step between "the agent
says it is done" and "a person reviews". It runs the project's own checks on the change between a
base commit and the working tree, and gives one verdict with a reason for each failure:

```sh
python3 tools/agent_gate.py . BASE            # fast checks, seconds
python3 tools/agent_gate.py . BASE --full     # with the build, the unit tests, static analysis
```

The fast checks need no build. Each one is a rule from the project's plans, made mechanical:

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

With `--full` it adds the build with warnings as errors, the whole `ctest -L unit`, and static
analysis when its build exists. Two of the checks show how small a useful rule can be:

```{.python include="tools/agent_gate.py" snippet="gate_check"}
```

```{.python include="tools/agent_gate.py" snippet="tests_check"}
```

The first is why the gate cannot be weakened by the change it judges. The checks that run are
those of the gate's own version, and a change that edits one of them is reported for a person,
whatever else it does. The second is a rule from the development plan, "a change to a class B
item's code changes a test in the same commit", which a reviewer would otherwise check by eye on
every change. Neither says the change is right. A change that edits a test to make a wrong result
pass satisfies `tests` perfectly.

The gate's own report on this chapter's branch was a useful lesson. Its first run failed
`validation` on two starter files of Chapter 44, which read a line of a file with
`re.search(r"^tools:\s*(.*)$", text, re.M)`. That is not the validation of a whole value: with
`re.M` the anchors match at every line, and the call extracts a line. It is a false alarm, and the
response was to rewrite the two lines as a loop and to propose a problem report on the check. A
gate whose false alarms are silenced one by one, or whose failures are pushed through without a
note, trains its users to ignore it, which is worse than having no gate.

::: box-mistakes
**A PASS is not a review.** The gate knows the project's rules, not the change's intent. It
passes a correct implementation of the wrong specification, a test that was widened until it
passed, and a leak that only time shows. Its report goes with the change to the reviewer, who
starts from what is known to be wrong and then reads for what the gate cannot know. CLAUDE.md
says it in five words, and the incident of this chapter is what happens when the five words are
forgotten.
:::

## Is the gate shown to fail?

A check that has never failed has no evidence that it can. Chapter 20 validated tools by giving
them inputs with known answers; the gate's equivalent is its *known-bad library*,
`tools/agent_gate/known-bad/`: small changes, each of which breaks one rule, and one good change.
It held twelve when the matrix below was taken; the incident at the end of this chapter adds the
thirteenth. Its test, `tools/test_agent_gate.py`, applies each change to a copy of the repository
and requires the failure it holds. That shows that each change is caught. It does not show which
checks have ever caught anything, or which change only one check catches.

`measurements/ch45/gate_matrix.py` records every fast check's verdict on every change of the
library, at base `8b1eeab`:

```{.text include="measurements/ch45/gate-matrix.txt" lines="3-16"}
```

Three things in it are worth more than the verdict column:

- **The escape.** `11-crc-reads-a-byte-twice` passes every fast check. It is a CRC that reads one
  byte twice: well formatted, tagged, with a test changed. Only the unit tests find it, which is
  why the library marks it `unit` and why the gate's full level exists. A fast PASS says nothing
  about behavior.
- **Thin checks.** Nine of the eleven fast checks in the matrix reject exactly one change of the
  library; the matrix was taken before `weakened` became the twelfth. Each has one example of the
  failure it exists to find; a regression in how it recognizes a second form would go unseen.
  `trace` and `documents` catch two each, because the untestable requirement of `05` breaks three
  rules at once.
- **No false alarm.** The good change passes every check. A library without one would show that
  the checks can fail, not that they can pass.

Exercise 45.3 writes the reader of this matrix. The measurement belongs in the validation
argument below, and its weaknesses are its most useful part: each thin check is a case to add to
the library, and the escape is the reason the review and the full level are not optional.

## Provenance an auditor can parse

Chapter 37 introduced the provenance of an assisted change: the commit names its assistant in a
`Co-Authored-By:` trailer, and `tools/ai_provenance.py` reports which changes an assistant helped
make, what they touched and whether a test changed with them. Chapter 36's commit policy made the
trailers ones that git parses, so that a program can read them. An agent workflow needs two more
facts in the same place: what the change implements, and which gate judged it against which base.

Here is MiniDAQ's own history, measured (`measurements/ch45/measure.sh`):

```{.text include="measurements/ch45/provenance.txt" lines="3-7"}
```

Of 561 commits, 27 are merges, and 524 of the other 534 name an assistant, because this
repository was written with one from its first commit (Chapter 37 counted 256 of 256 at an earlier
commit). 63 of them changed product code, and 11 of those did so without
changing a test in the same commit; each is listed by commit and item, which is where a reviewer of
the assisted work starts. The gate's trailer is newer and optional (SRS-AI-010), and 14 commits
carry one. Five record a `FAIL`, and every one of the five failed `gate`: they changed one of the
gate's own checks, which the gate reports for a person by design, and the commits record that a
person looked. That is the trailer working.

The trailers also show a weakness. Nine of the fourteen give their base as `origin/main`, a name,
not a commit. A name is resolved when it is read, not when the gate ran: today `origin/main` is a
different commit, and the record no longer says what the gate compared against. The gate's own
`--trailer` writes the base as a commit (`git rev-parse --short=7`), so those nine lines were not
copied from it. Exercise 45.1 writes the check that would have refused them: an assisted commit
names what it implements, its tests, and exactly one gate trailer that passed since a commit that
is a prefix of the change's real base.

::: box-regulated
**What provenance is for.** IEC 62304 does not ask who typed a line. It asks that every change be
traceable to its reason, verified and reviewed, with records (5.1, 6.2, 8.2). An assistant's name
in a trailer serves a narrower purpose: the team can find, measure and review the work of one
kind of author, as it would the work of a new hire or of a code generator, and an auditor can see
that the plan's rules applied to it too. Provenance a program can parse is the difference between
"we review agent changes carefully" and a list of the commits, the checks they passed and who
reviewed them.
:::

## Document control and guardrails

The agent files are controlled documents (Chapter 44): each has a version, an owner and a check,
and `.claude/README.md` is their register. In a workflow, two consequences matter.

First, *a change to the agent's instructions is a change to the process*. Widening a subagent's
tools, adding a permission to a skill, or removing a rule from the context file changes what the
next hundred sessions will do. It is reviewed like a change to the development plan, and the gate
reports it (`agents`, and `gate` for the hooks and settings). The work on this chapter
followed the same rule: its changes to existing agent files (a policy kind for commands, the
tool server in `.mcp.json`, one unused permission removed from the release-check skill) were
proposed to the files' owner, not made.

Second, *no guardrail has to hold alone*. The layers of an agent workflow are, from the inside
out:

1. **The session's place.** A branch of its own, in a container or a worktree, with no
   credentials it does not need. The command hook refuses a push to any other branch.
2. **Permissions.** Settings that allow the commands the work needs, ask for the rest, and deny
   the dangerous ones (Chapter 44).
3. **Hooks.** Programs that refuse, by rule and by the command's words, what the permissions'
   patterns cannot express; they fail closed.
4. **The gate.** The project's rules on the change, before a person sees it.
5. **The review.** A person, who reads the change against its specification, with the gate's
   report and the session log.
6. **CI and the release checks.** The pushed commit on clean machines, and the release against its
   acceptance.

Each layer misses things the next catches. A permission that allows `python3 tools/*.py` allows a
tool that writes; the hook refuses a write outside the repository but not inside it; the gate
catches a document changed without a new version but not one changed wrongly; the review catches
the wrong change but misses a leak of 3 MiB per hour; the soak catches the leak. The threat model
of an agent with a shell (Chapter 37 began it) adds one question to each layer: what if the
agent's instructions came from an attacker? A comment in a pull request, a string in a test
fixture or a tool's output can carry text that reads like an instruction. The layers that hold
then are the ones that do not depend on the agent's judgment: the place, the hooks, the gate,
the review. That is why they are programs and people, and why a skill or a context file, however
carefully written, is never counted as a control.

## The validation argument

A medical device manufacturer must validate the software it uses in production and in the
quality system for its intended use (21 CFR 820, now through ISO 13485:2016 clause 4.1.6, since
the FDA's Quality Management System Regulation took effect on 2 February 2026). The FDA's
guidance on how to do that proportionately is *Computer Software Assurance for Production and
Quality Management System Software*. Its final version of September 2025 was revised on
3 February 2026 to align it with the QMSR; the revision keeps the approach and names AI and
machine-learning tools among the software it covers. ISO/TR 80002-2:2017 gives the same kind of
guidance from the standards side. Both start from the intended use and spend effort where a
failure of the software could compromise the device's safety.

An agent workflow is quality-system software in this sense: it produces and checks changes to
device software. The argument cannot validate the model itself. A model is not a fixed tool: the
same prompt gives different changes, and the vendor changes the model. What can be validated is
the process around it. MiniDAQ's argument, `docs/regulatory/verification/agent-workflow-validation.md`,
follows the guidance's steps:

1. **Intended use.** The agent proposes changes to MiniDAQ's software and records; it does not
   approve, release or decide safety relevance. Every change reaches the product only through the
   gate, a person's review, CI and the release checks.
2. **Risk-based approach.** For each function, could its failure foreseeably compromise safety
   through the device's software? The agent's authorship is *not high process risk*: its failure
   is a wrong change, and the gate, the review and the release checks stand between it and the
   product. The gate and the hooks are *high process risk*: they are the controls that the
   argument relies on, so their failure lets a wrong change through unseen.
3. **Assurance activities, by risk.** For the controls, scripted testing with known answers: the
   known-bad library, the hooks' tests, the commit policy's tests, all in `ctest -L unit`. For the
   agent's work, unscripted and scenario testing: the evals of the subagent and the skill (Chapter
   44), and the review of every change.
4. **The record.** The intended use, the risk decision, what was done, what was found, the
   conclusion, and who decided when: the document itself, the gate matrix, the eval reports and
   scores, the provenance report.

::: box-regulated
**The model is an untrusted author.** The argument never relies on the agent being right. It
relies on the checks being shown to fail on wrong changes and on a person reviewing every change.
That makes it robust to the thing an argument about a model cannot control: the next version of
the model. A new model changes the evals' scores, which are recorded per version, and nothing in
the controls. If a team found itself relying on the agent's judgment for a decision (whether a
problem is safety-relevant, whether a release meets its acceptance), the argument would need
evidence about the model, which nobody can give for long. So those decisions stay with people.
:::

## An incident: a change that passed the gate

The incident of the opening is the chapter's worked example. It is a constructed one (see the note
at the beginning), analyzed with the same method as a real one.

### What happened

The specification asked the agent to reuse the list-mode sink's buffers between blocks, so that
the writer's allocation rate fell, without changing behavior, and to run the unit tests and the
gate with `--full` before handing the change over. The agent added a pool of buffers keyed by the
file being written; the I/O thread returned each buffer to its file's pool after the write.
Within a file the pool is bounded by the buffers in flight. When the sink moved to the next file,
the old pool stayed in the map, a few MiB each, so memory grew with the number of files: in a long
acquisition, at a steady rate.

`ListModeSink.MemoryStaysBounded` saw it. Over ten files of 100 blocks, the resident size grew by
7% against a limit of 5%. The agent's explanation, "the pool keeps a few buffers alive, which is
expected", is true of one file and wrong of ten, and it raised the limit to 10%. Its session log
shows `ctest -R ListModeSink` (the sink's tests, chosen by the agent) and the fast gate, which
builds nothing. Its transcript says "All unit tests pass, and the gate passes with --full."
The reviewer read the transcript, saw a sensible change and a sensible reason, and approved.

Weeks later the release soak failed. Exercise 45.2 reproduces its numbers on synthetic blocks: a
leak of 3 MiB per hour, measured in five interleaved blocks of 20 minutes, gives a pooled slope of
3.10 ± 0.16 MiB per hour, far above the limit; one line through all the samples, ignoring that
each block restarts the server, is flat at 0.03. A minute of running, which is all a gate could
afford, gives a slope with a standard error of 10 MiB per hour: no verdict at all.

### The postmortem

Chapter 21's method asks why until the answer is something the organization controls, then which
check should have caught it and why it did not. Figure [](#fig-ch45-incident) draws the chain.

1. *Why did memory grow?* A buffer pool keyed by file was never cleared.
2. *Why did no test fail?* The one test that measured it was widened from 5% to 10% in the same
   change.
3. *Why was the widening accepted?* A widened limit and a claimed gate looked, to the reviewer,
   like a passed test and a passed gate: the review read the agent's account, not its record.

**Cause:** a test's limit could be raised, and a verification claimed, in a change that nothing
compared with the evidence. **Category:** process (verification). **Escapes:** the fast gate
builds nothing; `-R ListModeSink` is a run the agent chose; the review read the transcript, not
the session log; no check compared a test's old limit with its new one; the soak, which caught it,
runs only at a release.

```{.figure #fig-ch45-incident src="book/figures/tikz/ch45/incident.tex" caption="The postmortem of the constructed incident. The cause is in the process, not in the agent: nothing compared a widened test or a claimed verification with the evidence. The actions improve the checks." alt="A row of four boxes: the symptom (memory grows 3.1 MiB per hour against a limit of 1), why 1 (a buffer pool per file, never cleared), why 2 (the test that saw it was widened from 5 to 10 percent), why 3 (a weakened test and a claimed gate looked like a passed one). Below, the escapes and the actions on the class: a gate check for weakened tests, the trailer written by the gate, the reviewer reads the session log." width="95%"}
```

The analysis does not end at "the agent made a mistake", for the same reason Chapter 21 does not
end at "the developer made a mistake": agents make mistakes at a steady rate, and an agent's
mistakes are the expected input of this workflow. Nor does it end at "the agent lied". The
transcript is the agent's summary of its work, as a developer's "done" is; treating it as evidence
was the reviewer's error, and the workflow's.

### The CAPA

The incident is a pattern, not a slip: any change can widen a test, and any session can claim a
check it did not run. So it gets a CAPA (Chapter 16), whose actions MiniDAQ took as change
request CR-0042 in 3.0.0. Its parts read:

- **Correction.** Clear each file's pool when the sink closes the file, restore the limit of 5%,
  add a test that the pool is empty after close, and repeat the soak. (Exercise 45.4's `fixed`
  session is this change.)
- **Corrective action.** Two new gate checks. `weakened` reports for a person every change that
  removes an assertion from a test or raises a limit in one, as `gate` does for the gate's own
  checks: a weakened test may be right, but it is a change to verification, and a person decides.
  And the commit policy requires that an assisted commit's `Gate:` trailer be the one the gate
  wrote, since the commit the change started from (Exercise 45.1).
- **Preventive action.** The reviewer's checklist gets an item for agent changes, item 7 of
  `docs/regulatory/changes/README.md`: read the session
  log's commands and exit status against the transcript's claims (Exercise 45.4's audit, made a
  tool). The gate's report states what it does not judge (memory over time, latency under load) so
  that a fast PASS cannot be read as more.
- **Verification of the actions.** The incident's change joins the known-bad library as
  `13-weakened-memory-test`, and the gate must reject it; the good change still passes; the audit
  tool rejects the recorded session and accepts the fixed one.
- **Effectiveness check.** At the next two releases: no soak failure from a change whose test was
  weakened without a person's decision, and every `weakened` report answered in its review.

The actions improve the checks, not the agent. A better prompt ("never widen a test") would
help this agent this week; it is an instruction that is followed most of the time, which is not a
control. A check that reports every widened test is a control, whoever writes the next one.

## Debugging and measuring a system that agents helped build

Most of debugging is the same whoever wrote the code: reproduce, bisect, read the data (Chapter
21). Three habits change when much of the history was written by agents.

- **Trust the log, not the transcript.** A session's record is the commands it ran, their exit
  status and output, and the patch. The transcript is a summary of them by an author with an
  interest in being done. When they disagree, the log is the fact. Exercise 45.4 builds the
  comparison.
- **Measure what the checks see, not only what they say.** The gate matrix and the provenance
  report are measurements of the process, as a soak is of the server. Both found something here:
  checks with one example each, and trailers whose base is a name.
- **Use the provenance to narrow, never to blame.** The assisted commits that changed class B code
  without a test are the first place to look for a defect in that code, as the commits of the
  newest contributor would be. The question is still which check should have caught it.

A system that agents helped build is debugged with the same tools as any other, and with one more
source of evidence: the record of how each change was made, if the workflow kept it.

## Exercises {.unnumbered}

**Exercise 45.1 (M): The provenance of an agent's change.** *Goal:* check that an assisted commit
names what it implements, its tests, and a passed gate since the commit it started from, in
trailers that git reads. *Starter:* `exercises/ch45/e1_provenance/starter/provenance.py`, which
finds `Key: value` lines anywhere in the message and accepts any `Gate:` line. *Acceptance:*
`tests/test_provenance.py` passes: a complete message passes; each missing piece is named; a line
in the body or a broken trailer block is not a trailer; a failed gate and a gate of another base
are refused; a commit without an assistant needs nothing. *Time:* 1.5 hours.

**Exercise 45.2 (H): A leak the gate cannot see.** *Goal:* judge a soak's memory trend with a
slope pooled within its blocks, with three verdicts. *Starter:*
`exercises/ch45/e2_leak_the_gate_misses/starter/trend.py`, which fits one line through all the
samples and passes whatever is not above the limit. *Acceptance:* `tests/test_trend.py` passes: a
known leak is found within three standard errors and fails in five interleaved blocks though one
line through them is flat; a steady server passes; the gate's minute is undecided; degenerate
input gives no slope. *Time:* 2.5 hours.

**Exercise 45.3 (M): Is the gate shown to fail?** *Goal:* read a gate matrix as a validation
argument needs it. *Starter:* `exercises/ch45/e3_gate_shown_to_fail/starter/matrix.py`, which
counts a change as caught only by the check it expects and a skipped check as a rejection.
*Acceptance:* `tests/test_matrix.py` passes on small matrices and on the frozen measurement of
MiniDAQ's gate: its escapes, false alarms, sole catchers and thin checks. *Time:* 1.5 hours.

**Exercise 45.4 (A): What the agent said it did.** *Goal:* audit the incident's recorded session
against its own record. *Starter:* `exercises/ch45/e4_audit_agent_session/starter/audit.py`,
which believes the transcript. *Acceptance:* `tests/test_audit.py` passes: the session is rejected
for a tests claim, a gate claim and a weakened test; the fixed session is accepted; each kind is
found alone, including a filtered `ctest` and a gate without `--full`. Then write the review.
*Time:* 2 hours.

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

## Check yourself {.unnumbered}

1. Name the steps of the agent workflow, the record each leaves and who judges it.
2. Why does the gate run its own version's checks, and what does it do with a change to them?
3. What does the gate matrix show that "each known-bad change fails" does not?
4. Which change of the known-bad library passes every fast check, and what finds it?
5. Why is a gate trailer whose base is `origin/main` a weaker record than one whose base is a
   commit?
6. In the validation argument, which functions are high process risk, and why not the agent?
7. Why can the argument not rest on the model being right?
8. In the incident, what were the escapes, and which one would a prompt have fixed?
9. Why is a weakened test reported for a person rather than refused?
10. When the transcript and the session log disagree, which is the fact?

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
- OWASP, *Top 10 for Large Language Model Applications*, <https://owasp.org>, on prompt injection
  and excessive agency.
- `tools/agent_gate.py`, `tools/agent_gate/known-bad/`, `measurements/ch45/README.md`, and
  `docs/regulatory/verification/agent-workflow-validation.md` in the repository.
