# Exercise 43.3 (M): The lock order, checked from a trace

**Goal.** ADR 0047 fixes the lock order of MiniDAQ's fault path: the service's mutex, then the
state machine's, then the event bus's, then a subscription's. A change that takes them in another
order can deadlock, rarely, under load, long after its review. Check a recorded trace of lock
operations against the declared order, and find the cycles that can deadlock even where no
declared order exists.

**Time.** 2 hours.

**What to write** (`locks.py`). A trace is a list of `(thread, op, lock)`, `op` being
`"acquire"` or `"release"`, in the order they happened:
- `edges(trace)`: the set of `(held, acquired)` pairs: a thread acquired `acquired` while it held
  `held`, for every lock it held at that moment;
- `violations(trace, order)`: the edges `(held, acquired)`, sorted, in which both locks are in the
  declared `order` and `acquired` comes before `held` in it;
- `cycles(trace)`: every cycle of the graph of `edges`, each as a list of locks that starts at its
  smallest name, sorted, without repeats. A cycle needs no single thread to close it: two
  threads that take two locks in opposite orders, even at different times, can deadlock.

**Starter.** `starter/locks.py` ignores releases, and looks for a reversed pair within one
thread only.

**Acceptance** (`tests/test_locks.py`): the fault path's trace in the declared order is clean; a
publish under a subscription's lock that then takes the bus's lock is a violation; two threads in
opposite orders, at different times, are a cycle; a lock released before the next is acquired
makes no edge; a cycle of three locks over three threads.
