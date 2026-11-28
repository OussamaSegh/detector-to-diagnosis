# Notes on the solution (and the review)

**Finding 1, the severe one: opposite lock orders deadlock.** Thread 1 calls
`move_events(a, b)` and takes `a`; thread 2 calls `move_events(b, a)` and takes `b`. Each now
waits for the lock the other holds, and neither ever releases its own. The acquisition stops
writing, and nothing reports an error. Fix: take both locks with `std::scoped_lock`, which uses
`std::lock`'s deadlock-avoidance algorithm, or always lock in one global order (by address or by
ring number).

**Finding 2: a store moved to itself.** `move_events(a, a)` locks `a`'s mutex twice on one thread,
which is undefined behavior for `std::mutex` and in practice hangs at once. Fix: return 0 first.

**Finding 3: the evidence.** The stress test did one direction after the other in each thread,
and passed because the two threads rarely held one lock each at the same instant. A deadlock that
needs one schedule in a million shows in the field, on the machine with the most cores, under the
highest load. The test must show that the *order* is safe, not that a hang did not happen this
time: that is what `CheckedMutex` and ThreadSanitizer's lock-order check do.

**The four conditions.** A deadlock needs mutual exclusion, hold and wait, no preemption, and a
circular wait. A fixed lock order removes the circular wait; `std::lock` removes hold and wait
(it never waits while holding: it tries, and releases on failure).
