# Writing and speaking across disciplines {#ch50}

::: box-why
A scanner is built by people who do not share a vocabulary. A physicist hears "dead time" as a
model with parameters; a clinical applications specialist hears it as a reason the images of a
busy morning look different; a quality engineer hears a word that may need a risk assessment; a
firmware engineer hears a counter in a register. The software engineer sits in the middle of all
of them, because the software is where their decisions meet. Most of what an engineer does that
others see is written: a status update, a problem report, a change request, a review, a design
note, an answer to a question asked in a corridor and remembered for a year. This chapter is
about writing and speaking so that each of those readers can act on what you said, and about the
few places where a careless word in a medical device team does real harm.
:::

**A day in the life.** An engineer finishes the analysis of a count-rate problem: above about
400 kcps the dead-time model underestimates the losses by a few percent. A clinical applications
specialist, preparing a visit to a site that scans many patients in the morning, asks whether
this matters. The engineer answers in the team's chat: "DT model saturates >400k, recon
unaffected, fix in next RC." The specialist reads "unaffected" and tells the site there is
nothing to worry about. The physicist reads the same line a week later and asks why nobody told
the site that uptake values on the busiest scans may be a few percent low: the reconstruction
runs, but it uses the model's correction. Every word of the engineer's line was true to the
engineer. It said nothing about the images, which is what the specialist needed, and it used
three abbreviations that meant something different to each reader.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Name what each discipline around a scanner's software needs from you, and which words mean
   different things to them.
2. Put the outcome and the ask first, in a form a reader who stops after one line can act on.
3. State a measured number with its uncertainty, and say when two numbers cannot be told apart.
4. Write the documents an engineer writes: a design note, a change request a person can decide
   on, a problem report, an incident report with a timeline that holds, and a status update.
5. Speak in a design review, a demonstration or a hallway question so that what you said can be
   written down afterwards without changing it.
6. Keep facts, interpretations and opinions apart, and blame out of the record.
7. Review a status written by a tool or an agent for what it would make its reader believe.

## Prerequisites and estimated time {.unnumbered}

Chapter 13 (the regulatory landscape and vigilance), Chapter 15 (risk), Chapter 16 (problem
reports and change control), Chapter 21 (review and root cause analysis) and Chapter 34 (the first
90 days). Reading: about 2.5 hours. Exercises: 4 hours. Milestone: 1.5 hours. If time is short, do
Exercise 50.4.

## Who reads what you write

A message has a reader before it has a style. The same fact, "the dead-time model underestimates
losses above 400 kcps", is a different message to each of the people who read it, because each
of them decides something different with it. The table lists the readers an engineer on a
scanner's acquisition software writes for most often.

| Reader | What they decide with it | What they need from you | Words that mislead them |
|---|---|---|---|
| Physicist | Whether a model, a correction or a measurement can be trusted | Numbers with uncertainties, the conditions of the measurement, the data | "Fixed", "accurate", "noise" used loosely |
| Clinical applications specialist, clinician | What to tell a site, whether a protocol changes | The effect on the images and the workflow, in their terms, and what is not known | Internal names, abbreviations, "unaffected" |
| Quality engineer, regulatory affairs | Whether a change needs a change request, a risk review, a notification | What changed, why, which items, which hazards, which records | "Just a small change", "verified" for "I ran it once" |
| Hardware and firmware engineer | Whether the fault is theirs, what to look at | The exact data at the interface, times, versions, how to reproduce it | "The board is broken", a summary instead of the bytes |
| Service and field engineer | What to do on site, what to tell the customer | Symptoms, a check they can run, a workaround, a version | Explanations of the internals |
| Lead or manager | Priorities, dates, who works on what | The state, the risk to dates, what you need and by when | A long history of the work before the point |
| Auditor | Whether the process was followed | The record: who, what, when, why, with evidence | Anything not in the record |

Two habits follow from the table. Before you write, name the reader and the decision; if there
are several readers with different decisions, write several messages, or one message with a first
line for each. And use the words of the reader's discipline in the reader's meaning: to a
physicist, "accurate" and "precise" are different claims; to a regulatory specialist, "verified"
and "validated" are different activities (Chapter 14); to a clinician, "artifact" is something
in the image, not a build output.

The second habit is harder than it looks, because an engineer's own vocabulary feels like plain
language from inside. A test that helps: read the message as the reader would if they had not
been in the last month of your work. Every abbreviation you would have to explain, every internal
name (`acquisition_service`, the sorter, MDQ-L2), every "it" whose referent is in your head, is a
place the reader stops or, worse, guesses.

## The bottom line first

Readers stop early. A lead reads the first line of fifty messages a day, a specialist reads a
reply on a phone between two patients, an auditor reads the summary of a record before deciding
whether to read the rest. So the first line carries the outcome, and the rest supports it: the
practice the military calls BLUF (bottom line up front) and consultants call the pyramid
principle (Minto, in the further reading).

For anything that reports progress, the outcome is a state. MiniDAQ's status updates, and this
chapter's exercises, use four:

- **Done:** finished, and verified as the task required.
- **On track:** not finished, and expected by the date that was agreed.
- **At risk:** a date, a scope or a quality target may not hold.
- **Blocked:** the work cannot continue without something from someone else.

An At risk or Blocked state comes with an ask: who, what, by when. "Ask: the physics lead, 30
minutes to review the model's input, by 2026-11-26." Without the ask, a status update reports a
problem and leaves the reader to guess what to do about it; with it, the reader can act on the
first two lines.

The same rule holds for a question you ask. "Can I ask you something about the sorter?" makes the
reader wait; "Is a multiples policy of 'take all good' still what the physicists want for
MDQ-L2 files? It decides whether I change the reader this week" lets them answer in one line, or
say who can.

And it holds for bad news, where it is hardest. The temptation is to explain first, so that the
reader meets the bad news already understanding it. The reader does not want to understand yet;
they want to know how bad it is. "At risk: the release candidate will be a week late" first, and
the explanation after it.

## Numbers people decide with

In a scanner team, numbers carry most of the decisions: count rates, losses, latencies, resolution,
recovery coefficients, dates. A number written carelessly makes a claim its writer did not mean.

**A measured number has an uncertainty.** "412.6371 kcps" claims six significant digits; the
measurement behind it, a few runs on one machine, supports two or three. Write the uncertainty,
and round both by one rule. The rule of the Particle Data Group, which most physicists know, is a
good one: take the uncertainty's leading three digits; from 100 to 354, keep two significant
digits; from 355 to 949, keep one; from 950 to 999, round up to the next power of ten and keep
two. Then round the value to the same decimal place. So `412.6 ± 8.2 kcps` is written
`413 ± 8 kcps`, and `2.3149 ± 0.0123 %` is `2.315 ± 0.012 %`. Exercise 50.1 implements the rule.

```{.python include="exercises/ch50/e1_uncertainty/solution/measured.py" snippet="round"}
```

**A difference has the uncertainty of both numbers.** Two independent measurements a ± σ~a~ and
b ± σ~b~ differ by b − a, with an uncertainty of √(σ~a~² + σ~b~²), not σ~a~ + σ~b~ and not the
larger of the two. A difference smaller than about twice its uncertainty cannot be told from
none. Say so: "the new sorter's loss, 0.4 ± 0.4 %, is not distinguishable from the old one's,
1.21 ± 0.35 %, with two runs each" is a result, and it tells the reader what more runs would buy.
"The new sorter loses 0.8 % fewer coincidences" is a claim the data do not make. Not
distinguishable is not the same as equal; to claim "the same within 0.1 %", the uncertainty of the
difference must be well below 0.1 %.

**Units and kinds of change.** A loss that goes from 2 % to 3 % has risen by one percentage point,
and by 50 %. Say which. Write the unit every time, and the conditions: "at 400 kcps, on the
reference machine, 10 runs of 60 s" is part of the number. A measured number in this book has a
file under `measurements/` (MDQ-PR-068); in a status update, a link to that file is
worth more than a digit.

**Dates and times.** A message is read later than it is written, sometimes much later, so
"tomorrow", "next week" and "end of day" are wrong for most of their readers. Write the date,
`2026-11-27`, in the ISO form that sorts and that no country misreads. Write a time with its
zone, or in UTC: a team that spans sites, a log in UTC and a note in local time put the effect
before its cause (Exercise 50.2).

## Talking with physicists

A physicist on a scanner team owns the meaning of most of the numbers the software uses: the
energy window, the coincidence window, the multiples policy, the dead-time model, the calibration.
Chapter 34 gave the rule for the code: when a value looks arbitrary, ask before changing it, and
record the answer next to it. The conversation has its own habits.

- **Ask for the meaning, not only the value.** "Why 435 to 585 keV?" is a better question than
  "is 435 right?", because the answer tells you what else depends on it.
- **Bring the data.** A plot, a run's counters, the file. "The randoms fraction looks high" is an
  opinion; "the delayed window counts 31 % of the prompts at 400 kcps, in run 412, against 24 % in
  the model" is something a physicist can check in a minute.
- **Say what would change your mind.** In a disagreement about a model, the useful question is
  what measurement would settle it. Often the answer is a run nobody has made yet, and the
  disagreement becomes a plan.
- **Do not round away their uncertainty.** If the physicist says "0.8 ± 0.5", the status update
  does not say "about 1".

## Talking with clinicians and application specialists

The people closest to the patient rarely need to know how the software works. They need to know
what it does to the images, to the workflow, and to what they can promise a site. Three rules
cover most of it.

**Translate to the image and the workflow.** "The dead-time model underestimates losses above
400 kcps" becomes "on scans started at high activity, for example soon after injection on a busy
day, the image's values may be a few percent low; the image looks the same." If you do not know
the effect on the image, say so: "we do not yet know whether this changes the images; we will
know by 2026-12-04."

**Do not judge clinical impact alone.** Whether a few percent matters for a diagnosis is a
clinical and risk question, not a software one. MiniDAQ's intended use excludes quantitative
decisions taken from a number on the image (CR-0051), and that statement is exactly the kind a
specialist needs and must not have to infer. Route the question to the people who own it: the risk
manager, the clinical or product specialist, and, through them, the risk file (Chapter 15).

**Promise only what the process will deliver.** "It will be fixed in the next release" commits
the team to a scope and a date, and a clinician may repeat it to a site. Say what is planned and
by whom it is decided: "a fix is planned for the next release; the software lead decides its
scope in the release planning on 2026-12-08."

## Talking with quality and regulatory specialists

Quality engineers and regulatory affairs specialists are sometimes treated as an obstacle at the
end of the work. In a good team they are the people who keep a change from becoming a recall,
and they need the same thing everyone else does: a clear statement of what changed and why.

The words matter more with them than with anyone, because many words have defined meanings in
their standards. "Verified" means objective evidence that the requirements are met (Chapter 14);
"validated" means the device meets the user's needs; "released" means a decision recorded under a
procedure; "safety relevant" is the outcome of an evaluation (Chapter 16). Use these words only in
their defined sense, and use plain words otherwise ("I ran it once on my machine").

The most expensive phrase in a regulated team is "just a small change". The size of a change in
lines says nothing about its effect: a one-character change to a comparison can change which
coincidences exist (Chapter 10). Describe a change by what it affects (items, interfaces,
formats, risk controls, the intended use), and let the change control procedure decide whether
it is small. A regulatory specialist asked "is this a significant change for the CE certificate?"
can answer only from that description (Chapter 13).

## Talking with hardware and firmware engineers

Chapter 34 covered the habits: learn the interface before the implementation, look at the same
data together, and ask for time on a test bench early. In writing, the rule is to give the bytes,
not your summary of them. "The board sends garbage after a link reset" starts an argument; "after
the link reset at 08:12:30.250 UTC, the first three packets have sequence numbers 0, 0, 1 and a
CRC that does not match (hex dump attached; firmware 2.4.1, server 3.0.0-dev at 0f0122d)" starts
a search. Times with their zone, versions on both sides, and a way to reproduce it are what a
firmware engineer needs to look at their side without first proving that the fault is not yours.

## The documents an engineer writes

An individual contributor writes more documents than code reviews suggest. Each has a reader and
a shape, and the shape is what lets a reader find what they need without reading everything.

### A design note

Before a change that others will build on, a page or two that a reviewer can read in ten minutes:

1. **The problem**, in two or three sentences, with the requirement or the problem report it
   comes from.
2. **The constraints**: real-time budgets, interfaces that must not change, the classes of the
   items touched, what the hardware does.
3. **The options**, at least two, each with what it costs and what it risks. A note with one
   option is a decision looking for approval.
4. **The recommendation**, and **what would change it**: the measurement or the fact that would
   make another option better.
5. **What is not decided**, so that the reviewers do not assume it is.

A design note that settles a decision that is expensive to undo becomes an architecture decision
record (Chapter 6); one that changes a requirement, an interface or a format goes with a change
request. The note is where the thinking happens, the record is where the decision lives.

### A change request a person can decide on

MiniDAQ's change requests (Chapter 16) have an impact analysis with a section for every kind of
effect. That makes them complete, and long. The person who approves reads the top first, so a
change request starts with a summary of four sentences: what changes, why, what it risks, and what
is asked, of whom and by when ("approve the changed requirement and its test, by 2026-12-05"). The
impact analysis
below it is for the reviewer who checks it, and every "none" in it has its reason.

### A problem report and an incident report

A problem report (Chapter 16) states what was observed, its effect, and the evaluation of that
effect, in that order. The habit that matters is the one Chapter 21 called "not a person": a
problem report describes the system, never the people. "The release checks ended early with
status 0" is a fact about a script; "someone forgot to check the log" is a judgment about a
person, and it ends the analysis where it should begin (MDQ-PR-029).

An incident report, written after something went wrong in operation, adds a timeline, and the
timeline is where incident reports most often fail. Its entries come from clocks that disagree:
the server logs in UTC, a front-end board's console in local time and a few seconds fast, the
operator's notes in local time on paper. Exercise 50.2 builds the merge: every entry converted to
UTC, a known clock error corrected, an entry whose time zone is unknown reported rather than
guessed, and gaps in the record shown.

```{.python include="exercises/ch50/e2_incident_timeline/solution/timeline.py" snippet="instant"}
```

Then write the report in layers. First the facts, each with its source: "At 08:12:30 UTC the board
on port 3 reported its link down (board console, corrected for a clock 3 s ahead)". Then the
interpretation, marked as such: "We believe the link went down first and the node loss followed,
because ...". Then what is not known. Facts, interpretation and opinion in separate paragraphs let
a reader disagree with the interpretation without doubting the facts.

An internal incident report is not a regulatory report. Whether an event is a serious incident
that the manufacturer must report to the authorities, and by when, is decided under the
vigilance procedure (Chapter 13), by the people the procedure names. The engineer's report is one
of its inputs, which is one more reason to keep it factual, dated and free of speculation about
harm.

### A status update

The four states, the ask, absolute dates, defined abbreviations: Exercise 50.3 checks the form of
a status update against those rules.

```{.python include="exercises/ch50/e3_status_update/solution/status.py" snippet="check"}
```

A check of the form cannot tell whether the update is true, or whether it leaves out the one
thing its reader most needs. It removes the mistakes that make an update useless, and it shows
the writer the rules every time.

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

Much of what an engineer says is said once and remembered longer than anyone expects: a reply in
a design review, a demonstration to a visiting physicist, an answer in a corridor. A few habits
make spoken words safe to remember.

**Prepare the one sentence.** Before a design review or a demonstration, write the sentence you
want the room to leave with. If you cannot, the meeting is early.

**Show the data, then the conclusion.** A plot on a screen lets a physicist disagree with you on
the spot, which is cheaper than a week later.

**Say "I don't know" with a date.** "I don't know; I will find out and write to you by Thursday
2026-11-26" is the most credible thing a new engineer can say. Guessing in a review is how a guess
becomes a requirement.

**Write it down afterwards.** A decision taken in a conversation exists for the people who were
there, as each of them remembers it. Two lines in the team's channel or the meeting notes,
"Agreed with the physics lead: the energy window stays 435 to 585 keV for MDQ-L2; reason: ...",
make it the team's (Chapter 51 takes this further).

## When the writer is a tool

More and more of what a team reads is written by code: a CI summary, a release status, a
dashboard, and now an agent's summary of its own change (Chapter 37). A status written by a tool
needs the same review as code, for a different question: not "is the code correct?" but "what
will the reader believe, and is it true?".

MiniDAQ's own history has the failure in several forms. A performance gate passed over
benchmarks that had not run (MDQ-PR-023). The release checks once ended after their fourth step
with status 0, and nothing said that the gate, the system tests and the fuzzing never ran
(MDQ-PR-029). A stress run passed although a test failed in it (MDQ-PR-032). A release record
named a soak of 30 minutes, from its template, next to evidence of 100 (MDQ-PR-089). Each tool
wrote a well-formed message. Each message was wrong in the direction that reassures, which is the
direction nobody checks.

Exercise 50.4 is an audit of such a tool: an agent's function that writes the status of a release
candidate for the release meeting. Its own test passes. The corrected version distinguishes three
outcomes, not two: a check that did not run is not a pass.

```{.python include="exercises/ch50/e4_audit_release_summary/solution/summary.py" snippet="summary"}
```

::: box-regulated
- **Records are written for a reader who was not there.** ISO 13485 asks that records remain
  legible, readily identifiable and retrievable (clause 4.2.5), and an auditor reads them years
  later. The habits of this chapter (dates, sources, facts before interpretation, no undefined
  abbreviations) are what make a record usable when its writer has left. The data-integrity
  principles that regulators summarize as ALCOA (attributable, legible, contemporaneous,
  original, accurate) say the same of records in general (FDA data-integrity guidance, in the
  further reading).
- **Words with defined meanings.** Verified, validated, released, safety relevant, serious
  incident: each has a definition in a standard or a regulation (Chapters 13, 14 and 16). Use
  them in that sense only.
- **Incidents and vigilance.** An engineer's incident report is an input to the manufacturer's
  vigilance and complaint procedures, which decide what is reported to the authorities and when
  (Chapter 13; assumption: confirm with team who writes and who approves those reports).
- **Clinical claims.** Statements about the effect of a defect on diagnosis or treatment belong
  to the people and documents that own the intended use and the risk file (CR-0051, Chapter 15),
  not to a status update.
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

Writing in another language than your own, which many engineers in international teams do every
day and which makes every rule above more important; presenting to large audiences and to
customers; writing for publication, such as a conference paper with the physicists; user-facing
documentation and labeling, which are controlled documents with their own procedures and
usability requirements (IEC 62366-1). And the cultures of teams, which differ in how direct a
message may be: the rules here are about clarity, and a team's habits decide the tone. J. M.
Williams and J. Bizup's book on style is the best single guide to sentences.

## Exercises {.unnumbered}

**Exercise 50.1 (E): A number with its uncertainty.** *Goal:* round an uncertainty by the
Particle Data Group's rule, state a value with it, and compare two measurements with their
uncertainties added in quadrature. *Starter:* `exercises/ch50/e1_uncertainty/starter/measured.py`,
which keeps three significant digits of every value, one digit of every uncertainty, and adds
uncertainties linearly. *Acceptance:* `tests/test_measured.py` passes: the rule's three bands and
their edges, refused uncertainties, trailing zeros kept, halves rounded away from zero, a
difference in quadrature, and a difference of exactly k sigma not called a change. *Time:* 45
minutes.

**Exercise 50.2 (M): One timeline from three clocks.** *Goal:* merge the server's log, a board's
console and the operator's notes into one timeline in UTC, with declared offsets, known clock
errors and gaps. *Starter:* `exercises/ch50/e2_incident_timeline/starter/timeline.py`, which sorts
the time stamps as text. *Acceptance:* `tests/test_timeline.py` passes: instants with different
offsets in order, an offset applied, a time without a zone reported and not guessed, a skew
corrected, equal instants in a fixed order, gaps reported, and the rendered form. Then write the
first paragraph of an incident report from the timeline in the README, with facts only. *Time:* 75
minutes.

**Exercise 50.3 (M): A status update a reader can act on.** *Goal:* check a status update for its
state, its length, its ask and the ask's date, relative times and undefined abbreviations.
*Starter:* `exercises/ch50/e3_status_update/starter/status.py`, which only reports an update over
200 words. *Acceptance:* `tests/test_status.py` passes for each rule, and a good update has no
problem. Then rewrite the README's bad update so that it passes and a clinical specialist can act
on it. *Time:* 60 minutes.

**Exercise 50.4 (A): Audit an agent's release status.** *Goal:* an agent wrote the function that
writes the status of a release candidate for the release meeting; its test passes and its summary
is fluent. Find what the status would make the meeting believe wrongly, and correct it. *Given:*
`exercises/ch50/e4_audit_release_summary/starter/`, with the task and the agent's summary in
`AGENT_CHANGE.md`. *Acceptance:* `tests/test_summary.py` passes: the agent's own test; a check not
run is not a pass; every failure named; the soak's duration from its evidence, and the soak judged
against its limits. Write the review in `NOTES.md`, one finding per wrong belief, with its
severity. *Time:* 45 minutes.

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

## Check yourself {.unnumbered}

1. Name three readers of an acquisition engineer's writing and the decision each takes with it.
2. Why does the first line of a status update carry a state, and what must an At risk or Blocked
   update add?
3. State the Particle Data Group's rounding rule. How is `0.0961` written, and why?
4. Two runs give 10.0 ± 0.3 and 10.5 ± 0.4. What is the difference and its uncertainty, and what
   do you write?
5. What is the difference between "not distinguishable" and "the same"?
6. Why is "tomorrow" wrong in a written status, and what is wrong with a time without a zone?
7. A clinical specialist asks whether a defect affects the images. What do you say if you know,
   and what if you do not? Whose question is the clinical impact?
8. Why is "just a small change" the most expensive phrase in a regulated team?
9. What does a firmware engineer need in a report of a fault at the interface?
10. What are the parts of a design note, and why at least two options?
11. In what order is an incident report written, and why are the layers separate?
12. What is the difference between an internal incident report and a vigilance report?
13. Give two failures of MiniDAQ in which a tool wrote a reassuring message that was wrong. What
    did they have in common?

## Summary {.unnumbered}

- Name the reader and the decision before you write. Physicists, clinicians, quality and
  regulatory specialists, hardware engineers, field engineers, leads and auditors each decide
  something different with the same fact.
- Put the outcome first. A status update starts with Done, On track, At risk or Blocked, and an At
  risk or Blocked update has an ask: who, what, by when.
- A measured number has an uncertainty, rounded by one rule, and the value is rounded to its
  place; a difference has the uncertainty of both, in quadrature, and "not distinguishable" is a
  result. Dates are absolute and times have their zone.
- With physicists, ask for meanings and bring the data; with clinicians, translate to the image
  and the workflow, and leave clinical impact to the people who own it; with quality and
  regulatory specialists, use defined words in their defined sense and describe a change by what
  it affects; with hardware engineers, give the bytes, the times and the versions.
- A design note has the problem, the constraints, at least two options, a recommendation and what
  would change it; a change request starts with a summary a person can decide on; a problem report
  describes the system, not people; an incident report builds its timeline in UTC from sources
  with known offsets, then separates facts, interpretation and what is not known.
- Spoken words are remembered: prepare the one sentence, show the data, say "I don't know" with a
  date, and write decisions down.
- A status written by a tool or an agent is reviewed for what its reader will believe. MiniDAQ's
  history has four such tools that reassured wrongly; a check that did not run is not a pass.

## Further reading {.unnumbered}

- J. M. Williams and J. Bizup, *Style: Lessons in Clarity and Grace*, 12th edition, Pearson, 2016:
  sentences a reader can follow.
- B. Minto, *The Pyramid Principle: Logic in Writing and Thinking*, 3rd edition, Prentice Hall,
  2009: the conclusion first, and the structure under it.
- Google, *Technical Writing* courses, <https://developers.google.com/tech-writing> (free).
- Particle Data Group, *Review of Particle Physics*, the introduction's section on rounding, at
  <https://pdg.lbl.gov>; J. R. Taylor, *An Introduction to Error Analysis*, 2nd edition, University
  Science Books, 1997.
- B. Beyer, C. Jones, J. Petoff and N. R. Murphy (eds.), *Site Reliability Engineering*, O'Reilly,
  2016, chapter 15, "Postmortem Culture: Learning from Failure" (free at <https://sre.google/books>).
- U.S. FDA, *Data Integrity and Compliance With Drug CGMP: Questions and Answers*, guidance, 2018:
  the ALCOA principles of records; read the current version.
- ISO 13485:2016, clause 4.2.5 (control of records); Chapter 13 for vigilance and its deadlines.
- `docs/writing-guide.md` in the repository.
