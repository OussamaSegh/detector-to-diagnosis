# Exercise F5.3 (M): A thread pool with futures

**Goal.** `ThreadPool` runs tasks on a fixed number of threads and returns a `std::future` for
each result. The starter runs each task on the caller's thread before `submit` returns. Start
`threads` workers that take tasks from a queue, store results and exceptions in the futures, and
finish every queued task before the destructor returns.

**Time.** 90 minutes.

**Acceptance tests** (`tests/test_thread_pool.cpp`):
- 100 results come back through their futures;
- an exception thrown by a task is thrown again by `get()`, and the worker survives;
- tasks run on at most `threads` threads, none of them the caller's;
- four tasks that each wait for the others all finish on a pool of four;
- the destructor runs every task that was submitted.

**Hint.** `std::packaged_task<R()>` turns a function into a task with a future. It is move-only,
and `std::function` needs a copyable target, so put it in a `std::shared_ptr`. Run the task
outside the lock.
