# Notes on the solution

**A monitor.** The queue's state (the items and the `closed` flag) is touched only with the
mutex held, and every public function is one critical section. Callers never see the lock.

**Two condition variables.** Producers wait for "not full", consumers for "not empty". With one,
a `notify_one` meant for a consumer could wake a producer that goes back to sleep, and the
consumer never wakes.

**The predicate.** `wait(lock, pred)` is `while (!pred()) wait(lock);`. It handles spurious
wake-ups (allowed by the standard), and the case where another thread took the item between the
notification and the wake-up. A wait with `if` instead of `while` is the classic bug.

**`close`.** It is how a pipeline shuts down: the producer closes, consumers drain what is left
and then see "closed and empty". It uses `notify_all`, because every waiting thread must
re-check.

**Notify after unlocking.** The woken thread needs the mutex at once; notifying after `unlock`
spares it waking up only to wait for the lock. Both orders are correct.

**Back-pressure.** The bound is the point: a stage that cannot keep up slows its producer down
instead of using all memory. Chapter 11 measures what happens to a queue at its limit.
