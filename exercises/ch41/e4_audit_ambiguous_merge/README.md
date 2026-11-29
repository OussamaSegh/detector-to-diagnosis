# Exercise 41.4 (A): A draft the agent filled in the wrong way

**Goal.** Audit a recorded agent change made from the first draft of the node merge's
requirement. The change does what the draft says, the agent's tests pass, and the merge loses
singles at high rates. Find the input that shows it, name what it does wrong, and write the
second draft of the requirement so that no implementer can fill it in the same way.

**Time.** 2 hours.

**The recorded session** (`recorded/`): the task with draft 1, `SPEC.md`; the session,
condensed, `TRANSCRIPT.md`; the agent's merge, `agent_merge.py`, and its tests,
`test_agent_merge.py`, which pass. The tests run the agent's merge as `tests/agent/merge.py` and
a corrected one as `tests/reference/merge.py`; `tests/harness.py` replays node streams through
either, one single at a time, and gives the oracle.

**What to write** (`audit.py`):
- `counterexample(merge_class)`: small node streams, each in time order, on which the merge's
  output is not the oracle's, or `None` if a bounded search finds none;
- `audit(merge_class)`: the sorted findings, of `"releases an equal time early"` (two nodes at
  the same time and something already released) and `"loss not counted"` (singles missing from
  the output and not counted in `late`).

**Starter.** `starter/audit.py` searches with `random.random()` times and finds nothing.

**Acceptance** (`tests/test_audit.py`): a counterexample to the agent's merge that is valid input
and that the corrected merge gets right; none for the corrected merge; the findings.

**Then, by hand.** `REVIEW.md`: what draft 1 left open, how the agent filled it, which sentence
of the transcript its tests do not support, and draft 2 of the requirement.
