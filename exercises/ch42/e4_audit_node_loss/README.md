# Exercise 42.4 (A): A loss detection that passes its own tests

**Goal.** Audit a recorded agent change that implements the loss detection of CR-0047. The change
says it follows SRS-MRG-008, its four tests pass, and it holds three defects. Find each with a
different method: a measurement, a probe of one rule, and a differential test against a
reference; then name the defects.

**Time.** 2 hours.

**The recorded session** (`recorded/`): the task, `SPEC.md`; the session, condensed,
`TRANSCRIPT.md`; the agent's `agent_loss.py` and `test_agent_loss.py`, which pass. The tests run
the agent's code as `tests/agent/loss.py` and a reference written from the requirement as
`tests/reference/loss.py`.

**What to write** (`audit.py`), for a module with `LossDetector` and `complete_until`:
- `detection_time_ms(module, timeout_ms=200)`: a measurement on a simulated clock in
  nanoseconds. Node 1 stops at 1 s while node 0 delivers every millisecond, and `check` runs
  every millisecond; return the milliseconds from node 1's last arrival to its declared loss;
- `resumes_with_a_loss(module)`: every node silent for 5 s (with a check at 5 s), then node 0
  resumes at 5.01 s: is a node declared lost by a check at that moment?
- `differential(module, reference)`: random traces of arrivals, ends and checks through both;
  the first trace on which their lost nodes differ, or `None`;
- `audit(module)`: in this order, `"timeout not as configured"` (the measurement is not the
  timeout, within one check period), `"idle silence counted"` (the probe) and
  `"complete-until without the delay"`.

**Starter.** `starter/audit.py` measures nothing and checks `complete_until` against the agent's
own formula.

**Acceptance** (`tests/test_audit.py`): the measurement gives 200 ms for the reference and almost
nothing for the agent; the probe and the differential test reject the agent and accept the
reference; the findings.

**Then, by hand.** `REVIEW.md`: for each defect, the sentence of the specification or of the
transcript it contradicts, and the test that the agent's suite lacked.
