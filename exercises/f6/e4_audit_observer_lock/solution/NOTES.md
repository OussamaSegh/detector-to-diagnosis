# Notes on the solution (and the review)

**Finding 1, the severe one: a callback that calls the bus deadlocks.** `publish` holds `mu_`
while it calls the subscriber; the subscriber calls `unsubscribe`, `subscribe` or `publish`,
each of which locks `mu_` again on the same thread. A `std::mutex` locked twice by one thread is
undefined behavior and in practice hangs: the acquisition stops pushing events, and the thread
that published (the state machine's) never returns. The specification asks for exactly these
calls. Input: the one-event client of the specification. Fix: copy the list under the lock and
call without it.

**Finding 2: unknown code under a lock.** Even a callback that never calls back runs with the
bus locked: a slow client (a network write, a full queue) blocks every `subscribe` from every
other thread, and a callback that takes another lock creates a lock-order edge the bus cannot
see. This is the deadlock of Chapter 6, where the state machine called its listener under its
own mutex.

**Finding 3: the evidence.** Two subscribers that never touch the bus test none of the cases the
specification lists.

**The cost of the fix.** A callback may now run after `unsubscribe` returned on another thread
(it was in a snapshot taken before). The solution narrows that window by checking again before
each call, but cannot close it without calling under a lock. A subscriber that must not be
called after it is destroyed holds a `std::weak_ptr` to itself, or the bus waits for running
callbacks in `unsubscribe`. Say which guarantee you give, in the interface's comment.
