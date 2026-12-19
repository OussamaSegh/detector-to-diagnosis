# Working in a small regulated team {#ch51}

::: box-why
A medical device software team is usually small: a few engineers and a lead, with a physicist,
firmware and test engineers, quality and regulatory specialists, and someone clinical. Each holds
part of the system nobody else holds, every decision leaves a record, and a release waits for all of
them. How you estimate, meet, review and disagree decides how much of your work reaches a patient,
and how soon. This chapter teaches those habits up to where a technical lead begins.
:::

**A day in the life.** An engineer is asked how long a fix will take. The code is clear: "two days".
The fix merges three weeks later. The code did take two days; the change request and risk review
took four, the new test waited a week for the bench, the review found a second item reading the same
counter, and the release record needed the evidence again. The lead, who had promised "next week",
learned of the slip in the third week, from the ticket board.

**Before you start.** Chapters 16 (change control), 21 (review), 34 (the first 90 days), 36 (the
team's workflow) and 50 (writing). Reading: about 2.5 hours. Exercises: 4 hours. Milestone: 1 hour.
If time is short, do Exercise 51.1.

## The shape of a small medtech team

A scanner's software team has more roles than people, so most people hold several. A typical team,
and what each role needs from an engineer (assumption: confirm with team; roles and names differ
between companies, and the quality system's procedures say who may approve what):

| Role | Owns | Needs from you |
|---|---|---|
| Software lead | The plan, change approval under the development plan, the software in audits | No surprises, early warning, decisions prepared to be taken quickly |
| System engineer or architect | Requirements across hardware and software | Changes described by their effect on requirements and interfaces |
| Physicist | The meaning of the numbers (Chapter 50) | Data, and questions before values change |
| Firmware and hardware engineers | The other side of every interface | The bytes, the times, the versions |
| Test or verification engineer | The evidence that requirements are met | Testable requirements and code, bench time planned |
| Quality and regulatory specialists | The processes and the submissions | Changes described by what they affect, early |
| Product manager, clinical specialist | What the product is for | Honest dates and scope, a defect's effect on the user |

In a team of eight, one person may be lead and architect, another test engineer and release runner;
knowing which hat someone wears tells you what they need.

## Working with your lead

A lead answers for results they cannot see most of. In the first year, these habits matter more than
any technical skill.

**Agree what done means before you start.** In a regulated team, done usually includes the change
request, tests that name their requirements, the documents that change with the code, the review and
the release evidence. Ask: "merged with its CR and the trace updated, or also through the release
checks?" The answer changes the estimate.

**No surprises.** Bad news early is a decision the lead can still make; bad news late is a problem
the lead must explain. Say "At risk" the day you know (Chapter 50), with what would bring the work
back on track.

**Bring problems with options.** "The bench is booked until the 12th" is a problem. "The bench is
booked until the 12th. I can test on the simulator now and on the bench on the 12th, keeping the
date with one risk, or wait and slip a week. I suggest the first" is a decision the lead can take in
a minute.

**Time-box being stuck.** New engineers often struggle alone for days, to avoid looking slow, with
what a colleague could explain in ten minutes. Agree a rule with your lead, such as asking after two
hours without progress, with what you tried and what you suspect.

**Use the one-to-one meeting for your agenda.** It is your meeting more than your lead's. Bring the
decisions you need, the risks you see, the feedback you want ("was my design note clear enough for
the review?") and the work you would like next. A specific question gets specific feedback; "any
feedback for me?" usually gets "all good".

**Make the lead's commitments safe.** Your lead repeats your estimates, so give them in a form that
survives repeating: a range, its assumptions, and what would change it.

## Estimates, commitments and plans

Most planning trouble comes from confusing three things (McConnell, in the further reading):

- An **estimate** is a prediction: how long the work will probably take, with its uncertainty.
- A **target** is what someone wants: the release date the product manager would like.
- A **commitment** is a promise: what the team agrees to deliver, by when.

An engineer gives estimates; a commitment is agreed with the lead once the estimate is known. If the
target is earlier than the estimate allows, the conversation is about scope, people or risk, not a
smaller estimate.

**Estimate from history, not from the code.** The planning fallacy is the habit of estimating a task
from its own details while ignoring how long similar tasks took (Kahneman and Tversky; Flyvbjerg's
reference class forecasting, in the further reading). The cure is the team's record of actual over
estimated time: scale a new estimate by the median ratio for a likely duration, and by a high
quantile for one you can commit to. Exercise 51.1 does it.

```{.python include="exercises/ch51/e1_estimates/solution/estimate.py" snippet="quantile"}
```

**Do not add worst cases.** Several tasks rarely all overrun at once, so the 80th percentile of a
total is less than the sum of the tasks' 80th percentiles. Simulate it: draw an overrun for each
task from the history, add, repeat, and read the quantile of the totals. With Exercise 51.1's
history, ten tasks estimated at 27 days have a likely total of 43.5 days and an 80th percentile of
49; adding the tasks' own 80th percentiles gives 54, padding nobody needed. The simulation assumes
independent overruns; name the shared causes, such as a booked bench or an absent reviewer, next to
the estimate.

```{.python include="exercises/ch51/e1_estimates/solution/estimate.py" snippet="total"}
```

**Name the parts of a regulated change.** The code is often the smallest. The others:

- the change request and its impact analysis;
- the risk review;
- the tests with their requirement tags;
- the documents that change with the code;
- the review and its rework;
- the release evidence;
- the waiting, for a bench, a reviewer or a decision.

Estimate them separately and keep their history separately; the documents' ratio is usually the most
surprising.

**Re-estimate, and say so.** The first estimate is the least informed the team will have. When you
learn something that changes it, give the new range the same day.

## Meetings that decide

A meeting earns its cost when it decides something writing could not, or when people must hear each
other to agree.

- **Purpose and agenda in advance.** "Decide whether a node loss stops the run" is a purpose;
  "discuss node loss" is not. A pre-read, such as a design note (Chapter 50), lets the meeting start
  at the decision.
- **Decisions with reasons, actions with owners and dates.** A decision without a reason is taken
  again when someone new asks why; an action without an owner is done by nobody. A changed decision
  supersedes the old one, never edits it, so the team can say what was in force when. Exercise 51.2
  checks meeting notes for these three failures.

```{.python include="exercises/ch51/e2_decision_log/solution/decisions.py" snippet="check"}
```

- **The daily stand-up is for blockers,** not a status round: what is blocked, what is at risk, who
  needs whom today.
- **A design review is a quality record** under ISO 13485 clause 7.3.5 (Chapter 16), with the
  functions concerned and records of results and actions. A meeting that discusses a design is not
  one unless the procedure says so; know which meetings are records.
- **What belongs elsewhere.** A decision expensive to undo, or one that changes a requirement, an
  interface, a format, a risk control or a class, goes to a decision record or a change request
  (Chapters 6 and 16), and the meeting's note points to it.

## Giving and receiving review

Chapter 21 taught what to look for in a change. The people side of review matters as much, both
ways.

**As a reviewer.** Review soon: a change waiting two days blocks its author and goes stale. Then:

- Comment on the code, never the author: "this loop reads `n` without the lock", not "you forgot
  the lock".
- Give every blocking finding its reason: the requirement, checklist item or problem report it rests
  on. A blocker without a reason is an order.
- Leave out words that say the author should not have needed the comment ("just", "obviously",
  "simply").
- Ask real questions with a question mark, and let the author decide the minor findings.
- Say what is good, specifically, when it is: a reviewer who only finds faults teaches authors to
  hide their changes.

Exercise 51.3 checks review comments for these failures.

```{.python include="exercises/ch51/e3_review_comments/solution/review.py" snippet="check"}
```

**As an author.** Make the review easy: a small change with one purpose, a description of what and
why (Chapter 21), and tests that fail without it. Read each comment as information about the code,
not a judgment of you, and answer with a fix or a reason. If you disagree, say why once, with
evidence, and offer a way to settle it. Review your own diff first: you can write half the comments
yourself.

**Review across seniority.** A new engineer's review of a senior's change is worth as much as the
reverse, and is a record either way. A lead who asks a newcomer to review their change, and acts on
the comments, teaches more about review than any checklist.

## Disagreement

A team that never disagrees is lucky or silent. Disagreement helps when it is about evidence and
ends in a decision.

**Disagree on evidence.** State what you think, why, and what would change your mind. Often the two
positions rest on different assumptions about the data, the load or the user; naming the assumption
turns an argument into a measurement.

**Escalate together.** When two people cannot agree, they write both options down together, each in
its best form, and take them to the person who decides, who then decides quickly.

**Disagree and commit.** Once the person entitled to decide has decided, carry the decision out
fully, even if you argued against it. Reopening it in every meeting, or carrying it out
half-heartedly, costs more than the decision you disliked. New evidence goes, as evidence, to the
person who decided.

**The exception: safety.** A concern that a change may harm a patient or an operator is not settled
by seniority, a deadline or a vote. If you believe a change creates a hazard or weakens a risk
control, do not commit to it quietly: write a problem report, or a question in the change request's
risk section, for the risk manager, who owns the risk file (Chapter 15). The quality system exists
partly so that such concerns are recorded and answered in writing. Raise it as a concern with
reasons, not an accusation, and accept a recorded, reasoned evaluation even if it is not yours.

**Psychological safety.** Teams where people can raise problems without fear find more of them
(Edmondson, in the further reading), and in a medical device team the problems nobody raises reach
patients. An engineer contributes daily: by thanking whoever found a defect in their code, by not
blaming in problem reports (Chapter 21), and by asking the question others were too embarrassed to
ask.

::: box-mistakes
- **Defending the code** instead of answering the comment.
- **Reopening a decision** without new evidence.
- **Being the only one who knows** an item, and treating that as job security.
:::

## Knowledge in a small team

In a team of five, an item is often understood by one person: the sorter's author, whoever wrote the
update tool, the engineer who debugged the readout link on the bench. An item's *bus factor* is the
fewest people who would have to leave before nobody knew it; in a small team it is often one, and
for some items that is the team's most serious risk.

The history shows where. Exercise 51.4 counts each author's commits per software item, once per
commit and item, leaving out mass commits and joining aliases, and lists the items one person
carries.

```{.python include="exercises/ch51/e4_knowledge_map/solution/knowledge.py" snippet="shares"}
```

On MiniDAQ's own history the map shows two names, the author's and the coding assistant's, which
suggests every item is shared. It is not: an assistant keeps no knowledge between sessions, so what
it wrote is known by the person who directed and reviewed it, and by the records. Mapped to that
person, every item has a bus factor of one, and the project's insurance is its documents, its tests
and `HANDOFF.md` (Chapter 34). In a team, ordinary remedies work:

- a second engineer authors the item's next changes, with its owner as reviewer;
- the owner gives a ten-minute description of the item (Chapter 34);
- someone new takes a problem report end to end.

A commit map misses review, design, mentoring, debugging that ended in a one-line fix, and release
records. Use it to find thin knowledge, never to rank colleagues.

## Toward technical lead

Many engineers become their team's technical lead after some years: the owner of the software's
technical direction, with or without reports. The roles differ between companies (assumption:
confirm with team; in some, the quality system's software lead is a manager, in others a senior
engineer), but what changes on the way is similar.

**From code to system.** A lead is judged by the system's and the team's results, not their own
commits; decisions, reviews, plans and other people's questions are the work.

**Deciding, and writing decisions down.** A lead decides more often, with less information, and
makes sure each decision is recorded: a decision record for an architecture choice (Chapter 6), a
change request for a product change, a note for the rest.

**Multiplying others.** A lead's best result is a team that does not need them for routine
decisions: reviews find defects without them, newcomers take over an item in 90 days, and no item
has a bus factor of one.

**Planning and risk.** A lead turns estimates into plans and keeps the risks in view: the bench, the
reviewers, the release checks, the dependencies on firmware and on the physicists.

**In a regulated team, the lead is often the face of the software in audits,** approving changes
under the development plan. Learn the quality system well before it is your job.

W. Larson's book on staff engineers describes several shapes of the role; C. Fournier's describes
the path through management (further reading).

The first steps can be taken as an engineer, roughly in this order:

1. Own an item (Chapter 34): be the person who can answer for it.
2. Run a release, or a large part of one, and fix what was hard about it.
3. Write the design note for a change others build on, and lead its review.
4. Bring a newcomer through their first 90 days.
5. Write the plan, with its estimates and risks, for a piece of work larger than your own.

::: box-regulated
- **Roles and authorities.** The development plan names who approves, reviews and releases (IEC
  62304 clause 5.1; Chapter 14), and the quality system names who may sign (ISO 13485 clause 5.5.1).
  A lead's approval is a role in a procedure, not an opinion.
- **Competence and training.** ISO 13485 clause 6.2 asks that competence be determined and training
  provided and recorded (Chapter 34); reviewing a newcomer's first changes, and recording what they
  learned, is part of that.
- **Dissent on safety.** A concern about a hazard is recorded and evaluated through problem reports
  and the risk management process (ISO 14971, Chapter 15), whoever raised it.
- **Records of this chapter.** The code review checklist, version 5: the labels of a finding with
  praise added, and how a disagreement on a finding is settled. `docs/writing-guide.md`: the form
  of meeting notes and of an estimate.
:::

::: box-askteam
1. Who holds each role of the development plan here (approve, review, release, risk), and who
   stands in for each?
2. What does "done" mean for a task here, and how are estimates made? Is there a history of
   estimates against actuals?
4. Which meetings are design reviews in the sense of the procedure, and where are their records?
5. Where are decisions recorded, how is a decision changed, and how is a disagreement on a review
   finding settled?
7. How do I raise a safety concern about a change, and who answers it?
8. Which items does only one person know? What is the plan for them?
9. What would I need to show to be considered for a technical lead's role here?
:::

## What this leaves out

This chapter leaves out managing people, distributed and cross-cultural teams, project management
methods and career ladders, which depend on the company (assumption: confirm with team). The further
reading has starting points.

## Exercises {.unnumbered}

**Exercise 51.1 (M): An estimate from your own history.** *Goal:* scale a new estimate by the
quantiles of the team's past ratios of actual to estimate, and simulate the total of several tasks.
*Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch51/e1_estimates/`.

**Exercise 51.2 (M): Decisions and actions that survive the meeting.** *Goal:* check meeting notes
for decisions without reasons, decisions taken again under their own ID, actions without an owner or
a date, overdue actions and stray DONE lines, and list the decisions in force. *Time:* 75 minutes.
The starter, the acceptance tests and the hints are in `exercises/ch51/e2_decision_log/`.

**Exercise 51.3 (E): Review comments an author can act on.** *Goal:* parse review comments with the
checklist's labels, report blocking findings without a reason, belittling words, remarks about the
author and questions that order, and give the verdict. *Time:* 40 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch51/e3_review_comments/`.

**Exercise 51.4 (M): Who else knows this item?** *Goal:* from the history, each item's authors with
their share of its commits, the bus factor, and the items one person carries. *Time:* 60 minutes.
The starter, the acceptance tests and the hints are in `exercises/ch51/e4_knowledge_map/`.

## MiniDAQ milestone: how the team decides and reviews {.unnumbered}

::: box-milestone
**Goal.** The code review checklist says how a finding is labeled and how a disagreement on it is
settled, and the writing guide gives the form of meeting notes and of an estimate. **Start:** tag
`ch50`. **End:** tag `ch51`.
:::

1. Bring the code review checklist to version 5: praise as a label of a comment; a blocking
   finding states its reason; a disagreement on a finding goes to the item's owner and then to
   the software lead, and a concern about safety is recorded as a problem report for the risk
   manager, whatever the review decides.
2. Add to `docs/writing-guide.md` the form of meeting notes (Exercise 51.2) and of an estimate (a
   range, its assumptions, the parts of a regulated change).
3. Add Exercises 51.1 to 51.4.

**Definition of done.** `docs.design_file` passes, with the checklist's new version and its
history row; `ctest -L unit -R ch51` passes; every starter of the chapter fails its tests. Tag
`ch51`.

## Summary {.unnumbered}

- A small team has more roles than people. With a lead: agree what done means, bring bad news early
  with options, time-box being stuck, and use the one-to-one for your agenda.
- An estimate is a range from the team's history, covering every part of a regulated change.
  Simulate a total instead of adding worst cases: 27 days of estimates gave a likely 43.5 and an
  80th percentile of 49, against 54 from the tasks' own.
- A meeting earns its cost by deciding: decisions with reasons, actions with owners and dates.
  Review the code, not the author, with a reason for every blocker.
- Disagree on evidence, escalate together, and commit once decided, except on safety, which goes to
  the risk manager as a problem report.
- Knowledge held by one person is a risk the history reveals; a coding assistant holds none between
  sessions. The way to technical lead runs from code to system: decisions written down, others
  multiplied, plans and risks.

## Further reading {.unnumbered}

- S. McConnell, *Software Estimation: Demystifying the Black Art*, Microsoft Press, 2006:
  estimates, targets and commitments, and the cone of uncertainty.
- D. Kahneman, *Thinking, Fast and Slow*, Farrar, Straus and Giroux, 2011, chapter 23 on the
  planning fallacy; B. Flyvbjerg, "From Nobel Prize to Project Management: Getting Risks Right",
  *Project Management Journal* 37(3), 2006, on reference class forecasting.
- A. C. Edmondson, *The Fearless Organization*, Wiley, 2018, on psychological safety.
- D. Stone and S. Heen, *Thanks for the Feedback*, Viking, 2014, on receiving feedback.
- W. Larson, *Staff Engineer: Leadership Beyond the Management Track*, 2021, on the shapes of the
  technical lead's role.
- C. Fournier, *The Manager's Path*, O'Reilly, 2017, on the path through management.

