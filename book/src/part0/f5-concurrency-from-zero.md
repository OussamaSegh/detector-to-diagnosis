```{=latex}
\setcounter{chapter}{4}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Concurrency from zero: threads, locks and waiting {#chf5}

::: box-why
MiniDAQ runs five threads in its pipeline, one in its control server, one in its list-mode sink
and more in its tools. Every one of them shares something with another: a queue, a counter, a
state. Concurrency bugs are the hardest bugs in this book to find, because the program is
right on almost every run, and wrong on the one that matters. This chapter starts from what a
thread is and ends with a thread pool, so that Chapter 3's memory model and lock-free channels
have solid ground under them.
:::

**A day in the life.** A test bench reports 4,999,812 coincidences for a run of a calibration
source whose count the team knows to be 5,000,000, to within its statistics. The next run gives
5,000,000 exactly. The count is kept by four worker threads that each add to one shared
integer. Nobody had looked at the code for a year, because "it works". Under ThreadSanitizer the
first unit test of the counter fails with a report that names the two lines. You will reproduce
that counter and fix it in Exercise F5.1.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Start, join and stop threads with `std::thread` and `std::jthread`, and pass data in and out
   of them safely.
2. Recognize a data race, explain why it is undefined behavior, and find it with
   ThreadSanitizer.
3. Protect shared state with mutexes and lock guards, and design a monitor class.
4. Make a thread wait for a condition with a condition variable, a semaphore, a latch or a
   barrier, and stop it with a stop token.
5. Explain the four conditions of a deadlock and prevent it with a lock order or
   `std::scoped_lock`.
6. Run work as tasks with futures and a thread pool, and say when the parallel algorithms and
   a first atomic are the right tool.

## Prerequisites and estimated time {.unnumbered}

Chapter F1 (classes, RAII, lambdas) and Chapter F2 (`std::optional`, move semantics). A machine
with at least two cores. Reading: about 3 hours. Exercises: 4 hours. Reading MiniDAQ: 1 hour.

## Threads

### The intuition

A thread is one line of execution: its own instruction pointer, its own registers and its own
stack, inside a process whose memory it shares with every other thread. Two threads can read
the same vector and write the same integer, and nothing stops them from doing it at the same
moment. That is the whole power of threads, and the whole danger: sharing costs nothing, so it
happens by accident.

### `std::thread` and `std::jthread`

A thread starts when its object is constructed, with a function and the arguments to call it
with. The arguments are *copied* into the thread; to pass a reference, say so with `std::ref`,
and make sure the object lives longer than the thread.

```cpp
std::vector<Single> batch = read_batch();
Histogram h;
std::thread t{fill_histogram, std::cref(batch), std::ref(h)};  // references, by request
t.join();                                                       // wait until it has finished
```

A `std::thread` that is still *joinable* (started and neither joined nor detached) when it is
destroyed calls `std::terminate`. `std::jthread` (C++20) joins in its destructor instead, and
carries a `std::stop_token` that the thread can poll to learn that it has been asked to stop:

```cpp
std::jthread worker{[&](std::stop_token st) {
  while (!st.stop_requested()) process(next_batch());
}};
// ... later, or when `worker` goes out of scope:
worker.request_stop();   // the destructor would do both: request_stop(), then join()
```

Use `std::jthread`. `detach()` lets a thread run on with nobody waiting for it: the program may
end while it is in the middle of a write, and every object it refers to may be destroyed under
it. In MiniDAQ, no thread is detached.

### Getting a result out

A thread function's return value is discarded. Results leave a thread through an object the
caller owns and reads only after `join` (as `h` above), or through a `std::future` (see "Tasks"
below). `join` is a synchronization point: everything the thread wrote before it ended is
visible to the thread that joined it.

## Data races

### A counter that loses increments

`++value` on a shared integer is three steps: load, add, store. Two threads that both load 41
both store 42, and one increment is gone. The window is a few nanoseconds wide, so the loss is
rare and depends on the machine, the load and the compiler. Exercise F5.1 widens the window
with a `yield` so that the loss shows on every run:

```{.cpp include="exercises/f5/e1_race_counter/starter/counter.hpp" snippet="race"}
```

### Why a race is undefined behavior

The standard calls two accesses to the same memory location, from different threads, at least
one of them a write, and not ordered by synchronization, a *data race*, and a program with one
has undefined behavior. This is not pedantry. Because a race is undefined, the compiler may
assume that no other thread changes a non-atomic variable, keep it in a register for a whole
loop and write it once at the end, or read it once and never again. A flag that one thread sets
and another polls in a loop may never be seen. The wrong total is the mild outcome.

### ThreadSanitizer

ThreadSanitizer (`-fsanitize=thread`, MiniDAQ's `tsan` preset) instruments every memory access
and every synchronization operation, and reports two accesses that no synchronization orders. It
finds the race on runs where the total happens to be right, and its report names both accesses
with their stacks and the threads that made them. Here is the starter of Exercise F5.1 under the
`tsan` preset, abridged:

```text
WARNING: ThreadSanitizer: data race (pid=25598)
  Read of size 8 at 0x7ffe25d7a9b0 by thread T2:
    #0 ex::LockedCounter::add() .../starter/counter.hpp:16:28
    #1 ...count_with_threads<ex::LockedCounter>(int, int)... test_counter.cpp:18:46
  Previous write of size 8 at 0x7ffe25d7a9b0 by thread T1:
    #0 ex::LockedCounter::add() .../starter/counter.hpp:18:12
  Location is stack of main thread.
  Thread T2 (tid=25603, running) created by main thread at: ...
```

The cost is a slowdown of 5 to 15 times and more memory, which is why it runs in CI and not in
the product. A race that a test does not exercise is not found: ThreadSanitizer sees the
schedule that happened, not every schedule that could.

## Mutual exclusion

### `std::mutex` and the lock guards

A mutex lets one thread at a time into a *critical section*. A thread that calls `lock()` while
another holds it waits until `unlock()`. The guards do the unlocking for you, on every path out
of the scope, exceptions included:

- `std::lock_guard`: locks in its constructor, unlocks in its destructor. The default.
- `std::unique_lock`: the same, and it can unlock early, lock again and be moved. A condition
  variable needs one.
- `std::scoped_lock`: locks several mutexes at once without deadlock (see "Deadlock").
- `std::shared_mutex` with `std::shared_lock`: many readers or one writer. Worth it only when
  reads are long and much more frequent than writes.

```{.cpp include="exercises/f5/e1_race_counter/solution/counter.hpp" snippet="locked"}
```

### Short critical sections and the monitor

Hold a lock for as little as possible: copy what you need, unlock, and then do the slow work.
Never call a function you do not control while holding a lock (a callback, a logger, a virtual
function), because it may take another lock or call back into your class; Chapter 6 tells how
that deadlocked MiniDAQ's state machine.

A *monitor* is a class whose state is reached only through member functions, each of which takes
the class's one private mutex. The callers never see a lock, so they cannot forget it. The
bounded queue of the next section is one; so is every class in MiniDAQ that more than one thread
calls.

::: box-mistakes
- Locking in the writer and not in the reader: the reader still races.
- A mutex per member when two members must change together: each is consistent, the pair is not.
- Returning a reference or a pointer to guarded data: the caller uses it after the lock is gone.
- `mutable` forgotten on the mutex, so that `const` member functions cannot lock it, and the
  lock is left out instead.
:::

## Waiting

### Condition variables

A consumer that finds a queue empty must wait until a producer has pushed. Polling in a loop
wastes a core; sleeping between polls adds latency. A `std::condition_variable` lets the
consumer sleep until another thread *notifies* it. The waiting side holds a `unique_lock`,
and `wait` releases it while sleeping and takes it again before returning:

```{.cpp include="exercises/f5/e2_blocking_queue/solution/bounded_queue.hpp" snippet="queue"}
```

Always wait with a *predicate*. `wait(lock, pred)` means `while (!pred()) wait(lock);`, and the
loop is necessary twice over: the standard allows *spurious* wake-ups with no notification, and
another consumer may have taken the item between the notification and the wake-up. A wait with
`if` instead of `while` is the classic concurrency bug, and it shows only under load.

The queue above has two condition variables, because producers and consumers wait for different
things. Its bound is the point: a stage that cannot keep up blocks its producer instead of using
all memory, and the pressure travels back to the source, which is where MiniDAQ decides whether
to block or to drop and count (Chapter 3).

### Semaphores, latches and barriers

C++20 added three simpler tools for common patterns.

- `std::counting_semaphore<N>`: a counter of permits. `acquire` takes one, waiting if none is
  left; `release` gives one back. It limits how many threads do something at once, for example
  four concurrent writes to a disk.
- `std::latch`: a one-shot countdown. Threads `count_down`, and `wait` returns when it reaches
  zero. MiniDAQ's pipeline uses one so that `start()` returns only when all five threads run.
- `std::barrier`: a reusable latch for phases. All threads arrive, an optional completion
  function runs, and all go on to the next phase together.

### Stop tokens

A thread that waits on a condition variable must also wake when it is asked to stop.
`std::condition_variable_any` has a `wait` overload that takes a `std::stop_token` and returns
when either the predicate holds or a stop was requested, so `jthread::request_stop()` wakes it.
The `close()` of the bounded queue is the same idea, built by hand: a flag under the lock and a
`notify_all`.

## Deadlock

### The four conditions

A deadlock is two or more threads each waiting for something another one holds. It needs four
conditions at once: *mutual exclusion* (a resource has one owner), *hold and wait* (a thread
waits while holding), *no preemption* (nobody can take a resource away) and a *circular wait*
(A waits for B, B for A). Remove any one and there is no deadlock.

### Lock order

The common case has two mutexes. Thread 1 takes `a` then wants `b`; thread 2 takes `b` then wants
`a`. If both take their first lock before either takes its second, both wait forever. The
program does not crash and does not log; it stops. The fix removes the circular wait: every
thread takes the mutexes in one global order (by a rank, by address), or takes them together:

```cpp
std::scoped_lock both{a.mu, b.mu};  // std::lock's algorithm: waits for one, tries the others
```

`std::scoped_lock` with several mutexes uses `std::lock`, which never waits for a mutex while it
holds another: it locks one, *tries* the rest, and if a try fails it releases everything and
starts again from the one that failed. That removes hold and wait.

### Found again: Chapter 6's inversion

A deadlock that needs two threads to interleave in one particular way may never happen in the
tests and happen weekly in the field. The way to find it is to check the *order* of the locks
rather than wait for a hang. ThreadSanitizer records, for each thread, which mutexes it held
when it took another, and reports a *lock-order inversion* when the graph of those orders has a
cycle, even if no run ever deadlocked. That is how MiniDAQ's state machine was caught
(Chapter 6). Exercise F5.4 gives you a small mutex that does the same check, so that its tests
can show a deadlock without hanging.

::: box-regulated
A deadlock in the acquisition is a hazard: the scanner stops recording while the patient lies in
it, with the tracer decaying. A risk analysis cannot rely on "it did not hang in testing". The
evidence MiniDAQ keeps for its concurrency is structural: the lock order is checked by
ThreadSanitizer on every change (the `tsan` job), the watchdog of Chapter 25 detects a stage
that stops making progress, and the tests that start threads say in a comment why they cannot
hang or flake (CAPA-0001, the `threads:` tags).
:::

## Tasks

### Futures and promises

A *task* is a piece of work whose result someone wants later. `std::promise<T>` is the writing
end: one thread calls `set_value` or `set_exception`. `std::future<T>` is the reading end:
`get()` waits for the value and returns it, or throws the exception. `std::packaged_task<R()>`
wraps a function so that calling it fills its future, and `std::async` runs a function and
returns its future.

`std::async` is convenient and treacherous. With the default policy the library may run the
function later, on the thread that calls `get()`, and the future that `std::async` returns waits
for the task in its destructor, so a discarded future makes the call synchronous. Pass
`std::launch::async` when you mean "on another thread", or use a pool.

### A thread pool

A pool starts a fixed number of threads once, and feeds them tasks through a queue. Starting a
thread costs tens of microseconds; handing a task to a waiting thread costs a lock and a
notification.

```{.cpp include="exercises/f5/e3_thread_pool/solution/thread_pool.hpp" snippet="submit"}
```

```{.cpp include="exercises/f5/e3_thread_pool/solution/thread_pool.hpp" snippet="work"}
```

MiniDAQ uses both models, for different work. The acquisition runs a fixed thread per stage,
each with its own priority and CPU (Chapter 4), connected by bounded single-producer,
single-consumer channels: its work never ends, and a pool would only add a queue and a wait to
every event. Reconstruction is a set of independent pieces of different sizes (subsets,
slices), which is what a pool, or OpenMP, is for.

## The parallel algorithms

C++17 gave most algorithms an *execution policy*: `std::sort(std::execution::par, v.begin(),
v.end())` may sort on several threads, `par_unseq` may also vectorize. The function you pass must
then be safe to call from several threads at once, and must not take locks under `par_unseq`.

What the policy does depends on the standard library. GCC's libstdc++ runs the parallel
policies on Intel's Threading Building Blocks (TBB) when its headers are installed, and on a
*serial* backend when they are not (`_GLIBCXX_USE_TBB_PAR_BACKEND` in its configuration): the
code compiles, runs and uses one thread. TBB is not an approved dependency of MiniDAQ, so the
book shows the policies here and measures parallel reconstruction with OpenMP in the part on
GPUs and parallel computing. If a `par` algorithm is no faster than the plain one, check the
backend before the algorithm.

## A first atomic

The counter of the first section needs no mutex at all. `std::atomic<T>` makes each operation on
the value indivisible, and `fetch_add` is one read-modify-write that no other thread can split:

```{.cpp include="exercises/f5/e1_race_counter/solution/counter.hpp" snippet="atomic"}
```

On x86 that is one `lock xadd` instruction, much cheaper than a mutex under contention, and it
can never deadlock. An atomic protects one value. When two values must change together (the
two stores of Exercise F5.4), a mutex is the tool.

The argument `std::memory_order_relaxed` says that this counter orders nothing else: no thread
reads other memory because of the value it sees. When one thread *publishes* data and another
reads it after seeing a flag, the flag needs release and acquire ordering. That is Chapter 3's
memory model, and the lock-free channels of MiniDAQ's pipeline are built on it.

::: box-askteam
Ask which classes in the code base are called from more than one thread, and how the team marks
them. Ask whether the `tsan` job is required for every merge, what the team does with a
ThreadSanitizer report it believes is wrong (a suppression file needs a reason), and whether
anyone has ever seen the acquisition hang.
:::

## Worked example: a queue that loses its consumer

A first version of a queue between the decoder and the sorter waits like this:

```cpp
std::optional<Batch> pop() {
  std::unique_lock lock{mu_};
  if (items_.empty()) cv_.wait(lock);  // wait for a push
  Batch b = std::move(items_.front());
  items_.pop_front();
  return b;
}
```

1. **It passes its tests.** One producer, one consumer, the consumer always woken by a push.
2. **It crashes under load.** With two consumers, a push notifies one; before it runs, the other,
   which was not waiting, takes the item. The woken consumer returns from `wait` to an empty
   queue and calls `front()` on it: undefined behavior. A spurious wake-up does the same with
   one consumer.
3. **Make the wait a loop.** `cv_.wait(lock, [&] { return !items_.empty(); })` checks the
   condition again after every wake-up.
4. **Add the shutdown.** The consumer must also wake when the producer is done: a `closed_` flag in
   the predicate, `close()` sets it and calls `notify_all`, and `pop` returns `std::nullopt`
   when the queue is closed and empty.
5. **Add the bound.** A second condition variable for "not full", so that a slow sorter slows the
   decoder down instead of using all memory.
6. **Verify.** A stress test with several producers and consumers checks that every item arrives
   exactly once and the bound holds, and it runs under ThreadSanitizer in CI. That is Exercise
   F5.2.

## Exercises {.unnumbered}

**Exercise F5.1 (E): A race, found with ThreadSanitizer and fixed two ways.** *Goal:* run a
counter shared by four threads under the `tsan` preset, read the report, and fix it with a mutex
and with an atomic. *Starter:* `exercises/f5/e1_race_counter/`. *Acceptance:*
`tests/test_counter.cpp`: four threads of 20,000 hits give 80,000 with both counters, and
ThreadSanitizer reports nothing. *Time:* 30 minutes.

**Exercise F5.2 (M): A bounded blocking queue.** *Goal:* write the queue of the worked example
with two condition variables, a bound and `close()`. *Starter:*
`exercises/f5/e2_blocking_queue/`. *Acceptance:* `tests/test_bounded_queue.cpp`, including a
stress test of four producers and four consumers through a queue of 8. *Time:* 60 minutes.

**Exercise F5.3 (M): A thread pool with futures.** *Goal:* start a fixed number of workers that
take tasks from a queue, return results and exceptions through futures, and finish queued work
before the destructor returns. *Starter:* `exercises/f5/e3_thread_pool/`. *Acceptance:*
`tests/test_thread_pool.cpp`. *Time:* 90 minutes.

**Exercise F5.4 (A): A deadlock under one schedule only.** *Goal:* audit a recorded change that
moves events between two stores under both stores' locks, find the lock-order inversion, write
the findings in `REVIEW.md` and fix it. *Starter:* `exercises/f5/e4_audit_deadlock/`
(`CHANGE.md` holds the change). *Acceptance:* `tests/test_stores.cpp`, whose `CheckedMutex`
reports the inversion without any thread having to hang. *Time:* 45 minutes.

## Reading MiniDAQ {.unnumbered}

1. **`minidaq/include/minidaq/pipeline/acquisition_pipeline.hpp`.** How many threads does the
   pipeline start, of which type, and where are they joined? Find the `std::latch` and say what
   `start()` would return too early without it. Find the `std::stop_token` that each stage
   receives.
2. **`minidaq/include/minidaq/pipeline/channel.hpp`.** Compare the `Channel` with your
   `BoundedQueue`: how many producers and consumers may it have, what does it allocate after
   construction, and what does a full channel do? Note the questions it raises about memory
   order; Chapter 3 answers them.
3. **`minidaq/include/minidaq/control/listmode_sink.hpp`.** Find the two condition variables.
   Which thread waits on each, for what, and which thread notifies it?
4. **`minidaq/src/control/acquisition_state.cpp`, `apply` and `apply_locked`.** Read it with Chapter 6's account of
   the lock-order inversion. Which lock is held when the listener is called, and how does the
   ticket keep the listener calls in order without holding the state lock?

Then read Chapter 3's introduction and its section on the memory model.

## Check yourself {.unnumbered}

1. What does a thread share with the other threads of its process, and what is its own?
2. What happens when a joinable `std::thread` is destroyed, and what does `std::jthread` do
   instead?
3. Why is `detach()` almost always wrong?
4. Why can `++count` on a shared `int` lose increments, and why is the program's behavior then
   undefined, not just its total wrong?
5. What does ThreadSanitizer report, and what can it miss?
6. When do you need `std::unique_lock` instead of `std::lock_guard`?
7. Why must a condition variable's wait use a predicate?
8. Name the four conditions of a deadlock, and say which one a global lock order removes.
9. How does `std::scoped_lock` lock two mutexes without deadlock?
10. Why does the future returned by `std::async` make some code synchronous?
11. Why does MiniDAQ's acquisition use fixed threads and its reconstruction a pool?
12. What does `std::execution::par` do with GCC when TBB is not installed?
13. When is a `std::atomic` enough, and when do you need a mutex?

## Summary {.unnumbered}

- A thread shares its process's memory. Use `std::jthread`, pass references explicitly, never
  detach, and read results only after `join` or through a future.
- A data race is undefined behavior. ThreadSanitizer finds the races that a test exercises.
- A mutex makes a critical section; a lock guard releases it on every path. Keep critical
  sections short, call nothing unknown inside them, and hide the lock in a monitor class.
- Wait with a condition variable and a predicate. Semaphores, latches, barriers and stop tokens
  cover the common patterns.
- A deadlock needs a circular wait. Take locks in one order, or together with
  `std::scoped_lock`, and check the order rather than wait for a hang.
- Tasks return results and exceptions through futures; a pool runs them on fixed threads.
- An atomic protects one value without a lock; the memory model of Chapter 3 says what it orders.

## Further reading {.unnumbered}

- Anthony Williams, *C++ Concurrency in Action*, 2nd edition, Manning, 2019. Everything in this
  chapter, and Chapter 3's memory model, in depth.
- Herb Sutter, "Effective Concurrency" columns, collected at <https://herbsutter.com>. Short
  essays on locks, queues and the cost of sharing.
- The ThreadSanitizer manual, <https://clang.llvm.org/docs/ThreadSanitizer.html>.
- Cppreference, "Thread support library",
  <https://en.cppreference.com/w/cpp/thread>.

```{=latex}
\setcounter{chapter}{0}
\renewcommand{\thechapter}{\arabic{chapter}}
\renewcommand{\theHchapter}{\arabic{chapter}}
```
