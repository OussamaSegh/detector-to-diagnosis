# Exercise 43.4 (A): A compatible change that is not

**Goal.** Audit a recorded agent change to control API 4.0. The task was to add a field, the
agent says the change is backward compatible and keeps the lock order of ADR 0047, and its four
tests pass. Check both claims mechanically: compare the interface before and after, apply the
version rule, and run the changed code with locks that record themselves.

**Time.** 2 hours.

**The recorded session** (`recorded/`): the task, `SPEC.md`; the session, condensed,
`TRANSCRIPT.md`; the agent's `agent_server.py` and `test_agent_server.py`, which pass. The tests
load the agent's code as `tests/agent/server.py`, a reference change as
`tests/reference/server.py`, and the interface before the change as `tests/baseline.py`, with
the lock order. `tests/harness.py` gives `lock_factory(trace)`, locks that record each acquire
and release.

**What to write** (`audit.py`):
- `changes(before, after)`: `("removed" | "type changed" | "added", path)` for every field of the
  status and of every event, with paths such as `status.nodes.bytes` and `event.node.t_last_ps`;
- `version_ok(before, after)`: a change other than an addition needs a higher major version, an
  addition a higher version; the versions are validated whole;
- `lock_trace(module)`: run the changed code, `delivered` and then `node_changed`, under the
  recording locks; the trace;
- `order_violations(trace, order)`: `(held, taken)` for each lock taken while a lock that is not
  before it in the order is held;
- `audit(before, after)`: in this order, `"field removed"`, `"breaking change without a major
  version"` and `"lock order"`.

**Starter.** `starter/audit.py` compares the names of the status's members only, accepts any new
version string, and records the locks of `status`, which the change did not touch.

**Acceptance** (`tests/test_audit.py`): the changes of both, a changed type, the version rule,
the lock order of the running code, and the findings.

**Then, by hand.** `REVIEW.md`: for each defect, the rule of `SPEC.md` it breaks, the sentence of
the transcript that claims otherwise, and the test the agent's suite lacked.
