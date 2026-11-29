# Exercise 43.1: notes

The starter fails three of the five tests: it reads the sequence and nothing else, and raises
on an `events_lost` line, which has no `seq`.

Design choices:

- **Each guarantee of the ADR is one rule of the check, with its name.** A client author reads
  the ADR; a test reads the check; both say the same things.
- **Gaps are not errors.** One sequence numbers every event of the server, whatever its kind, so
  a client of some kinds sees gaps (43 after 41 above). Only going back is an error.
- **A response carries a sequence number** so that "a response comes after its events" is
  checkable by a client: an event numbered at or below a response it has already read arrived
  too late. MiniDAQ's server writes a client's pending events before each response
  (`ControlServer.AResponseFollowsTheEventsItsCommandCaused`).
- **The verdict before the state** is what lets `minidaq_ctl wait configured` print the run's
  verdict with the state it waited for, without a second request that could race the next run.
- A guarantee that cannot be checked from the stream (that nothing is missed between the
  snapshot and the first event) needs a test of the server, not a check of the client.
