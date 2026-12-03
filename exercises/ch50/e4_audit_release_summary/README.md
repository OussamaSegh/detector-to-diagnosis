# Exercise 50.4 (A): Audit an agent's release status

**Goal.** A coding agent was asked to write the status of a release candidate for the release
meeting from the release checks' results and the soak's evidence. Its test passes and its
summary is fluent. Review what the status would tell the meeting, find what it hides, and
correct it. A status that is wrong in the reassuring direction is worse than none: the meeting
decides on it.

**Time.** 45 minutes.

**Starter.** `starter/`: the change as the agent left it (`summary.py`), with its task and its
summary in `AGENT_CHANGE.md`.

**Acceptance** (`tests/test_summary.py`):

- the agent's own test still passes: when every check passed and the soak is within its limits,
  the headline is `Done: all N checks passed.`;
- a check that was skipped or did not run is not a pass: the release is `At risk`, with the
  checks named; a failure comes first and makes it `Blocked`;
- every failed check is named, however many there are;
- the soak line states the duration in the evidence; a soak shorter than required is a risk, one
  over its limit of slow intervals blocks the release, and a soak without evidence is said to have
  none.

**Then** write the review in `NOTES.md`, one finding for each thing the status would have told the
meeting wrongly, each with its severity as the code review checklist (section 7) defines it.
Which of MiniDAQ's problem reports did the same thing in another tool?
