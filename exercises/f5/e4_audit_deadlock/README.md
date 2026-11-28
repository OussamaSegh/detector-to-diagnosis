# Exercise F5.4 (A): A deadlock under one schedule only

**Goal.** Audit the recorded change in `CHANGE.md`: a coding assistant wrote `move_events`, which
moves events between two stores under both stores' locks, and said that a stress test with two
threads passed. Find what is wrong before you run anything, write your findings in `REVIEW.md`
(each finding: what, where, the schedule that shows it, the fix), then fix `starter/stores.hpp`
until the acceptance tests pass.

**Time.** 45 minutes.

**Acceptance tests** (`tests/test_stores.cpp`). The stores use `CheckedMutex`
(`checked_mutex.hpp`), which records in which order each thread takes mutexes and counts a
cycle as a lock-order inversion, as ThreadSanitizer does. No test needs to hang to find the
deadlock:
- events are moved, and moving a store to itself changes nothing (and does not lock one mutex
  twice);
- moving a to b and then b to a records no inversion;
- only then, two threads moving in opposite directions keep every event.

**What to look for.** Two threads, one calling `move_events(a, b)` and the other
`move_events(b, a)`. Write down the order in which each takes the locks, and find the moment at
which both wait for ever.
