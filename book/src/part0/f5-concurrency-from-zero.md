```{=latex}
\setcounter{chapter}{4}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Concurrency from zero: threads, locks and waiting {#chf5}

::: box-why
MiniDAQ runs five threads in its pipeline, one in its control server and one in its list-mode sink,
each sharing something with another. Concurrency bugs are right on almost every run and wrong on the
one that matters. A bench reported 4,999,812 coincidences for a source known to give 5,000,000; the
next run gave 5,000,000 exactly. Four worker threads each added to one shared integer, unread for a
year because "it works". Under ThreadSanitizer the counter's first unit test fails, naming the two
lines. You fix it in Exercise F5.1.
:::

**Before you start.** Chapter F1 (classes, RAII, lambdas) and Chapter F2 (`std::optional`, move
semantics). A machine with at least two cores. Reading: about 4 hours. Exercises: 4 hours. Reading
MiniDAQ: 1 hour.

## Threads

### The intuition

A thread is one line of execution, with its own registers and stack, inside a process whose
memory all its threads share. Sharing costs nothing, so it happens by accident: nothing stops two
threads from writing the same integer at the same moment.

### `std::thread` and `std::jthread`

A thread starts when its object is constructed, with a function and its arguments. The arguments
are *copied*; to pass a reference, use `std::ref`, and make sure the object outlives the
thread.

```cpp
std::vector<Single> batch = read_batch();
Histogram h;
std::thread t{fill_histogram, std::cref(batch), std::ref(h)};  // references, by request
t.join();                                                       // wait until it has finished
```

A `std::thread` destroyed while still *joinable* (neither joined nor detached) calls
`std::terminate`. `std::jthread` (C++20) joins in its destructor instead, and carries a
`std::stop_token` the thread can poll to learn it has been asked to stop:

```cpp
std::jthread worker{[&](std::stop_token st) {
  while (!st.stop_requested()) process(next_batch());
}};
// ... later, or when `worker` goes out of scope:
worker.request_stop();   // the destructor would do both: request_stop(), then join()
```

Use `std::jthread`. `detach()` lets a thread run on with nobody waiting, while the objects it uses
are destroyed under it; in MiniDAQ, no thread is detached.

### Getting a result out

A thread function's return value is discarded. Results leave through an object the caller reads
after `join` (as `h` above), or through a `std::future` ("Tasks" below). `join` synchronizes:
everything the thread wrote is visible to the thread that joined it.

### What the scheduler does with your threads

With more runnable threads than cores, the scheduler gives each a turn of a few milliseconds.
*Parallelism* is two threads running at the same instant; *concurrency* is two threads whose
lifetimes overlap. Every bug in this chapter needs only concurrency, so a program wrong on four
cores is wrong on one.

The rule to reason with: **between any two steps of one thread, any number of steps of any other
thread may happen.** A thousand passing runs show a thousand orders out of an astronomical number,
so testing alone cannot make concurrent code correct. A rule that holds in every order does ("this
counter is only touched under this mutex"), and tests catch the places that break it.

A first program shows the order changing:

```cpp
#include <iostream>
#include <thread>

int main() {
  std::jthread a{[] { for (int i = 0; i < 3; ++i) std::cout << "a" << i << '\n'; }};
  std::jthread b{[] { for (int i = 0; i < 3; ++i) std::cout << "b" << i << '\n'; }};
}   // both threads are joined here, by their destructors
```

One run prints `a0 a1 a2 b0 b1 b2`, the next `a0 b0 a1 b1 b2 a2`, and now and then `a1b1` with
two newlines after it: each `<<` is safe by itself, but a line is two of them. Compile with
`g++ -std=c++23 -pthread` and run it twenty times.

### The lifetime trap

Most first thread crashes are not races. They are a thread that outlives what it refers to:

```cpp
std::jthread start_counting(const std::vector<Single>& batch) {
  std::size_t above = 0;                       // a local of this function
  return std::jthread{[&] {                    // captures `above` and `batch` by reference
    for (const Single& s : batch) above += s.energy_kev > 425.0;
  }};
}   // `above` is destroyed here; the thread is still writing to it
```

The function returns while the thread runs, and the thread writes into a reused stack frame.
Nothing fails at once. The rule: a thread may refer only to objects destroyed *after* it is
joined. Declare the `std::jthread` last, since destructors run in reverse order. Capture small
things by value, and never hand a thread a `[&]` lambda without knowing where every name lives.

## Data races

### A counter that loses increments

`++value` on a shared integer is three steps: load, add, store. Two threads that both load 41 both
store 42, and one increment is gone. The window is a few nanoseconds wide, so the loss is rare.
Exercise F5.1 widens it with a `yield`, so the loss shows on every run:

```{.cpp include="exercises/f5/e1_race_counter/starter/counter.hpp" snippet="race"}
```

### The lost increment, step by step

`value` is 41, and each thread runs `++value` once. Time goes down the table.

| Step | Thread 1 | Thread 2 | `value` in memory |
|---|---|---|---|
| 1 | loads 41 into a register | | 41 |
| 2 | | loads 41 into a register | 41 |
| 3 | adds 1: its register holds 42 | | 41 |
| 4 | | adds 1: its register holds 42 | 41 |
| 5 | stores 42 | | 42 |
| 6 | | stores 42 | 42 |

Two increments ran and the value rose by one. The order 1, 3, 5, 2, 4, 6 gives 43 and is far more
common, which is why the bug hides. Every fix makes the three steps indivisible: a mutex lets one
thread at a time between load and store, and an atomic makes them one instruction.

### A race condition is not always a data race

A *data race* is unsynchronized access to one memory location, defined precisely below. A *race
condition* is any result that depends on the order of events and is wrong in some orders. A
program can have the second without the first:

```cpp
if (!queue.full()) {       // locks, reads, unlocks
  queue.push(batch);       // locks, writes, unlocks: another thread may have filled it between
}
```

Each call locks correctly and ThreadSanitizer is silent, yet the check and the action are two
critical sections with a gap between them. The repair is one operation under one lock
(`try_push`). Look for this *check, then act* shape in every review of concurrent code.

### Why a race is undefined behavior

A *data race* is two accesses to one memory location from different threads, at least one a
write, not ordered by synchronization. It is undefined behavior, so the compiler may keep a
non-atomic variable in a register for a whole loop: a flag one thread sets and another polls may
never be seen. The wrong total is the mild outcome.

### ThreadSanitizer

ThreadSanitizer (MiniDAQ's `tsan` preset) reports two accesses that nothing orders, even when the
total happens to be right, and names both with their stacks (Chapter 3 tells what it misses).
Exercise F5.1's starter under `tsan`, abridged:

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

It slows the program 5 to 15 times, so it runs in CI, and it sees only the schedules the tests
ran.

## Mutual exclusion

### `std::mutex` and the lock guards

A mutex lets one thread at a time into a *critical section*. The guards unlock on every path out
of the scope: `std::lock_guard` by default, `std::unique_lock` when a condition variable needs to
unlock and relock, `std::scoped_lock` for several mutexes at once. `std::shared_mutex` allows many
readers, worth it only when reads are long and frequent.

```{.cpp include="exercises/f5/e1_race_counter/solution/counter.hpp" snippet="locked"}
```

### Short critical sections and the monitor

Hold a lock briefly: copy what you need, unlock, then do the slow work. Never call code you do not
control while holding a lock (a callback, a logger, a virtual function); Chapter 6 tells how that
deadlocked MiniDAQ's state machine. A *monitor* is a class whose state is reached only through
member functions that each take its one private mutex, so callers cannot forget the lock.

### A monitor, written out

A small monitor: the status an acquisition thread updates and a control thread reads.

```cpp
class RunStatus {
 public:
  void add(std::uint64_t accepted, std::uint64_t dropped) {
    std::lock_guard lock{mu_};
    accepted_ += accepted;
    dropped_ += dropped;
  }
  struct Snapshot { std::uint64_t accepted, dropped; };
  Snapshot read() const {
    std::lock_guard lock{mu_};
    return {accepted_, dropped_};   // a copy, made under the lock
  }
 private:
  mutable std::mutex mu_;           // mutable: read() is const and must still lock
  std::uint64_t accepted_ = 0;      // guarded by mu_
  std::uint64_t dropped_ = 0;       // guarded by mu_
};
```

Four decisions are worth copying:

- The two counters change under one lock, so a reader never pairs one batch's `accepted` with the
  previous batch's `dropped`.
- `read` returns a copy of both. Two getters would each lock correctly, and the pair could still be
  inconsistent: the check-then-act gap again.
- The mutex is `mutable`, so `const` members can lock it.
- A comment on each member names its mutex, which a reviewer checks first.

An uncontended `std::mutex` costs a few tens of nanoseconds; a contended one puts the waiter to
sleep in the kernel for microseconds. So MiniDAQ uses mutexes in its control plane and none on an
event's path (Chapter 3).

::: box-mistakes
- Locking in the writer and not in the reader: the reader still races.
- Returning a reference or a pointer to guarded data: the caller uses it after the lock is gone.
:::

## Waiting

### Condition variables

A consumer that finds a queue empty must wait for a push. Polling wastes a core; sleeping adds
latency. A `std::condition_variable` lets it sleep until another thread *notifies* it; `wait`
releases the `unique_lock` while sleeping and retakes it before returning. The `pop()` of
`exercises/f5/e2_blocking_queue/solution/bounded_queue.hpp`; its `push()` waits on `not_full_` the
same way, and `close()` sets `closed_` and wakes every waiting thread:

```{.cpp include="exercises/f5/e2_blocking_queue/solution/bounded_queue.hpp" from="// Waits while the queue is empty." to="=}"}
```

Always wait with a *predicate*: `wait(lock, pred)` means `while (!pred()) wait(lock);`. Wake-ups
may be *spurious*, and another consumer may take the item first; `if` instead of `while` is the
classic bug of the worked example below.

The queue has two condition variables, because producers and consumers wait for different things.
Its bound makes a stage that falls behind block its producer instead of using all memory
(Chapter 3 decides between blocking and dropping).

### What `wait` does, step by step

`cv.wait(lock, pred)` is a small protocol. Follow one consumer and one producer through it:

| Step | Consumer | Producer |
|----|----------------------------------------------|------------------------------|
| 1 | locks the mutex | |
| 2 | evaluates the predicate: the queue is empty | |
| 3 | `wait`: releases the mutex and sleeps, as one indivisible step | |
| 4 | | locks the mutex |
| 5 | | pushes an item: the predicate is now true |
| 6 | | unlocks, then `notify_one` |
| 7 | wakes inside `wait` and locks the mutex again | |
| 8 | evaluates the predicate again: true, so `wait` returns | |
| 9 | pops the item, still holding the mutex | |

Two rules follow, and breaking either gives a thread that sleeps forever.

**Change the condition under the mutex.** A producer that sets a flag without locking can notify
between steps 2 and 3, and the consumer sleeps having missed the only notification: a *lost
wake-up*. Holding the mutex puts the change before step 1 or after step 3.

**A notification is not remembered.** If no thread waits, nothing is stored; the state lives in
your variables. So the predicate is checked before the first sleep and after every wake-up.

`notify_one` is right when any one waiter can use the change. `notify_all` is needed when the
change concerns every waiter (`close()`); when in doubt, it is correct and only slower.

### Semaphores, latches and barriers

C++20 added three simpler tools. A `std::counting_semaphore<N>` hands out permits, for example
four writes to a disk at a time. A `std::latch` is a one-shot countdown: MiniDAQ's pipeline uses
one so that `start()` returns only when all five threads run. A `std::barrier` is a reusable latch
for phases. Chapter 3 shows the latch and the barrier in tests.

### Stop tokens

A waiting thread must also wake when asked to stop. `std::condition_variable_any` takes a
`std::stop_token` in its `wait`, so `jthread::request_stop()` wakes it (Chapter 3). The bounded
queue's `close()` builds the same by hand: a flag under the lock and a `notify_all`.

## Deadlock

### The four conditions

A deadlock is threads each waiting for something another holds. It needs four conditions at
once: *mutual exclusion* (one owner), *hold and wait*, *no preemption*, and a *circular wait*.
Remove any one and there is no deadlock.

### Lock order

The common case: thread 1 takes `a` then wants `b`, and thread 2 takes `b` then wants `a`. The fix
removes the circular wait: take mutexes in one global order, or together:

```cpp
std::scoped_lock both{a.mu, b.mu};  // std::lock's algorithm: waits for one, tries the others
```

`std::scoped_lock` never waits while holding: it locks one, *tries* the rest, and on a failure
releases everything and starts again.

### A deadlock, step by step

Two stores, each a monitor with its own mutex, and a function that moves an event between them,
holding both locks:

```cpp
void move_one(Store& from, Store& to) {
  std::lock_guard a{from.mu};
  std::lock_guard b{to.mu};
  to.items.push_back(std::move(from.items.back()));
  from.items.pop_back();
}
```

Thread 1 calls `move_one(east, west)` while thread 2 calls `move_one(west, east)`:

| Step | Thread 1 | Thread 2 |
|---|---|---|
| 1 | locks `east.mu` | |
| 2 | | locks `west.mu` |
| 3 | waits for `west.mu` | |
| 4 | | waits for `east.mu` |

Neither can go on. In the usual run thread 1 reaches its second lock first, and nothing happens.
The function is wrong in itself: its lock order depends on its arguments. With
`std::scoped_lock lock{from.mu, to.mu};` it is right for every pair of calls.

### Looking at a program that hangs

A deadlocked process uses no CPU and prints nothing. Attach a debugger and ask where every thread
is:

```bash
gdb -p "$(pidof minidaq_server)" -batch -ex "thread apply all bt"
```

Each deadlocked thread is inside `pthread_mutex_lock` (shown as `__lll_lock_wait`). Take this
listing before you restart a hung system: afterwards the evidence is gone.

### Found again: Chapter 6's inversion

A deadlock that needs one interleaving may never happen in tests and happen weekly in the field.
So check the *order* of the locks: ThreadSanitizer reports a *lock-order inversion* when the
orders form a cycle, even if no run deadlocked. That is how MiniDAQ's state machine was caught
(Chapter 6). Exercise F5.4's small mutex does the same check.

::: box-regulated
A deadlock in the acquisition is a hazard: the scanner stops recording while the patient lies in
it and the tracer decays. A risk analysis cannot rely on "it did not hang in testing". MiniDAQ's
evidence is structural: ThreadSanitizer checks the lock order on every change (the `tsan` job),
Chapter 25's watchdog detects a stage that stops making progress, and every test that starts
threads says why it cannot hang or flake (CAPA-0001, the `threads:` tags).
:::

## Tasks

### Futures and promises

A *task* is work whose result someone wants later. `std::promise<T>` is the writing end and
`std::future<T>` the reading end: `get()` waits and returns the value or throws the exception.
`std::packaged_task<R()>` wraps a function so that calling it fills its future, and `std::async`
runs a function and returns its future:

```cpp
std::future<double> mean_energy(std::vector<Single> batch) {     // by value: the task owns it
  return std::async(std::launch::async, [b = std::move(batch)] {
    if (b.empty()) throw std::invalid_argument{"empty batch"};
    double sum = 0.0;
    for (const Single& s : b) sum += s.energy_kev;
    return sum / static_cast<double>(b.size());
  });
}

auto f = mean_energy(read_batch());
// ... the caller does other work here ...
try {
  double m = f.get();          // waits if the task is still running; valid once only
  report(m);
} catch (const std::invalid_argument& e) {
  log(e.what());               // the exception thrown on the other thread arrives here
}
```

An exception leaving a plain thread's function calls `std::terminate`; a task stores it, and
`get()` rethrows it where somebody can handle it. The batch is moved into the task, so no lifetime
question arises.

`std::async` with the default policy may run the function later, on the thread that calls `get()`,
and a discarded future waits in its destructor. Pass `std::launch::async`, or use a pool.

### A thread pool

A pool starts a fixed number of threads once and feeds them tasks through a queue: a lock and a
notification per task, instead of tens of microseconds to start a thread. In
`exercises/f5/e3_thread_pool/solution/thread_pool.hpp`, `submit(f)` wraps `f` in a
`std::packaged_task` and returns its future:

```{.cpp include="exercises/f5/e3_thread_pool/solution/thread_pool.hpp" from="auto task = std::make_shared" to="return result;"}
```

```{.cpp include="exercises/f5/e3_thread_pool/solution/thread_pool.hpp" snippet="work"}
```

MiniDAQ's acquisition runs a fixed thread per stage instead, and reconstruction uses a pool;
Chapter 3 explains why.

## The parallel algorithms

C++17 gave most algorithms an *execution policy*:
`std::sort(std::execution::par, v.begin(), v.end())` may sort on several threads, and `par_unseq`
may also vectorize. The function you pass must be safe to call concurrently, and must not lock under
`par_unseq`.

libstdc++ runs the parallel policies on Intel's Threading Building Blocks (TBB) when its headers
are installed, and on a *serial* backend when not (`_GLIBCXX_USE_TBB_PAR_BACKEND`). TBB is not an
approved MiniDAQ dependency, so parallel reconstruction uses OpenMP. If a `par` algorithm is no
faster, check the backend first.

## A first atomic

The first section's counter needs no mutex. `std::atomic<T>` makes each operation indivisible,
and `fetch_add` is one read-modify-write no other thread can split:

```{.cpp include="exercises/f5/e1_race_counter/solution/counter.hpp" snippet="atomic"}
```

On x86 that is one `lock xadd` instruction, much cheaper than a contended mutex. An atomic
protects one value; when two values change together, use a mutex. `std::memory_order_relaxed`
says this counter orders nothing else. A flag that *publishes* data needs release and acquire
ordering: Chapter 3's memory model.

::: box-askteam
Ask which classes in the code base are called from more than one thread, and how the team marks
them. Ask whether the `tsan` job is required for every merge, what the team does with a
ThreadSanitizer report it believes is wrong (a suppression file needs a reason), and whether
anyone has ever seen the acquisition hang.
:::

## Choosing a tool, and testing what you built

Most decisions among this chapter's dozen tools come down to this table:

| You need | Use | Not |
|---|---|---|
| A thread that lives as long as an object | `std::jthread` as the last member | `std::thread` with a hand-written join; `detach` |
| Several values that change together | one `std::mutex` in a monitor class | one atomic per value |
| One counter or flag, independent of all else | `std::atomic` | a mutex around an `int` |
| To wait until something is true | a condition variable with a predicate, the state changed under the mutex | a loop with `sleep_for` |
| To wait until N things have happened once | `std::latch` | a counter and a condition variable written by hand |
| Two locks at once | `std::scoped_lock` on both | two guards in an order that depends on arguments |
| A result or an error from other threads | a future from a pool or from `std::async(std::launch::async, ...)` | a shared variable and a flag |
| Many short, independent pieces of work | a thread pool | a thread per piece |
| Work that never ends, with a deadline | a fixed thread per stage (Chapter 3) | a pool |

Testing concurrent code has rules of its own, and MiniDAQ's tests follow them:

- **Never synchronize a test with a sleep.** Wait for the event itself, with a latch, a future or
  a condition variable. A test that needs a sleep has found a missing notification.
- **Assert on what is true in every order.** "Every item arrives exactly once" and "the total is
  80,000" hold for any schedule.
- **Stress, with many more threads than cores, under ThreadSanitizer.** Preemption inside a
  critical section is common with sixteen threads on four cores.
- **Widen the window on purpose.** Exercise F5.1's `yield` between load and store turns a
  one-in-a-million loss into one on every run.
- **Give every wait in a test a time limit that fails the test**, so a hang names the test.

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
2. **It crashes under load.** With two consumers, a push notifies one, and the other takes the
   item first. The woken consumer returns from `wait` to an empty queue and calls `front()`:
   undefined behavior. A spurious wake-up does the same with one consumer.
3. **Make the wait a loop.** `cv_.wait(lock, [&] { return !items_.empty(); })` checks the
   condition again after every wake-up.
4. **Add the shutdown.** The consumer must also wake when the producer is done. `close()` sets a
   `closed_` flag in the predicate and calls `notify_all`, and `pop` returns `std::nullopt` when
   the queue is closed and empty.
5. **Add the bound.** A second condition variable for "not full" lets a slow sorter slow the
   decoder instead of using all memory.
6. **Verify.** A stress test with several producers and consumers checks that every item arrives
   exactly once and the bound holds, under ThreadSanitizer in CI. That is Exercise F5.2.

## Exercises {.unnumbered}

**Exercise F5.1 (E): A race, found with ThreadSanitizer and fixed two ways.** *Goal:* run a counter
shared by four threads under the `tsan` preset, read the report, and fix it with a mutex and with an
atomic. *Time:* 30 minutes. Files:
`exercises/f5/e1_race_counter/`.

**Exercise F5.2 (M): A bounded blocking queue.** *Goal:* write the queue of the worked example with
two condition variables, a bound and `close()`. *Time:* 60 minutes. Files:
`exercises/f5/e2_blocking_queue/`.

**Exercise F5.3 (M): A thread pool with futures.** *Goal:* start a fixed number of workers that take
tasks from a queue, return results and exceptions through futures, and finish queued work before the
destructor returns. *Time:* 90 minutes. Files:
`exercises/f5/e3_thread_pool/`.

**Exercise F5.4 (A): A deadlock under one schedule only.** *Goal:* audit a recorded change that
moves events between two stores under both stores' locks, find the lock-order inversion, write the
findings in `REVIEW.md` and fix it. *Time:* 45 minutes. Files: `exercises/f5/e4_audit_deadlock/`.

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
4. **`minidaq/src/control/acquisition_state.cpp`, `apply` and `apply_locked`.** Read it with Chapter
   6's account of the lock-order inversion. Which lock is held when the listener is called, and how
   does the ticket keep the listener calls in order without holding the state lock?

Then read Chapter 3's introduction and its section on the memory model.

## Summary {.unnumbered}

- Between any two steps of a thread, any other thread may run. Correctness comes from a rule
  that holds in every order; tests find where the rule was broken.
- A data race is undefined behavior; a check and an action in two critical sections is a race
  condition without one.
- Keep critical sections short, call nothing unknown inside them, and hide the lock in a monitor.
- Wait with a condition variable and a predicate, changing the state under the mutex.
- A deadlock needs a circular wait: take locks in one order, or with `std::scoped_lock`.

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
