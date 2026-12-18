# Writing and speaking across disciplines {#ch50}

::: box-why
A scanner is built by people who do not share a vocabulary. A physicist hears "dead time" as a
model; a clinical specialist hears it as why a busy morning's images look different; a quality
engineer hears a possible risk assessment. The software engineer sits where their decisions meet,
and most of that work is written. This chapter is about writing and speaking so each reader can
act on what you said, and about where a careless word does real harm.
:::

**A day in the life.** Above about 400 kcps, the dead-time model underestimates losses by a few
percent. A clinical applications specialist, preparing a visit to a busy site, asks whether this
matters. The engineer answers in chat: "DT model saturates >400k, recon unaffected, fix in next
RC." The specialist reads "unaffected" and tells the site not to worry. A week later the physicist
asks why nobody told the site that uptake values on the busiest scans may be a few percent low.
Every word was true to the engineer, and said nothing about the images.

**Before you start.** Chapter 13 (the regulatory landscape and vigilance), Chapter 15 (risk),
Chapter 16 (problem reports and change control), Chapter 21 (review and root cause analysis) and
Chapter 34 (the first 90 days). Reading: about 2.5 hours. Exercises: 4 hours. Milestone: 1.5 hours.
If time is short, do Exercise 50.4.

## Who reads what you write

A message has a reader before it has a style. "The dead-time model underestimates losses above
400 kcps" is a different message to each reader, because each decides something different with it.
The table lists the readers an acquisition software engineer writes for most often.

| Reader | What they decide with it | What they need from you | Words that mislead them |
|---|---|---|---|
| Physicist | Whether a model, a correction or a measurement can be trusted | Numbers with uncertainties, the conditions of the measurement, the data | "Fixed", "accurate", "noise" used loosely |
| Clinical applications specialist, clinician | What to tell a site, whether a protocol changes | The effect on the images and the workflow, in their terms, and what is not known | Internal names, abbreviations, "unaffected" |
| Quality engineer, regulatory affairs | Whether a change needs a change request, a risk review, a notification | What changed, why, which items, which hazards, which records | "Just a small change", "verified" for "I ran it once" |
| Hardware and firmware engineer | Whether the fault is theirs, what to look at | The exact data at the interface, times, versions, how to reproduce it | "The board is broken", a summary instead of the bytes |
| Service and field engineer | What to do on site, what to tell the customer | Symptoms, a check they can run, a workaround, a version | Explanations of the internals |
| Lead or manager | Priorities, dates, who works on what | The state, the risk to dates, what you need and by when | A long history of the work before the point |
| Auditor | Whether the process was followed | The record: who, what, when, why, with evidence | Anything not in the record |

Two habits follow. First, name the reader and the decision before you write. Readers with different
decisions get separate messages, or one message with a first line for each. Second, use each
discipline's words in its own meaning. To a physicist, "accurate" and "precise" are different
claims. To a regulatory specialist, "verified" and "validated" are different activities (Chapter
14). To a clinician, an "artifact" is in the image, not a build output.

Your own vocabulary feels like plain language, so test it: read the message as someone who missed
the last month of your work. Every abbreviation, internal name (`acquisition_service`, the sorter,
MDQ-L2) or "it" whose referent is in your head is where the reader stops or, worse, guesses.

## The bottom line first

Readers stop early. A lead reads the first line of fifty messages a day. A specialist reads a reply
on a phone between two patients. An auditor reads a record's summary before deciding to read on.
So the first line carries the outcome and the rest supports it. The military calls this BLUF
(bottom line up front); consultants call it the pyramid principle (Minto, in the further reading).

For anything that reports progress, the outcome is a state. MiniDAQ's status updates, and this
chapter's exercises, use four:

- **Done:** finished, and verified as the task required.
- **On track:** not finished, and expected by the date that was agreed.
- **At risk:** a date, a scope or a quality target may not hold.
- **Blocked:** the work cannot continue without something from someone else.

At risk and Blocked come with an ask: who, what, by when. "Ask: the physics lead, 30 minutes to
review the model's input, by 2026-11-26." Without it, the reader learns of a problem and must guess
what to do. With it, they can act on the first two lines.

The same rule holds for a question. "Can I ask you something about the sorter?" makes the reader
wait. "Is a multiples policy of 'take all good' still what the physicists want for MDQ-L2 files?
It decides whether I change the reader this week" can be answered in one line, or passed on.

It holds hardest for bad news. The temptation is to explain first, so the reader meets the news
already understanding it. The reader wants to know how bad it is first. "At risk: the release
candidate will be a week late", and the explanation after.

## Numbers people decide with

Numbers carry most of a scanner team's decisions, and a careless number makes a claim its writer
did not mean.

**A measured number has an uncertainty.** "412.6371 kcps" claims six significant digits; a few runs
on one machine support two or three. Write the uncertainty, and round both by one rule. The
Particle Data Group's rule, known to most physicists, is a good one:

1. Take the uncertainty's leading three digits.
2. From 100 to 354, keep two significant digits; from 355 to 949, keep one; from 950 to 999, round
   up to the next power of ten and keep two.
3. Round the value to the same decimal place.

So `412.6 ± 8.2 kcps` is written `413 ± 8 kcps`, and `2.3149 ± 0.0123 %` is `2.315 ± 0.012 %`.
Exercise 50.1 implements the rule.

```{.python include="exercises/ch50/e1_uncertainty/solution/measured.py" snippet="round"}
```

**A difference has the uncertainty of both numbers.** Two independent measurements a ± σ~a~ and
b ± σ~b~ differ by b − a, with an uncertainty of √(σ~a~² + σ~b~²): not the sum, not the larger. A
difference below about twice its uncertainty cannot be told from none. Say so. "The new sorter's
loss, 0.4 ± 0.4 %, is not distinguishable from the old one's, 1.21 ± 0.35 %, with two runs each"
is a result, and tells the reader what more runs would buy. "The new sorter loses 0.8 % fewer
coincidences" is a claim the data do not make. Not distinguishable is not equal either: to claim
"the same within 0.1 %", the difference's uncertainty must be well below 0.1 %.

**Units and kinds of change.** A loss from 2 % to 3 % rose by one percentage point, and by 50 %.
Say which. Write the unit every time, and the conditions: "at 400 kcps, on the reference machine,
10 runs of 60 s" is part of the number. Every measured number in this book has a file under
`measurements/` (MDQ-PR-068). In a status update, a link to that file is worth more than a digit.

**Dates and times.** A message is read later than it is written, so "tomorrow", "next week" and
"end of day" are wrong for most readers. Write the date as `2026-11-27`, the ISO form that sorts
and that no country misreads. Write a time with its zone, or in UTC. A team across sites, a log in
UTC and a note in local time put the effect before its cause (Exercise 50.2).

## Talking with physicists

A scanner team's physicist owns the meaning of most numbers the software uses: the energy window,
the coincidence window, the multiples policy, the dead-time model, the calibration. Chapter 34 gave
the rule for the code: ask before changing a value that looks arbitrary, and record the answer next
to it. The conversation has its own habits:

- **Ask for the meaning, not only the value.** "Why 435 to 585 keV?" beats "is 435 right?",
  because the answer tells you what else depends on it.
- **Bring the data.** A plot, a run's counters, the file. "The randoms fraction looks high" is an
  opinion; "the delayed window counts 31 % of the prompts at 400 kcps, in run 412, against 24 % in
  the model" is something a physicist can check in a minute.
- **Say what would change your mind.** In a disagreement about a model, ask what measurement would
  settle it. Often it is a run nobody has made yet, and the disagreement becomes a plan.
- **Do not round away their uncertainty.** If the physicist says "0.8 ± 0.5", the status update
  does not say "about 1".

## Talking with clinicians and application specialists

The people closest to the patient need the software's effect on the images, the workflow, and
what they can promise a site, not how it works. Three rules cover most of it.

**Translate to the image and the workflow.** "The dead-time model underestimates losses above
400 kcps" becomes "on scans started at high activity, such as soon after injection on a busy day,
the image's values may be a few percent low; the image looks the same." If you do not know the
effect, say so: "we do not yet know whether this changes the images; we will know by 2026-12-04."

**Do not judge clinical impact alone.** Whether a few percent matters for a diagnosis is a clinical
and risk question. MiniDAQ's intended use excludes quantitative decisions taken from a number on
the image (CR-0051). A specialist needs exactly that kind of statement, and must not have to infer
it. Route the question to its owners: the risk manager, the clinical or product specialist, and
through them the risk file (Chapter 15).

**Promise only what the process will deliver.** "It will be fixed in the next release" commits the
team to a scope and a date, and a clinician may repeat it to a site. Say what is planned and who
decides: "a fix is planned for the next release; the software lead decides its scope in the
release planning on 2026-12-08."

## Talking with quality and regulatory specialists

In a good team, quality and regulatory specialists keep a change from becoming a recall. They need
a clear statement of what changed and why, in words that have defined meanings in their standards:

- "Verified" means objective evidence that the requirements are met (Chapter 14).
- "Validated" means the device meets the user's needs.
- "Released" means a decision recorded under a procedure.
- "Safety relevant" is the outcome of an evaluation (Chapter 16).

Use these words only in their defined sense, and plain words otherwise ("I ran it once on my
machine").

The most expensive phrase in a regulated team is "just a small change". Lines changed say nothing
about effect: a one-character change to a comparison can change which coincidences exist (Chapter
10). Describe a change by what it affects: items, interfaces, formats, risk controls, the intended
use. Let change control decide whether it is small. A regulatory specialist asked "is this a
significant change for the CE certificate?" can answer only from that description (Chapter 13).

## Talking with hardware and firmware engineers

Chapter 34 covered the habits: learn the interface first, look at the same data together, and ask
for bench time early. In writing, give the bytes, not your summary. "The board sends garbage after
a link reset" starts an argument. "After the link reset at 08:12:30.250 UTC, the first three
packets have sequence numbers 0, 0, 1 and a CRC that does not match (hex dump attached; firmware
2.4.1, server 3.0.0-dev at 0f0122d)" starts a search. Times with their zone, versions on both
sides, and a way to reproduce it let a firmware engineer look at their side without first proving
the fault is not yours.

## The documents an engineer writes

An engineer writes more documents than code reviews suggest. Each has a reader and a shape that
lets the reader find what they need without reading everything.

### A design note

Before a change that others will build on, write a page or two a reviewer can read in ten minutes:

1. **The problem**, in two or three sentences, with the requirement or the problem report it
   comes from.
2. **The constraints**: real-time budgets, interfaces that must not change, the classes of the
   items touched, what the hardware does.
3. **The options**, at least two, each with what it costs and what it risks. A note with one
   option is a decision looking for approval.
4. **The recommendation**, and **what would change it**: the measurement or the fact that would
   make another option better.
5. **What is not decided**, so that the reviewers do not assume it is.

A note that settles a decision expensive to undo becomes an architecture decision record (Chapter
6). One that changes a requirement, an interface or a format goes with a change request. The note
is where the thinking happens; the record is where the decision lives.

### A change request a person can decide on

MiniDAQ's change requests (Chapter 16) have an impact analysis with a section for every kind of
effect: complete, and long. The approver reads the top first. So a change request starts with four
sentences: what changes, why, what it risks, and what is asked, of whom, by when ("approve the
changed requirement and its test, by 2026-12-05"). The impact analysis below is for the reviewer
who checks it, and every "none" in it has its reason.

### A problem report and an incident report

A problem report (Chapter 16) states what was observed, its effect, and the evaluation of that
effect, in that order. It describes the system, never the people: Chapter 21's "not a person".
"The release checks ended early with status 0" is a fact about a script. "Someone forgot to check
the log" judges a person, and ends the analysis where it should begin (MDQ-PR-029).

An incident report, written after a failure in operation, adds a timeline, where incident reports
most often fail. Its entries come from clocks that disagree: the server logs in UTC, a front-end
board's console in local time and a few seconds fast, the operator's paper notes in local time.
Exercise 50.2 builds the merge:

- every entry converted to UTC;
- a known clock error corrected;
- an entry with an unknown time zone reported, not guessed;
- gaps in the record shown.

```{.python include="exercises/ch50/e2_incident_timeline/solution/timeline.py" snippet="instant"}
```

Then write the report in layers. First the facts, each with its source: "At 08:12:30 UTC the board
on port 3 reported its link down (board console, corrected for a clock 3 s ahead)". Then the
interpretation, marked as such: "We believe the link went down first and the node loss followed,
because ...". Then what is not known. Separate paragraphs let a reader disagree with the
interpretation without doubting the facts.

An internal incident report is not a regulatory report. Whether an event is a serious incident to
report to the authorities, and by when, is decided under the vigilance procedure (Chapter 13), by
the people it names. The engineer's report is one input, one more reason to keep it factual, dated
and free of speculation about harm.

### A status update

The four states, the ask, absolute dates, defined abbreviations: Exercise 50.3 checks a status
update's form against those rules.

```{.python include="exercises/ch50/e3_status_update/solution/status.py" snippet="check"}
```

A check of the form cannot tell whether the update is true, or whether it leaves out what its
reader most needs. It removes the mistakes that make an update useless, and shows the writer the
rules every time.

::: box-mistakes
- **The history before the point.** Three paragraphs of what was tried before the one line of
  what is true now. Put the outcome first; the history goes last, or in a link.
- **A summary of the data instead of the data.** "The latency is fine" where "p99 7.4 ms against a
  budget of 10 ms, in `measurements/...`" was available.
- **Undefined abbreviations.** Every team invents them; every new reader stops at them.
- **Relative dates and times without a zone.** Wrong for everyone who reads the message later or
  elsewhere.
- **Hedges that hide the state.** "Mostly done", "should be fine", "some issues". Use a state and
  say what remains.
- **Blame in the record.** A name next to a defect teaches people to hide defects. Describe what
  the system let through.
- **Promises nobody decided.** A date or a scope that the person who decides has not agreed.
:::

## Speaking

A reply in a design review or an answer in a corridor is said once and remembered for a year. A
few habits make spoken words safe to remember.

**Prepare the one sentence.** Before a review or a demonstration, write the sentence you want the
room to leave with. If you cannot, the meeting is early.

**Show the data, then the conclusion.** A plot on screen lets a physicist disagree on the spot,
which is cheaper than a week later.

**Say "I don't know" with a date.** "I don't know; I will find out and write to you by Thursday
2026-11-26" is the most credible thing a new engineer can say. A guess in a review becomes a
requirement.

**Write it down afterwards.** A decision taken in conversation exists only as each person present
remembers it. Two lines in the team's channel or notes make it the team's: "Agreed with the physics
lead: the energy window stays 435 to 585 keV for MDQ-L2; reason: ..." (Chapter 51 takes this
further).

## When the writer is a tool

More and more of what a team reads is written by code: a CI summary, a release status, a
dashboard, an agent's summary of its own change (Chapter 37). A tool's status needs the same review
as code, for a different question: what will the reader believe, and is it true?

MiniDAQ's history has the failure in several forms:

- A performance gate passed over benchmarks that had not run (MDQ-PR-023).
- The release checks once ended after their fourth step with status 0, and nothing said that the
  gate, the system tests and the fuzzing never ran (MDQ-PR-029).
- A stress run passed although a test failed in it (MDQ-PR-032).
- A release record named a soak of 30 minutes, from its template, next to evidence of 100
  (MDQ-PR-089).

Each tool wrote a well-formed message. Each was wrong in the reassuring direction, the one nobody
checks.

Exercise 50.4 audits such a tool: an agent's function that writes a release candidate's status for
the release meeting. Its own test passes. The corrected version has three outcomes, not two: a
check that did not run is not a pass.

```{.python include="exercises/ch50/e4_audit_release_summary/solution/summary.py" snippet="summary"}
```

::: box-regulated
- **Records are written for a reader who was not there.** ISO 13485 clause 4.2.5 asks that
  records remain legible, identifiable and retrievable, and an auditor reads them years later.
  Dates, sources, facts before interpretation and defined abbreviations keep a record usable after
  its writer has left. The data-integrity principles regulators call ALCOA (attributable, legible,
  contemporaneous, original, accurate) say the same (FDA data-integrity guidance).
- **Words with defined meanings.** Verified, validated, released, safety relevant, serious
  incident: each is defined in a standard or regulation (Chapters 13, 14 and 16). Use them in that
  sense only.
- **Incidents and vigilance.** An engineer's incident report is an input to the vigilance and
  complaint procedures, which decide what is reported and when (Chapter 13; assumption: confirm with
  team who writes and who approves those reports).
- **Clinical claims.** A defect's effect on diagnosis or treatment belongs to the owners of the
  intended use and the risk file (CR-0051, Chapter 15), not to a status update.
- **Records of this chapter.** `docs/writing-guide.md` (the shapes of a status update, a design
  note, a change request's summary and an incident report), indexed in the design file.
:::

::: box-askteam
1. Who reads the team's status updates, and what do they decide with them? Is there an agreed
   form?
2. Which abbreviations does the team use that a new physicist, specialist or auditor would not
   know? Is there a glossary?
3. Who may tell a site or a customer that a problem does not affect their images, and on whose
   evaluation?
4. How does a question from a clinical specialist reach the risk manager?
5. Where are design notes kept, and how does one become a decision record or a change request?
6. What is the form of an internal incident report, and how does it reach the vigilance
   procedure?
7. Which reports or dashboards are written by tools, and who checks what they leave out?
:::

## What this leaves out

Writing in a second language, presenting to large audiences, writing for publication, and labeling
(controlled documents under IEC 62366-1) are left out. So are team cultures: the rules here are
about clarity, and a team's habits decide the tone. J. M. Williams and J. Bizup's book on style is
the best single guide to sentences.

## Exercises {.unnumbered}

**Exercise 50.1 (E): A number with its uncertainty.** *Goal:* round an uncertainty by the Particle
Data Group's rule, state a value with it, and compare two measurements with their uncertainties
added in quadrature. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch50/e1_uncertainty/`.

**Exercise 50.2 (M): One timeline from three clocks.** *Goal:* merge the server's log, a board's
console and the operator's notes into one timeline in UTC, with declared offsets, known clock errors
and gaps. *Time:* 75 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch50/e2_incident_timeline/`.

**Exercise 50.3 (M): A status update a reader can act on.** *Goal:* check a status update for its
state, its length, its ask and the ask's date, relative times and undefined abbreviations. *Time:*
60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch50/e3_status_update/`.

**Exercise 50.4 (A): Audit an agent's release status.** *Goal:* an agent wrote the function that
writes the status of a release candidate for the release meeting; its test passes and its summary is
fluent. Find what the status would make the meeting believe wrongly, and correct it. *Time:* 45
minutes. The starter, the acceptance tests and the hints are in
`exercises/ch50/e4_audit_release_summary/`.

## MiniDAQ milestone: the shapes of what the team writes {.unnumbered}

::: box-milestone
**Goal.** A new contributor finds in one place the shape of each document an engineer writes in
MiniDAQ, with the rules of this chapter, and every exercise's tests fail on its starter and pass on
its solution. **Start:** tag `ch49`. **End:** tag `ch50`.
:::

1. Write `docs/writing-guide.md`: the four states and the ask of a status update; the five parts
   of a design note; the four-sentence summary at the top of a change request; the layers of an
   incident report (timeline in UTC with sources, facts, interpretation, what is not known); the
   rounding rule for numbers; the words with defined meanings and where they are defined.
2. Index it in the design file (`python3 tools/design_file.py . --write`).
3. Add Exercises 50.1 to 50.4.

**Definition of done.** `docs.design_file` passes; `ctest -L unit -R ch50` passes; every starter
of the chapter fails its tests. Tag `ch50`.

## Summary {.unnumbered}

- Name the reader and the decision before you write. Each discipline decides something different
  with the same fact.
- Put the outcome first. A status update starts with Done, On track, At risk or Blocked; At risk
  and Blocked carry an ask: who, what, by when.
- A measured number has an uncertainty, rounded by one rule, with the value rounded to match. A
  difference has both uncertainties in quadrature, and "not distinguishable" is a result.
- Dates are absolute, and times have their zone.
- Physicists: ask for meanings, bring the data. Clinicians: translate to the image and workflow,
  and leave clinical impact to its owners. Quality and regulatory: defined words in their defined
  sense, and a change described by what it affects. Hardware: the bytes, the times, the versions.
- A design note has the problem, constraints, two options or more, a recommendation and what would
  change it. A change request opens with a decidable summary. A problem report describes the
  system, not people. An incident report builds a UTC timeline from sources, then separates facts,
  interpretation and the unknown.
- Spoken words are remembered: prepare the one sentence, show the data, say "I don't know" with a
  date, and write decisions down.
- Review a tool's or agent's status for what its reader will believe. A check that did not run is
  not a pass.

## Further reading {.unnumbered}

- J. M. Williams and J. Bizup, *Style: Lessons in Clarity and Grace*, 12th edition, Pearson, 2016:
  sentences a reader can follow.
- B. Minto, *The Pyramid Principle: Logic in Writing and Thinking*, 3rd edition, Prentice Hall,
  2009: the conclusion first, and the structure under it.
- Google, *Technical Writing* courses, <https://developers.google.com/tech-writing> (free).
- Particle Data Group, *Review of Particle Physics*, the introduction's section on rounding, at
  <https://pdg.lbl.gov>; J. R. Taylor, *An Introduction to Error Analysis*, 2nd edition, University
  Science Books, 1997.

