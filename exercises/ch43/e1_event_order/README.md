# Exercise 43.1 (E): The guarantees of an event stream, as a check

**Goal.** ADR 0047 states what a client of control API 4.0 may rely on. Write the check of a
client's received lines against those guarantees, so that a test of the server, or a client
in the field, can tell when one is broken.

**Time.** 1 hour.

**What to write** (`order.py`): `check(lines)`, for the parsed JSON lines one client received in
order, returns a list of `(index, rule)` for each line that breaks a rule:
- `"sequence"`: an event's `seq` is not greater than every `seq` before it;
- `"after response"`: an event whose `seq` is at most the `seq` of a response the client already
  read (a response carries the `seq` of the last event before it: its events come first);
- `"integrity first"`: a `state` event that leaves `stopping` (its `from` is `"stopping"`) for
  the state after a run, with no `integrity` event for its `run_id` before it;
- `"lost"`: an `events_lost` line whose `last_seq` is not greater than every `seq` before it.

Events have `event` and `seq`; responses have `id` and `seq`. Anything else is ignored.

**Starter.** `starter/order.py` checks only that the events' sequence numbers increase.

**Acceptance** (`tests/test_order.py`): a correct stream of one run passes; each guarantee broken
alone is reported at its line.
