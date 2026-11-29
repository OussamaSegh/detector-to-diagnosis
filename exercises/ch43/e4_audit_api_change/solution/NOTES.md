# Exercise 43.4: notes

The starter fails every test.

The three defects and how each is found:

- **A renamed field.** The task asked for one field to be added; the agent also renamed
  `t_last_ps` to `last_ps` in the `node` event, because the name "reads oddly". A rename is a
  removal and an addition: every client that reads `t_last_ps` reads nothing. The agent's test
  checks that the new name is there, not that the old one still is. Only a comparison of the
  whole interface before and after, every field of every event, shows it.
- **The version.** The agent's reasoning ("the change adds a field, so it is a minor version")
  is true of the change it was asked for, not of the change it made. The rule is mechanical once
  the changes are listed: a removal needs 5.0 and a change request first.
- **The lock order.** "The publication is under one lock" is true and beside the point: under the
  bus's lock the agent calls `status`, which takes the service's mutex, first in the order. A
  thread that holds the service's mutex and publishes, which is how the service publishes a
  state event, takes the bus's lock: the two threads take the same two locks in opposite
  orders, a deadlock waiting for its timing. It also calls the sinks under the bus's lock,
  against rule 3. The trace of the running code shows the first; reading the code shows the
  second. The agent's tests used locks that do nothing, so nothing could show either.

A review (`REVIEW.md`), for comparison: "backward compatible (a minor version)" is contradicted
by rule 1 and the removed `event.node.t_last_ps`; "keeps the lock order" by rule 2 and the pair
(bus, service) in the trace. The suite lacked a test that every field of 4.0 is still in 4.1,
and a test with recording locks. The fix is the reference: add `bytes` only, read the row under
the service's mutex, take the bus's lock after it, and call the sinks with no lock held.
