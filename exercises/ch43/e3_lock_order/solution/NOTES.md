# Exercise 43.3: notes

The starter fails four of the five tests: without releases it sees edges that were never there,
and its cycles are those one thread closes by itself, which a deadlock does not need.

Design choices:

- **Edges from every held lock.** A thread that holds A and B and takes C has ordered A before C as
  well as B before C; the last lock alone is not enough.
- **The order is a check of the declared locks only.** A lock outside it (the sink's) may be in a
  cycle, which `cycles` finds; deciding where it belongs in the order is a decision for the ADR,
  not for the check.
- **A cycle is a possibility, not an observation.** The trace shows each thread's order on its own;
  the deadlock needs the threads to interleave, which the run that recorded the trace may never
  have done. This is the point: ThreadSanitizer's lock-order check reports exactly such cycles
  ("lock-order-inversion"), from one run in which nothing hung.
- MiniDAQ's tsan preset runs the service's fault tests with that check; ADR 0047 is what it is
  checked against.
