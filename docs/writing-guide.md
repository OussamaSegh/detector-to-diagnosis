# MiniDAQ writing guide

The shapes of the documents an engineer writes in MiniDAQ, and the rules that make them usable by
a reader who was not there (Chapter 50 and Chapter 51 of the book). This guide is not a controlled
document: the procedures it points to are. Where a procedure and this guide differ, the procedure
wins.

## 1. Every document

- Name the reader and the decision they take with it before writing.
- The outcome first; the history last, or in a link.
- Dates as `YYYY-MM-DD`; times with their zone, or in UTC.
- Define an abbreviation at its first use, "quality control (QC)", unless the reader's discipline
  uses it every day.
- Words with defined meanings only in that meaning: verified and validated (IEC 62304, Chapter 14),
  released, safety relevant (`docs/regulatory/changes/README.md`), serious incident (Chapter 13).
- Describe the system, never a person: a problem report says what the system let through.

## 2. A status update

```
At risk: <the outcome, in at most 25 words>.

<What is done, what remains, what changed since the last update, with numbers and links.>
Ask: <who>, <what>, by <YYYY-MM-DD>.
```

The first word is the state: **Done** (finished and verified as the task required), **On track**
(expected by the agreed date), **At risk** (a date, a scope or a quality target may not hold) or
**Blocked** (cannot continue without something from someone else). An At risk or Blocked update
has the `Ask:` line. A status written by a tool says a check that did not run did not run.

## 3. A number

- A measured number has its uncertainty and its conditions (machine, runs, duration), and a file
  under `measurements/`.
- Round the uncertainty by its leading three digits: 100 to 354 keep two significant digits, 355
  to 949 keep one, 950 to 999 round up to the next power of ten and keep two. Round the value to
  the same decimal place.
- A difference has the uncertainty `sqrt(σa² + σb²)`. Within twice that, write "not
  distinguishable", not "the same".
- A change of a percentage is in percentage points or in percent: say which.

## 4. A design note

One or two pages, before a change others build on:

1. The problem, with the requirement or problem report it comes from.
2. The constraints: budgets, interfaces that must not change, classes of the items touched.
3. At least two options, each with what it costs and what it risks.
4. The recommendation, and what would change it.
5. What is not decided.

A decision that is expensive to undo becomes an ADR (`docs/adr/`); a change to a requirement, an
interface, a format, a risk control or a class goes with a change request.

## 5. The summary of a change request

Four sentences above the impact analysis of the template (`docs/regulatory/changes/template.md`):
what changes; why; what it risks; what is asked, of whom and by when.

## 6. An incident report

1. **Timeline**, in UTC, one line per event with its source; a source's offset and known clock
   error stated; a time that cannot be placed stated as such; gaps in the record shown.
2. **Facts**, each with its source.
3. **Interpretation**, marked as such, with the reasoning.
4. **What is not known**, and how it could be found.
5. **Follow-up**: the problem reports opened, with their numbers.

The report is an input to the vigilance and complaint procedures, which decide what is reported to
the authorities. It says nothing about harm to a patient that those procedures have not evaluated.

## 7. Meeting notes

One file or entry per meeting:

```
# 2026-11-24 Design review: node loss
- DECISION D-12: <the decision>. Because: <the reason>. Supersedes: D-7.
- ACTION A-31: <the action>. Owner: <a role or a name>. Due: 2026-11-28.
- DONE A-30
- NOTE: <anything else>
```

A decision has a reason and an ID that is never reused; a changed decision is a new one that
supersedes the old. An action has an owner and a due date and stays open until its DONE line. A
design review in the sense of the development plan is a record: its notes are kept with the
release's records.

## 8. An estimate

- A range, not a number: the likely duration and one with four chances in five, from the team's
  history of actual against estimated durations.
- The parts of a regulated change, estimated separately: the change request and its impact
  analysis, the risk review, the code, the tests, the documents, the review and its rework, the
  release evidence, and the waiting (bench, reviewer, decision).
- The assumptions, and the shared causes that could delay several parts at once.
- A changed estimate is said the day it changes.

## History

| Date | Change |
|---|---|
| 2026-12-03 | First version (Chapters 50 and 51). |
