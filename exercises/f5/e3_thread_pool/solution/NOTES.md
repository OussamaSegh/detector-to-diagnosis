# Notes on the solution

**The shape.** A queue of `std::function<void()>`, a mutex, one condition variable, a `stopping`
flag and `n` threads that loop: wait for a task or for stopping, take one, run it without the
lock. The worker returns only when it is stopping *and* the queue is empty, so the destructor
finishes the queued work.

**Futures.** `std::packaged_task` stores the function's result, or the exception it threw, in its
shared state; the caller's `future::get()` waits for it and returns it or throws it. Nothing in
the pool has to catch anything, and a failing task does not end its worker.

**Member order.** `workers_` is declared last, so the threads start after the mutex, the queue
and the condition variable exist. Members are destroyed in reverse order, so even without the
explicit `workers_.clear()` the threads would be joined before the members they use go away.

**Why MiniDAQ's acquisition does not use a pool.** Its stages run forever, each on its own thread
with its own priority and CPU (Chapter 4), and a pool would add a queue and a wait to every
event. Reconstruction is the opposite: many independent pieces of work of different sizes, which
is what a pool (or OpenMP) is for.

**`std::async`.** It returns a future too, but the policy `std::launch::async | deferred` lets the
library run the task lazily on the caller's thread, and the future of `std::async` blocks in its
destructor. A pool says exactly where work runs.
