# Working in a small regulated team {#ch51}

::: box-why
A medical device software team is usually small: a handful of engineers, a lead, and around them
a physicist, a firmware engineer, a test engineer, quality and regulatory specialists, someone
from the clinical side. Each person holds part of the system that nobody else holds, every
decision leaves a record, and a release waits for all of them. In such a team, how you estimate,
how you take part in a meeting, how you review and are reviewed, and how you disagree decide how
much of your work reaches a patient, and how soon. None of it is a talent. It is a set of habits,
most of them learnable in a few months, and the quality system gives some of them a structure
that other teams lack. This chapter teaches them to an engineer, not to a manager, and ends where
an engineer starts to become a technical lead.
:::

**A day in the life.** An engineer is asked how long the fix of a problem report will take. The
code is clear to them: about two days. They say "two days". Three weeks later the fix is merged.
The code did take two days. The change request, its impact analysis and the risk review took
four; the requirement's new test needed the bench, which was booked for a week; the review found
that a second item read the same counter, which meant another change; and the release record
needed the evidence again. Nobody had lied and nobody had been slow. The lead, who had told the
product manager "next week" on the strength of "two days", learned about the slip in the third
week, from the board of tickets. What was missing was not effort but three habits: an estimate
from the team's history rather than from the code, the parts of a regulated change named in it,
and a status that said "At risk" in the first week instead of nothing.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Describe the roles of a small medical device team and what each needs from an engineer.
2. Work with a lead: agree what done means, bring problems early with options, and use a one-to-one
   meeting for your own agenda.
3. Give an estimate as a range from the team's history, separate it from a commitment, and add up
   several tasks without adding their worst cases.
4. Take part in meetings that decide, and leave a record of decisions with reasons and actions
   with owners and dates.
5. Give review comments an author can act on, and receive review without defending yourself.
6. Disagree on evidence, escalate together, commit once a decision is taken, and know the
   exception: a safety concern is not settled by seniority.
7. Find knowledge that only one person holds, and spread it.
8. Name what changes on the way from engineer to technical lead, and take the first steps.

## Prerequisites and estimated time {.unnumbered}

Chapter 16 (change control, problem reports), Chapter 21 (review), Chapter 34 (the first 90
days), Chapter 36 (the team's workflow) and Chapter 50 (writing). Reading: about 2.5 hours.
Exercises: 4 hours. Milestone: 1 hour. If time is short, do Exercise 51.1.

## The shape of a small medtech team

The roles in a scanner's software team are fewer than the people, so most people hold several.
A typical team, and what each role needs from an engineer (assumption: confirm with team; the
roles and their names differ between companies, and the quality system's procedures say who may
approve what):

- **The software lead** plans the work, approves changes under the development plan, and answers
  for the software in audits. Needs: no surprises, early warning, and decisions prepared so that
  they can be taken quickly.
- **The system engineer or architect** owns the requirements across hardware and software. Needs:
  changes described by their effect on requirements and interfaces.
- **The physicist** owns the meaning of the numbers (Chapter 50). Needs: data, and questions
  before values change.
- **The firmware and hardware engineers** own the other side of every interface. Needs: the bytes,
  the times, the versions.
- **The test or verification engineer** owns the evidence that requirements are met. Needs:
  testable requirements and testable code, and time on the bench planned.
- **The quality and regulatory specialists** own the processes and the submissions. Needs: changes
  described by what they affect, early.
- **The product manager and the clinical specialist** own what the product is for. Needs: honest
  dates and scope, and the effect of a defect on the user.

In a team of eight, one person may be the software lead and the architect, another the test
engineer and the person who runs the releases. Knowing which hat someone is wearing when they ask
you something tells you what they need.

## Working with your lead

A lead is responsible for the team's results and cannot see most of the work. The habits that make
that easy are simple, and they matter more in the first year than any technical skill.

**Agree what done means before you start.** For a task in a regulated team, done usually includes
the change request, the tests that name their requirements, the documents that change with the
code, the review, and the evidence for the release record. Ask: "done means merged with its CR
and the trace updated, or also through the release checks?" The answer changes the estimate.

**No surprises.** Bad news early is a decision the lead can still make; bad news late is a problem
the lead has to explain. Say "At risk" the day you know (Chapter 50), with what would bring the
work back on track.

**Bring problems with options.** "The bench is booked until the 12th" is a problem; "The bench is
booked until the 12th. I can test on the simulator now and on the bench on the 12th, which keeps
the date with one risk, or wait and slip by a week. I suggest the first" is a decision the lead can
take in one minute.

**Time-box being stuck.** A new engineer often struggles alone for days with something a
colleague could explain in ten minutes, to avoid looking slow. Agree a rule with your lead, such
as: after two hours without progress, ask. Asking with what you tried and what you think is wrong
is not weakness; it is the cheapest way the team has to move.

**Use the one-to-one meeting for your agenda.** Many leads hold a regular one-to-one meeting with
each engineer. It is your meeting more than theirs: bring the decisions you need, the risks you
see, the feedback you want ("was my design note clear enough for the review?"), and the work you
would like to do next. A specific question gets specific feedback; "any feedback for me?" usually
gets "all good".

**Make the lead's commitments safe.** Your lead repeats your estimates to others. Give them in a
form that survives being repeated: a range, its assumptions, and what would change it.

## Estimates, commitments and plans

Three things are often confused, and most planning trouble comes from the confusion (McConnell,
in the further reading):

- An **estimate** is a prediction: how long the work will probably take, with its uncertainty.
- A **target** is what someone wants: the release date the product manager would like.
- A **commitment** is a promise: what the team agrees to deliver, by when.

An engineer gives estimates. A commitment is agreed with the lead after the estimate is known, and
if the target is earlier than the estimate allows, the conversation is about scope, people or
risk, not about a smaller estimate.

**Estimate from history, not from the code.** The planning fallacy is the well-documented habit
of estimating a task from its own details and ignoring how long similar tasks took (Kahneman and
Tversky; Flyvbjerg's reference class forecasting, in the further reading). The cure is the team's
own record: for past tasks, the ratio of the actual to the estimate. Scale a new estimate by the
median ratio for a likely duration, and by a high quantile for one you can commit to. Exercise 51.1
does it.

```{.python include="exercises/ch51/e1_estimates/solution/estimate.py" snippet="quantile"}
```

**Do not add worst cases.** Several tasks rarely all overrun at once. The 80th percentile of a
total is less than the sum of the tasks' 80th percentiles, and the way to compute it is to
simulate: draw an overrun for each task from the history, add, repeat, and read the quantile of
the totals. With the history of Exercise 51.1, ten tasks estimated at 27 days in all have a likely
total of 43.5 days and an 80th percentile of 49; adding the tasks' own 80th percentiles gives 54.
The difference is the padding nobody needed. The simulation assumes the tasks overrun
independently, which a shared cause, such as a bench that is booked or a reviewer who is away,
breaks; name those causes next to the estimate.

```{.python include="exercises/ch51/e1_estimates/solution/estimate.py" snippet="total"}
```

**Name the parts of a regulated change.** The code is often the smallest part. A change request
and its impact analysis, the risk review, the tests with their requirement tags, the documents
that change with the code, the review and its rework, the release evidence, and the waiting: for
a bench, a reviewer, a decision. Estimate them separately, and keep their history separately; the
ratio for the documents is usually the most surprising.

**Re-estimate, and say so.** An estimate made before the work starts is the least informed one the
team will have. When you learn something that changes it, say so the same day, with the new range.

## Meetings that decide

Meetings cost the time of everyone in them, and a small team cannot afford many. A meeting earns
its cost when it decides something that could not be decided in writing, or when people need to
hear each other to agree.

- **Purpose and agenda in advance.** "Decide whether a node loss stops the run" is a purpose;
  "discuss node loss" is not. A pre-read, a design note of Chapter 50, lets the meeting start at
  the decision instead of at the explanation.
- **Decisions with reasons, actions with owners and dates.** A decision without its reason is
  taken again when someone new asks why; an action without an owner is done by nobody. A decision
  that changes is a new decision that supersedes the old one, never an edit of it, so that the team
  can always say what was in force when. Exercise 51.2 checks a log of meeting notes for those
  three failures.

```{.python include="exercises/ch51/e2_decision_log/solution/decisions.py" snippet="check"}
```

- **The daily stand-up is for blockers.** A round of reports of yesterday's work is a status update
  read aloud. Ask instead: what is blocked, what is at risk, who needs whom today.
- **A design review is a quality record.** ISO 13485 asks for design and development reviews with
  representatives of the functions concerned, and records of their results and actions (clause
  7.3.5; Chapter 16). A team meeting that discusses a design is not one unless the procedure says
  it is. Know which meetings are records, and treat their minutes as such.
- **What belongs elsewhere.** A decision that is expensive to undo, or that changes a requirement,
  an interface, a format, a risk control or a class, goes to a decision record or a change request
  (Chapters 6 and 16); the meeting's note points to it.

## Giving and receiving review

Chapter 21 taught what to look for in a change and how to write a finding: one problem, one place,
a severity, what you observed and why it matters. The people side of review is as important, and
it runs both ways.

**As a reviewer.** Review soon: a change that waits two days for review blocks its author and
grows stale against the main branch. Comment on the code, never the author: "this loop reads `n`
without the lock" rather than "you forgot the lock". Say why for every blocking finding, with the
requirement, the checklist item or the problem report it rests on; a blocker without a reason is
an order. Leave out the words that tell the author they should not have needed the comment
("just", "obviously", "simply"): they add no information and they make the next review harder.
Ask real questions with a question mark, and let the author decide the minor findings. Say what
is good, specifically, when it is: a reviewer who only ever finds faults teaches authors to hide
their changes. Exercise 51.3 checks review comments for these failures.

```{.python include="exercises/ch51/e3_review_comments/solution/review.py" snippet="check"}
```

**As an author.** Make the review easy: a small change with one purpose, a description that says
what and why (Chapter 21), the tests that fail without it. Read each comment as information about
the code, not a judgment of you; thank the reviewer, and answer with a fix or a reason. If you
disagree, say why once, with evidence, and offer a way to settle it. If a comment is unclear, ask
what would satisfy the reviewer. And review your own diff before anyone else does: half of the
comments a reviewer would write, you can.

**Review across seniority.** A new engineer's review of a senior engineer's change is worth as much
as the other way round, and in a regulated team it is a record either way. Review the code, not
the author's reputation. A lead who asks a newcomer to review their change, and acts on the
comments, teaches the team more about review than any checklist.

## Disagreement

Engineers disagree, and a team that never does is either very lucky or not saying what it thinks.
Disagreement is useful when it is about evidence and ends in a decision.

**Disagree on evidence.** State what you think, why, and what would change your mind. Often the
two positions rest on different assumptions about the data, the load or the user, and naming the
assumption turns an argument into a measurement.

**Escalate together.** When two people cannot agree, write both options down together, each in
its best form, and take them to the person who decides. That is not a defeat; it is how decisions
are made in a team, and a decider who receives both options from both people can decide quickly.

**Disagree and commit.** Once a decision is taken by the person who may take it, carry it out
fully, even if you argued against it. Reopening it in every meeting, or carrying it out half-heartedly
to be proven right, costs the team more than the decision you disliked. If new evidence appears,
bring it, as evidence, to the person who decided.

**The exception: safety.** A concern that a change may harm a patient or an operator is not settled
by seniority, by a deadline or by a vote. If you believe a change creates a hazard or weakens a
risk control, do not commit to it quietly. Write it down: a problem report, or a question in the
change request's risk section, addressed to the risk manager, who owns the risk file (Chapter 15).
The quality system exists in part so that such a concern is recorded, evaluated and answered in
writing; using it is part of the job, not a breach of loyalty. In return, raise it as a concern
with your reasons, not as an accusation, and accept the evaluation when it is made, recorded and
reasoned, even if it is not yours.

**Psychological safety.** Teams in which people can raise problems without fear find more of them
(Edmondson, in the further reading), and in a medical device team the problems people do not raise
are the ones that reach patients. An engineer contributes to that every day: by thanking the person
who found a defect in their code, by not blaming in problem reports (Chapter 21), and by asking the
question everyone else was too embarrassed to ask.

::: box-mistakes
- **"Two days" from the code alone**, without the change request, the tests, the documents, the
  review and the waiting.
- **Going quiet when late.** The slip is noticed anyway, later, by someone else.
- **Struggling alone for days** to avoid looking slow.
- **A meeting without a decision**, or a decision without a reason, an owner or a date.
- **A blocker without a reason** in a review, and "just" in front of a suggestion.
- **Defending the code** instead of answering the comment.
- **Reopening a decision** without new evidence; or, the opposite failure, committing quietly to a
  change you believe is unsafe.
- **Being the only one who knows** an item, and treating that as job security.
:::

## Knowledge in a small team

In a team of five, it is common for an item to be understood by one person: the author of the
sorter, the person who wrote the update tool, the one engineer who has debugged the readout link on
the bench. The *bus factor* of an item is the fewest people who would have to leave before nobody
knew it; in a small team it is often one, and for some items it is the most serious risk the
team has.

The history shows where. Exercise 51.4 counts, for each software item, the commits of each author,
once per commit and item, leaving out mass commits and joining a person's aliases, and lists the
items one person carries.

```{.python include="exercises/ch51/e4_knowledge_map/solution/knowledge.py" snippet="shares"}
```

Run on MiniDAQ's own history, the map shows two names, the author's and the coding assistant's,
and a reader might conclude that every item is shared. It is not: an assistant keeps no knowledge
between sessions, so what it wrote is known by the person who directed and reviewed it, and by the
records. Map the assistant to that person and the map says what is true of a project with one
author: every item has a bus factor of one, and the project's insurance is its documents, its
tests and `HANDOFF.md` (Chapter 34). In a team, the remedies are ordinary and they work: a second
engineer as the author of the item's next changes with its owner as reviewer, the owner's
ten-minute description of the item (Chapter 34), and a problem report taken end to end by someone
new.

A map of commits is a poor measure of people. It does not see review, design, mentoring, the
debugging that ended in a one-line fix, or the person who keeps the release records. Use it to
find where knowledge is thin, never to rank colleagues.

## Toward technical lead

Many engineers in a scanner team become, after some years, its technical lead: the person who
owns the technical direction of the software, with or without people reporting to them. The roles
differ between companies (assumption: confirm with team; in some, the software lead of the
quality system is a manager, in others a senior engineer), but what changes on the way is similar.

**From code to system.** A lead's work is judged by the system's results and the team's, not by
their own commits. Much of their time goes to decisions, reviews, plans and other people's
questions. Engineers who become leads often find this hard; it helps to see the decisions and the
reviews as the work, not as interruptions of it.

**Deciding, and writing decisions down.** A lead decides more often and with less information than
an engineer, and is responsible for the decisions being recorded: a decision record for an
architecture choice (Chapter 6), a change request for a change to the product, a note for the
rest. The writing habits of Chapter 50 become the lead's main tool.

**Multiplying others.** A lead's best result is a team that does not need them for routine
decisions: reviews that find defects without them, newcomers who take over an item in 90 days,
knowledge spread so that no item has a bus factor of one.

**Planning and risk.** A lead turns estimates into plans and keeps the risks to the plan in view:
the bench, the reviewers, the release checks, the dependencies on firmware and on the physicists.

**In a regulated team, the lead is often the face of the software in audits**, approves changes
under the development plan, and owns parts of it. That is a reason to learn the quality system
well before it is your job.

W. Larson's book on staff engineers describes several shapes of the role, from the technical lead
of one team to the architect and the person who solves the hardest problems; C. Fournier's
describes the path through management. Both are in the further reading.

The first steps can be taken as an engineer, in roughly this order, and each leaves something a
lead would recognize:

1. Own an item (Chapter 34): be the person who can answer for it.
2. Run a release, or a large part of one, and fix what was hard about it.
3. Write the design note for a change others build on, and lead its review.
4. Bring a newcomer through their first 90 days.
5. Write the plan, with its estimates and risks, for a piece of work larger than your own.

::: box-regulated
- **Roles and authorities.** The development plan names who approves changes, who reviews and
  who releases (IEC 62304 clause 5.1; Chapter 14), and the quality system names who may sign
  (ISO 13485 clause 5.5.1). A lead's approval is a role in a procedure, not an opinion; an
  engineer should know who holds each role before they need it.
- **Competence and training.** ISO 13485 asks that the competence of people who affect product
  quality be determined, and training be provided and recorded (clause 6.2; Chapter 34). Reviewing
  a newcomer's first changes, and recording what they learned, is part of that.
- **Design reviews.** Reviews at planned stages, with representatives of the functions concerned,
  and records of their results and actions (ISO 13485 clause 7.3.5). Know which meetings are
  design reviews.
- **Dissent on safety.** A concern about a hazard is recorded and evaluated through problem reports
  and the risk management process (ISO 14971, Chapter 15), whoever raised it.
- **Records of this chapter.** The code review checklist, version 5: the labels of a finding with
  praise added, and how a disagreement on a finding is settled. `docs/writing-guide.md`: the form
  of meeting notes and of an estimate.
:::

::: box-askteam
1. Who holds each role of the development plan here (approve, review, release, risk), and who
   stands in for each?
2. What does "done" mean for a task in this team? Is it written down?
3. How are estimates made, and is there a history of estimates against actuals?
4. Which meetings are design reviews in the sense of the procedure, and where are their records?
5. Where are decisions recorded, and how is a decision changed?
6. How is a disagreement on a review finding settled, and who decides?
7. How do I raise a safety concern about a change, and who answers it?
8. Which items does only one person know? What is the plan for them?
9. What would I need to show to be considered for a technical lead's role here?
:::

## What this leaves out

Managing people: hiring, performance reviews, compensation, and the legal and ethical duties of a
manager. Remote and distributed teams, and teams across cultures and languages, where many of
these habits need more care, not less. Project management methods (Scrum, Kanban, stage-gate) and
how a quality system fits them, which depend on the company (assumption: confirm with team). And
career ladders, which differ in every company. The further reading has good starting points for
each.

## Exercises {.unnumbered}

**Exercise 51.1 (M): An estimate from your own history.** *Goal:* scale a new estimate by the
quantiles of the team's past ratios of actual to estimate, and simulate the total of several
tasks. *Starter:* `exercises/ch51/e1_estimates/starter/estimate.py`, which scales by the mean ratio
and adds the tasks' numbers. *Acceptance:* `tests/test_estimate.py` passes: ratios and refused
histories, nearest-rank quantiles, the range of one task in half days, and a total that is
reproducible with its seed, exact for a history without spread, and below the sum of the tasks'
80th percentiles. Then answer the README's questions on what a code-only estimate leaves out.
*Time:* 60 minutes.

**Exercise 51.2 (M): Decisions and actions that survive the meeting.** *Goal:* check meeting notes
for decisions without reasons, decisions taken again under their own ID, actions without an owner
or a date, overdue actions and stray DONE lines, and list the decisions in force. *Starter:*
`exercises/ch51/e2_decision_log/starter/decisions.py`, which only reports an action line without
"Owner:". *Acceptance:* `tests/test_decisions.py` passes for every message of the README, in
either order of the files, and with superseded decisions out of force. *Time:* 75 minutes.

**Exercise 51.3 (E): Review comments an author can act on.** *Goal:* parse review comments with the
checklist's labels, report blocking findings without a reason, belittling words, remarks about the
author and questions that order, and give the verdict. *Starter:*
`exercises/ch51/e3_review_comments/starter/review.py`, which checks nothing and blocks on any
comment. *Acceptance:* `tests/test_review.py` passes. Then rewrite the README's three comments.
*Time:* 40 minutes.

**Exercise 51.4 (M): Who else knows this item?** *Goal:* from the history, each item's authors with
their share of its commits, the bus factor, and the items one person carries. *Starter:*
`exercises/ch51/e4_knowledge_map/starter/knowledge.py`, which counts files and takes the first
prefix. *Acceptance:* `tests/test_knowledge.py` passes: a commit once per item, the longest prefix,
aliases, mass commits left out, the bus factor at exactly one half, and the items at risk. Then run
it on MiniDAQ and say what it can and cannot tell. *Time:* 60 minutes.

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

## Check yourself {.unnumbered}

1. Name four roles around a scanner's software team and what each needs from an engineer.
2. What does "done" include for a task in a regulated team, and why agree on it first?
3. How do you bring a problem to your lead so that it can be decided in a minute?
4. What is the difference between an estimate, a target and a commitment?
5. What is the planning fallacy, and how does the team's history correct it?
6. Why is the 80th percentile of a total less than the sum of the 80th percentiles? What does the
   simulation assume?
7. Name the parts of a regulated change that a code-only estimate leaves out.
8. What three things make a meeting's decisions and actions survive it? Why is a changed decision
   recorded as a new one?
9. Is every meeting about a design a design review? What makes one a record?
10. Give two habits of a reviewer and two of an author that make a review work.
11. What does "disagree and commit" mean, and when does it not apply?
12. How do you raise a safety concern about a change that has been approved?
13. What is an item's bus factor, and why does a map of commits overstate what a coding assistant
    knows?
14. Name three things that change on the way from engineer to technical lead, and two steps toward
    it you can take now.

## Summary {.unnumbered}

- A small medical device team has more roles than people; know who wears which hat, and what each
  role needs from you.
- With a lead: agree what done means, bring bad news early with options, time-box being stuck, and
  use the one-to-one for your agenda.
- An estimate is a range from the team's history; a commitment is agreed after it. The total of
  several tasks is simulated, not added from worst cases; with Exercise 51.1's history, 27 days of
  estimates have a likely 43.5 and an 80th percentile of 49, against 54 from the tasks' own. A
  regulated change has parts beyond the code; estimate them, and re-estimate aloud.
- A meeting earns its cost by deciding. Decisions have reasons, actions have owners and dates, a
  changed decision supersedes the old one, and design reviews are records.
- Review the code, not the author: a reason for every blocker, no belittling words, real
  questions, specific praise. As an author, make the change small and clear, and answer comments
  with fixes or reasons.
- Disagree on evidence, escalate together, and commit once decided; a safety concern is the
  exception, recorded as a problem report for the risk manager.
- Knowledge one person holds is a risk; the history shows where, and pairing, the item's short
  description and a problem report taken end to end spread it. A coding assistant holds no
  knowledge between sessions.
- The way to technical lead goes from code to system, through decisions written down, others
  multiplied, plans and risks; owning an item, running a release, leading a design review and
  bringing a newcomer through 90 days are the first steps.

## Further reading {.unnumbered}

- S. McConnell, *Software Estimation: Demystifying the Black Art*, Microsoft Press, 2006:
  estimates, targets and commitments, and the cone of uncertainty.
- D. Kahneman, *Thinking, Fast and Slow*, Farrar, Straus and Giroux, 2011, chapter 23 on the
  planning fallacy; B. Flyvbjerg, "From Nobel Prize to Project Management: Getting Risks Right",
  *Project Management Journal* 37(3), 2006, on reference class forecasting.
- A. C. Edmondson, *The Fearless Organization*, Wiley, 2018, on psychological safety.
- D. Stone and S. Heen, *Thanks for the Feedback*, Viking, 2014, on receiving feedback.
- R. Fisher, W. Ury and B. Patton, *Getting to Yes*, 3rd edition, Penguin, 2011, on disagreement
  that ends in agreement.
- Google, *Engineering Practices: Code Review Developer Guide*,
  <https://google.github.io/eng-practices>, for the reviewer's and the author's side.
- W. Larson, *Staff Engineer: Leadership Beyond the Management Track*, 2021; C. Fournier, *The
  Manager's Path*, O'Reilly, 2017.
- ISO 13485:2016, clauses 5.5.1 (responsibility and authority), 6.2 (human resources) and 7.3.5
  (design and development review); IEC 62304:2006+A1:2015, clause 5.1 (the development plan).
- `docs/code-review-checklist.md` and `docs/writing-guide.md` in the repository.
