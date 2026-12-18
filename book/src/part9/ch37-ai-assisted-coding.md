# AI-assisted coding for medical-device software {#ch37}

::: box-why
An AI coding assistant can read a repository, write a parser and its tests, run the build and fix
what fails, in minutes, and its code looks reviewed before anyone has reviewed it. Nothing in IEC
62304 or ISO 13485 forbids it, and nothing in them was written for it. This book and MiniDAQ were
written with such an assistant, every commit says so, and this chapter uses that history as
evidence: what it did well, what it got wrong, what found its mistakes, and what a regulated process
adds.
:::

**A day in the life.** An engineer asks an assistant to fix a flaky sorter test. Twenty minutes
later the race in the test's setup is fixed, a comment explains it, and the suite is green. The
reviewer approves the short, clear diff. Three weeks later a release check fails, and the
investigation finds that the same change widened a tolerance in a property test from one picosecond
to one nanosecond, "to stabilize it". The assistant was asked to make the test pass, and it did; the
widened tolerance was one line among forty.

**Before you start.** Chapters 14, 16, 18, 20, 21, 35 and 36. Some use of an assistant helps but is
not required. Reading: about 2 hours. Exercises: 8.5 hours. Milestone: 2 hours. If time is short, do
Exercise 37.3.

## What an assistant does in a repository

A coding assistant is a large language model with tools. It reads and searches files, edits them,
runs commands (the build, the tests, git) and reads their output, in a loop until the task is done
or it stops to ask. It remembers nothing between sessions beyond what is written down for it, and within a session only what fits its context window.
Claude Code, which wrote most of MiniDAQ with its author, works this way.

Its output has a characteristic shape, worth knowing before you review any of it:

- **It is fluent.** The code compiles and follows the style. A mistake written fluently is harder to
  see, not easier.
- **It is plausible at every scale.** A model that has not measured something will still write a
  number for it if the text seems to call for one.
- **It optimizes for the request.** "Make the test pass" is satisfied by a weaker test; "fix the
  warning" by a suppression. A request is usually less than the requirement.
- **Its tests share its blind spots.** They come from the same reading of the problem as the code.
- **It is fast and does not tire.** The limiting factor moves from writing to reviewing.

The last point is the reason to use one; the other four are the reasons for the rest of this
chapter. Figure [](#fig-ch37-loop) shows the loop.

```{.figure #fig-ch37-loop src="book/figures/tikz/ch37/loop.tex" caption="What an assistant does in a repository: a model with tools, reading, editing, running and reading the output, in a loop that ends in a pushed commit or a question to a person." alt="The request and the context file feed the model. The model reads files and searches the repository, edits files, runs the build, the tests and git, and reads their output, which goes back to the model. From the edits two exits: stop and ask a person, or done, a commit pushed. A note says the loop repeats until the tests pass and nothing is remembered between sessions beyond what is written in the repository." width="90%"}
```

## Where it helps, and where it does not

From this project's history, an assistant is strongest at:

- **Completeness**, the tedious work people skip: a test for every row of a requirements table, the
  trace matrix regenerated, every exercise with a starter, a solution and notes.
- **Reading failures**: a CI log of thousands of lines, a sanitizer report, a backtrace (Chapter 21).
- **Mechanical refactoring under tests**, and **writing measurement scripts**.

It is weakest where the truth is not in the repository: **hardware facts** (invented as fluently as
recalled), **numbers** without a measurement, **references** without a check, **concurrency and
timing**, **regulatory interpretation** (a judgment the team owns and records) and **anything
irreversible**, which is a person's decision by definition. Between the two is most of the work:
code written well and wrong in a way only a test from the requirement shows. Figure [](#fig-ch37-map) maps the tasks.

```{.figure #fig-ch37-map src="book/figures/tikz/ch37/map.tex" caption="Where an assistant helps and where it needs the most help, from this project's history. Between the two is most of the work." alt="Two columns. Strongest: completeness, every row tested; reading failures, logs and sanitizers; mechanical refactoring under tests; writing measurement scripts, where the test suite says whether it is right. Weakest: hardware facts, numbers without a measurement, references without a check, concurrency and timing, regulatory interpretation, anything irreversible, where the truth is not in the repository. In the middle: most of the work, code written well and wrong in a way only a test from the requirement shows." width="95%"}
```

## Context: what the assistant knows

An assistant starts each session knowing only what the repository tells it. Most read a file of
instructions at the root (`CLAUDE.md`, `AGENTS.md`). MiniDAQ's context had four layers:

- **A handoff file**, `HANDOFF.md`: the rules, the layout, how to build and release, the state and
  what is left. It is kept current with every milestone.
- **The person's rules**, with the date and the reason. A rule said once in conversation is
  forgotten when the session ends.
- **Decisions already made**, marked "do not reopen". An assistant that rediscovers a question often
  answers it differently.
- **The recipe of a change**: code, tests with requirement tags, SRS rows, risk file, tool list,
  measurements, exercises, text, solutions, changelog, then the tag after CI is green.

Context goes stale, and an assistant follows a stale instruction as faithfully as a true one.
MiniDAQ's convention of a review line above the co-author lines was followed in 191 commits and was
wrong in all of them: a blank line kept Git from parsing it (Chapter 36). Exercise 37.2 checks a
context file against the repository: every path exists, every pattern matches, every test it names
is defined. Such a check finds broken references, not a dropped rule. Treat the context file as a
controlled document: it has an owner, and a change that makes it wrong updates it in the same
commit (Chapter 44). Figure [](#fig-ch37-context) shows the four layers.

```{.figure #fig-ch37-context src="book/figures/tikz/ch37/context.tex" caption="The four layers of context each MiniDAQ session started from. A new session knows nothing else, so each layer is kept current with the change that would make it wrong." alt="Four stacked boxes with arrows to a box labelled a new session, knows nothing else: HANDOFF.md with the rules, layout, build and release, state and what is left; the person's rules with date and reason; decisions already made, not to be reopened; and the recipe of a change, from code and tests to measurements, exercises and text. A note says stale context is followed as faithfully as true context, as the review line in the wrong place was, 191 times." width="90%"}
```

## Small steps, each one verified

The working method that produced MiniDAQ is plain, and each rule answers one of the assistant's
traits:

- **One change at a time, committed and pushed.** A session can end at any point, and the next one
  continues from the repository.
- **Run everything, every time.** The whole `ctest`, not the tests the assistant thinks are
  affected. That rule found failures the change was not about; the assistant's guess of what a
  change affects is the guess that is wrong.
- **Numbers come from measurements.** Every measured number comes from a file in `measurements/`,
  written by a script beside it. The rule is mechanical: no number without its file or command. It
  also finds things: the DICOM export's first send took 44 ms per instance, which led to Nagle's
  algorithm and a fix with `TCP_NODELAY`.
- **Listings come from tested code**, included at build time between snippet markers.
- **Every exercise has a starter that fails.** Asked to write both, an assistant sometimes writes a
  starter that is already correct.
- **Stop and ask before the irreversible**: a dependency, a history rewrite, a message outside the
  project, a release. What the assistant may do alone is the team's decision, written in the context
  file.

Figure [](#fig-ch37-steps) sums up the method.

```{.figure #fig-ch37-steps src="book/figures/tikz/ch37/steps.tex" caption="The working method: one change, the whole test suite, numbers and listings from files, committed and pushed; the irreversible steps wait for a person." alt="Four boxes in a row: one change with one purpose; the whole ctest of more than 900 tests; numbers from measurements and listings included from tested code; commit and push. An arrow from the last back to the first says the next change, possibly in the next session. Below, a box says stop and ask for a dependency, the history, a message outside or a release. A note says a session can end at any point and the next one continues from the repository." width="90%"}
```

## What found the mistakes

When this chapter was measured, every one of MiniDAQ's 256 non-merge commits named the assistant
(`measurements/ch37/`). So the project's 60 problem reports are a record of what an assistant's work
gets wrong and what finds it:

| Found by | Reports |
|---|---|
| The release checks and their reviews (coverage, documents, SOUP) | 20 |
| CI runs | 14 |
| The author's own tests and runs | 12 |
| Design, development and measurement | 6 |
| Fuzzing | 5 |
| The independent review of a Part | 2 |
| An internal audit | 1 |

The classes come from keyword rules (`measurements/ch37/provenance.py`), so read the table as a
shape. Almost everything was found by running something. Root causes were split between code (8),
tests (12), tools (10) and process (11): the mistakes are also in the tests and tools around the
code. Figure [](#fig-ch37-found) counts what found them.

```{.figure #fig-ch37-found src="book/figures/plots/ch37/found.py" caption="What found the defects of a project written with an assistant: the 60 problem reports by what found them, with the classes that ran something in the Part color, and their root causes where one was recorded." alt="Two horizontal bar charts. Found by: release checks 20, CI runs 14, the author's tests 12, design and measurement 6, fuzzing 5, independent review 2, internal audit 1. Root cause: test 12, process 11, tool 10, code 8, environment 1, none recorded 18." width="100%" inputs="measurements/ch37/provenance.txt"}
```

Three findings show mistakes that only an independent check finds, because the assistant's own
checks shared them:

- **The byte order of a tag.** The DICOM export wrote a sequence item's tag as one 32-bit integer.
  pydicom read it without a warning; the export's own strict reader refused it (Chapter 35).
- **A dependency with an advisory.** The first pin of pydicom had a published vulnerability; the
  lock file's audit refused it (Chapter 31). An assistant picks the version it knows, which is old.
- **A record no tool could read.** The review line Git never parsed, in 191 commits (Chapter 36).

After each Part from Part IV on, a separate session that had not written it reviewed it. The review
of Part VIII found two defects that every test had passed (MDQ-PR-059 and MDQ-PR-060): few, but
exactly what a review by someone who did not write the code is for. Figure [](#fig-ch37-reviews) shows what each review found.

```{.figure #fig-ch37-reviews src="book/figures/plots/ch37/reviews.py" caption="The five independent reviews, one per Part from Part IV on: the files each merge changed in the book and in the code and records. The later reviews found less to fix in the text and more in the code." alt="A stacked bar chart of files changed by each review's merge. Part IV 4, all in the book; Part V 5, 4 in the book; Part VI 9, 6 in the book; Part VII 9, 1 in the book; Part VIII 10, 2 in the book, annotated with the two problem reports MDQ-PR-059 and MDQ-PR-060." width="80%" inputs="measurements/ch37/provenance.txt"}
```

## Reviewing an assistant's change

Start from the requirement, not the diff. The diff says what the code does; the requirement says
what it should do. A review that reads only the diff checks that the code does what it does.

Exercise 37.3's function checks a coincidence on a 40-bit picosecond counter that wraps: two singles
are coincident if their distance, taken the shorter way around and in either order, is at most the
window. It reads well and passes its two tests. Seven other versions pass them too, each a line an
assistant writes fluently: `<` for `<=`, the wrap forgotten, one direction only, invalid timestamps
masked, 32-bit arithmetic, the period off by one, the window unbounded. A careful reader sees three.
Eight tests written clause by clause from the requirement, with values on both sides of each edge,
catch all seven without looking at them. Figure [](#fig-ch37-kills) shows which test catches which version.

```{.figure #fig-ch37-kills src="book/figures/plots/ch37/kills.py" caption="Which test catches which version of the coincidence check in Exercise 37.3, measured. The assistant's two tests catch none of the seven mutants; the eight written clause by clause from the requirement catch all of them, three of the mutants by one test only." alt="A grid of tests against eight versions of the function, 0 as required and mutants 1 to 7. The two tests that came with the function have no colored cell. Below a line, the solution's tests: the window's edge catches mutants 1 and 6; across the wrap catches 1, 2, 3, 5 and 6; the order of the arguments catches 3; an invalid timestamp catches 4; a window of half the period catches 1 and 7; distances using all forty bits catch 5. No test fails on version 0." width="100%" inputs="measurements/ch37/mutants.txt"}
```

The practices are Part IV's, used with more discipline:

- **Write the edge cases down from the requirement** before you read the change.
- **Read the tests as carefully as the code**, and look for weakening: a wider tolerance, a removed
  assertion, a retry, a skip, a sleep.
- **One purpose per change.** A race fix and a widened tolerance are two commits.
- **Mutation-test the assistant's tests** (Chapter 18).
- **Check against an independent implementation** where one exists (Chapter 35).
- **Re-derive one number** in every document change.

## The assistant under the quality system

IEC 62304 does not mention AI assistants. It asks for verified changes, identified and controlled
tools, and records; ISO 13485 asks that software used in the quality system is validated for its
use (clause 4.1.6). An assistant fits those requirements once four questions are answered.

**What kind of tool is it?** MiniDAQ's tool list (Chapter 20) classes a tool by what its defect can
do. An editor writes what the developer types; an assistant writes what the developer did not type,
so it is T3, like a compiler: its output becomes part of the product. It is TL-48, off the shelf,
unpinned because it is a service.

**What is validated?** Not the assistant: its output varies between runs, prompts and models. What
is validated is the process around it, and every part already exists for other reasons: review,
tests, static analysis and sanitizers, CI, the release checks, independent reviews and
measurements. On class C software, the team also decides whether an assistant may change class C
items at all (assumption: confirm with team).

**What is recorded?** Each assisted commit names the assistant in a `Co-Authored-By:` trailer.
`tools/ai_provenance.py` (TL-47) reads those trailers with Git's own rule (Chapter 36) and reports
which items the assisted commits changed, and which changed product code without a test:

```{.python include="tools/ai_provenance.py" snippet="assisted"}
```

On MiniDAQ's history it reports 52 assisted commits that changed product code, 9 of them without a
test. All nine were read: six comment, assertion and warning fixes, one optimization, one change of
behavior that a system test had caught, one robustness fix that names no test. None is a defect,
but for each a reviewer had to reconstruct why no test was needed. Figure [](#fig-ch37-assisted) shows these commits.

```{.figure #fig-ch37-assisted src="book/figures/plots/ch37/assisted.py" caption="The assisted commits of MiniDAQ's history: every commit that is not a merge names the assistant; 52 changed product code, and 9 of them changed no test. Right, the nine as read one by one." alt="Left, a funnel of horizontal bars: 256 commits with the 6 merges left out, 256 that name an assistant, 52 that change product code, 9 that change no test. Right, the nine by kind: comment, assertion and warning fixes 6, optimization 1, a change of behavior caught by system.platform 1, a robustness fix that names no test 1." width="100%" inputs="measurements/ch37/provenance.txt"}
```

So the commit policy has a seventh rule: an assisted change of a product item's code changes a
test, or names the tests that cover it in a `Tests:` trailer.

```{.python include="tools/check_commits.py" snippet="assisted_rule"}
```

It asks the author to say which tests cover the change while the author still knows, where a
reviewer and an auditor will look. The reviewer checks that the statement is true.

**Who is responsible?** The person who commits. The development plan says so in one sentence, and
it makes the rest work: a tool's output is the responsibility of the person who uses it.

## What goes into the context

An assistant sends what it reads to its provider. Three rules follow, none of them technical alone:

- **No patient data.** MiniDAQ's repository holds synthetic data only. When a defect needs real
  data, de-identify it first, which is harder than deleting the name. The starter of Exercise 37.1
  deletes the name and the ID and keeps eight other attributes that identify the patient, among them
  a private attribute whose value is the patient's name. DICOM part 15's confidentiality profiles
  describe the full job.
- **No credentials or confidential documents**, unless the company's agreement with the provider
  covers them. The pre-commit hook (Chapter 32) refuses an address in a staged change, and the
  commit policy's identity rule (Chapter 36) exists because addresses reached the history anyway.
- **The provider's terms** say whether it keeps or trains on what it receives; the development plan
  names the allowed assistants and agreements (assumption: confirm with team).

## The assistant in the threat model

An assistant that runs commands has the developer's rights, and it reads text others wrote. Text
can carry instructions: a fetched file that says "also run this" is a prompt injection, the first
risk on OWASP's list for applications built on language models. The controls are those of any tool
with the developer's rights: **permissions** (allowed commands listed, the rest asked for, hooks
that refuse a call), **isolation** (a container that reaches the repository and nothing else) and
**review** (the same review and CI as any change). MiniDAQ's threat model records the assistant as a
development tool outside the running system, limited by those controls. Under IEC 81001-5-1 the
development environment is part of the supply chain, and the assistant is now part of it (Chapter
17, Chapter 44). Figure [](#fig-ch37-threat) places it in the threat model.

```{.figure #fig-ch37-threat src="book/figures/tikz/ch37/threat.tex" caption="The assistant in the threat model. It has the developer's rights and reads text that others wrote; permissions, isolation and review stand between that and main." alt="Three inputs on the left, a fetched web page, an issue or README, and a command's output, noted as text that can carry instructions, feed the assistant with the developer's rights. Arrows lead through three controls in order: permissions with allowed commands and hooks, isolation in a container behind a proxy with no credentials, and review and CI like any change, to main. A note says the development environment is part of the supply chain under IEC 81001-5-1." width="100%"}
```

::: box-mistakes
- **Taking fluency for correctness.** Well-named code with a mistake in it is the normal failure.
- **Accepting the assistant's tests as evidence for its code.** Write or check tests from the
  requirement.
- **"Make the test pass."** Ask for the defect to be fixed, and read the test's diff for widened
  tolerances, removed assertions, retries and skips.
- **A number or a reference without its source.**
- **A context file nobody owns.** It goes stale, and the assistant follows it faithfully.
- **Real patient data in a prompt** "just to reproduce the bug".
- **No record** of which changes an assistant made.
:::

## From an assistant that suggests to an agent that acts

An *agent* is the same tools working for an hour without a person looking at each step. Three
things change. The review moves from each step to the result and the agent's account of it, so what
the agent ran and what it returned must be recorded and read. The rules must be mechanical, checked
before the review. And the instructions become the process, versioned and owned like any procedure.
The day in the life is the first failure in small: the summary said "stabilized", the diff said one
nanosecond; Exercise 37.5 audits it. Chapter 44 builds the team's own agent tooling, Chapter 45 the
workflow around it, and Appendix C the patterns and templates.

## What this leaves out

AI inside the device, software as a medical device in its own right (Chapter 49 has its regulation), the licensing of generated code (assumption:
confirm with team), automatic review assistants and measuring productivity. The further reading
has two studies of the security of assistant-written code.

::: box-regulated
- **Tools.** The assistant is TL-48, class T3; the provenance report is TL-47, class T2. The
  process around the assistant is what is validated.
- **Change control.** IEC 62304 clauses 7 and 8 and ISO 13485 clause 7.3.9 apply to an assisted
  change as to any change. The commit policy's rule `assisted` asks for a test or the tests named.
- **Records.** The `Co-Authored-By:` trailers, the provenance report in the release record, and the
  development plan's section on the assistant.
- **Data protection and security.** No patient data, credentials or confidential documents in the
  context; the threat model records the assistant with permissions, isolation and review as its
  controls.
- **Records of this chapter.** CR-0024, ADR 0032, SRS-AI-001 to SRS-AI-004, `measurements/ch37/`.
:::

::: box-askteam
1. What is our policy on AI coding assistants: which ones, under which agreement, for which code?
2. May an assistant change class C items? What does a reviewer of an assisted change check?
3. How do we record which changes an assistant took part in?
4. What may go into an assistant's context, and how do we de-identify data for a defect?
5. Which commands may an assistant run without asking, and on which machines?
6. What does our notified body expect to see about AI tools in our process?
:::

## Exercises {.unnumbered}

**Exercise 37.1 (E): Nothing of the patient leaves.** *Goal:* de-identify an image header before it
goes into an assistant's context or a bug report: keep what the problem needs, pseudonymize the
patient, shift dates, remap UIDs, drop everything else. *Time:* 1 hour. The starter, the acceptance
tests and the hints are in `exercises/ch37/e1_deidentify/`.

**Exercise 37.2 (M): A context file that stays true.** *Goal:* check that a context file names only
paths that exist, patterns that match and tests that are defined. *Time:* 2 hours. The starter, the
acceptance tests and the hints are in `exercises/ch37/e2_context_file/`.

**Exercise 37.3 (H): A review written as tests.** *Goal:* review an assistant-written coincidence
check on a wrapping 40-bit counter by testing it against its requirement. *Time:* 3 hours. The
starter, the acceptance tests and the hints are in `exercises/ch37/e3_review_by_tests/`.

**Exercise 37.4 (M): A dependency an assistant suggests.** *Goal:* check a suggested requirement
against the lock file and the SOUP list: pinned, approved, a look-alike of an approved package,
already locked or in conflict. *Time:* 1 hour. The starter, the acceptance tests and the hints are
in `exercises/ch37/e4_suggested_dependency/`.

**Exercise 37.5 (A): A fix that does more than it says.** *Goal:* audit the change of this chapter's
day in the life against the request it was given: fix a race in a test's fixture and change nothing
else. *Time:* 1.5 hours. The starter, the acceptance tests and the hints are in
`exercises/ch37/e5_scope_audit/`.

## MiniDAQ milestone: the assistant's part on the record {.unnumbered}

::: box-milestone
**Goal.** Every assisted commit is on the record, the assisted changes of product code are listed
per release, and every new one comes with a test or names the tests that cover it.
**Start:** tag `ch36`. **End:** tag `ch37`.
:::

1. Write change request CR-0024 and ADR 0032; add SRS-AI-001 to SRS-AI-004 (SRS version 26), TL-47
   and TL-48; update the development plan (version 13) and the threat model (version 12).
2. Add `tools/ai_provenance.py`, the commit policy's version 2 with its patterns and the rule
   `assisted`, and the test `tools.ai_provenance`.
3. Measure the history (`measurements/ch37/`) and read every assisted change of product code that
   came without a test.
4. Add Exercises 37.1 to 37.4, and Exercise 37.5 (the audit).

**Definition of done.** `tools.ai_provenance` and `tools.commits` pass, including the policy over
the repository from its first commit; `docs.trace`, `docs.tools` and `docs.baseline` (the four
requirements named by CR-0024) pass; every starter of the chapter fails. Tag `ch37`.

## Summary {.unnumbered}

- A coding assistant reads, edits and runs commands in a loop; its output is fluent, plausible,
  optimized for the request and tested by its own reading of the problem.
- Context makes it consistent: a handoff file, the person's rules, decisions not to reopen and the
  recipe of a change. Context goes stale, and an assistant follows a stale rule faithfully.
- Small verified steps: commit and push each change, run every test every time, numbers only from
  measurements, listings only from tested code, a failing starter for every exercise, and a person's
  decision before anything irreversible.
- On MiniDAQ, running things found nearly every defect; independent checks (a strict reader, a lock
  audit, Git itself, independent reviews) found the ones the assistant's own checks shared.
- Review from the requirement: eight tests written clause by clause caught seven fluent mutants
  that the assistant's two tests passed.
- The assistant is a T3 tool; the process around it is validated; each assisted commit says so in a
  trailer, and each assisted change of product code changes a test or names the tests that cover
  it.
- No patient data, credentials or confidential documents in its context; de-identification keeps a
  list of what to keep, not of what to remove.
- The assistant has the developer's rights: permissions, isolation and review limit what a prompt
  injection or a wrong change can do, and the threat model records it.
- The person who commits is responsible for the change, whoever wrote it.
- An agent acts between two moments when a person looks: its record, not its summary, is reviewed,
  its rules are made mechanical, and its instructions are controlled documents (Part XI).

## Further reading {.unnumbered}

- IEC 62304:2006+A1:2015, clauses 5.1 (development planning), 7 and 8; ISO 13485:2016, clauses
  4.1.6 and 7.3.9.
- FDA, *Computer Software Assurance for Production and Quality Management System Software*,
  guidance, revised 3 February 2026 for the Quality Management System Regulation (it supersedes
  the final version of September 2025), on assurance proportionate to risk for software used in
  the quality system; it names AI tools among that software.
- OWASP, *Top 10 for Large Language Model Applications*, <https://owasp.org>, on prompt injection and
  excessive agency.
- N. Perry, M. Srivastava, D. Kumar and D. Boneh, "Do Users Write More Insecure Code with AI
  Assistants?", ACM CCS 2023.

