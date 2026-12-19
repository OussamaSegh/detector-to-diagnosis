```{=latex}
\setcounter{chapter}{4}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Concurrency from zero: threads, locks and waiting {#chf5}

::: box-why
MiniDAQ runs five threads in its pipeline, one in its control server, one in its list-mode sink,
and more in its tools. Each shares something with another: a queue, a counter, a state.
Concurrency bugs are the hardest in this book to find: the program is right on almost every run,
and wrong on the one that matters. This chapter goes from what a thread is to a thread pool, the
ground under Chapter 3's memory model and lock-free channels.
:::

**A day in the life.** A test bench reports 4,999,812 coincidences for a calibration source known
to give 5,000,000, within its statistics. The next run gives 5,000,000 exactly. Four worker
threads each add to one shared integer. Nobody had looked at the code for a year, because "it
works". Under ThreadSanitizer the counter's first unit test fails, naming the two lines. You will
fix that counter in Exercise F5.1.

**Before you start.** Chapter F1 (classes, RAII, lambdas) and Chapter F2 (`std::optional`, move
semantics). A machine with at least two cores. Reading: about 4 hours. Exercises: 4 hours. Reading
MiniDAQ: 1 hour.

## Threads

### The intuition

A thread is one line of execution, with its own instruction pointer, registers and stack, inside
a process whose memory all its threads share. Nothing stops two threads from writing the same
integer at the same moment. That is the whole power of threads, and the whole danger: sharing
costs nothing, so it happens by accident.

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

Use `std::jthread`. `detach()` lets a thread run on with nobody waiting: the program may end
mid-write, and the objects it uses may be destroyed under it. In MiniDAQ, no thread is
detached.

### Getting a result out

A thread function's return value is discarded. Results leave through an object the caller reads
after `join` (as `h` above), or through a `std::future` ("Tasks" below). `join` synchronizes:
everything the thread wrote is visible to the thread that joined it.

### What the scheduler does with your threads

Four cores run four threads at once. With more runnable threads than free cores, the scheduler
gives each a turn of a few milliseconds. *Parallelism* is two threads running at the same instant.
*Concurrency* is two threads whose lifetimes overlap, at once or in turns. Every bug in this
chapter needs only concurrency. A program wrong on four cores is wrong on one, because the
scheduler may switch threads between any two instructions.

That is the rule to reason with: **between any two steps of one thread, any number of steps of
any other thread may happen.** The order differs from run to run, and a thousand passing runs
show a thousand orders out of an astronomical number. So testing alone cannot make concurrent
code correct. A rule that holds in every order does ("this counter is only touched under this
mutex"), and tests catch the places that break it.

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
two newlines after it. Each `<<` is safe by itself (concurrent output to `std::cout` is not a data
race), but a line is two of them, and the other thread can print in between. Each thread's lines
stay in order; the two interleave freely. Compile with `g++ -std=c++23 -pthread` and run it twenty
times.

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

The function returns while the thread runs, the next call reuses the stack frame that held `above`,
and the thread writes into whatever is there. Nothing fails at once. The rule: a thread may refer
only to objects destroyed *after* it is joined. Declare the data first and the `std::jthread` last,
since destructors run in reverse order, or make the thread the last member. Capture small things by
value. Never hand a thread a `[&]` lambda without knowing where every captured name lives.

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
common, which is why the bug hides. The fault is that thread 1's steps were meant as one
indivisible action and were not. Every fix makes them indivisible: a mutex lets one thread at a
time between load and store, and an atomic makes the three steps one instruction.

### A race condition is not always a data race

A *data race* is unsynchronized access to one memory location, defined precisely below. A *race
condition* is any result that depends on the order of events and is wrong in some orders. A
program can have the second without the first:

```cpp
if (!queue.full()) {       // locks, reads, unlocks
  queue.push(batch);       // locks, writes, unlocks: another thread may have filled it between
}
```

Each call locks correctly and ThreadSanitizer is silent, yet the code is wrong: the check and the
action are two critical sections with a gap between them. The repair is always one operation
under one lock (`try_push`, which returns whether it pushed). Look for this *check, then act*
shape in every review of concurrent code.

### Why a race is undefined behavior

A *data race* is two accesses to one memory location from different threads, at least one a
write, not ordered by synchronization. A program with one has undefined behavior. So the compiler
may assume no other thread changes a non-atomic variable: keep it in a register for a whole loop,
or read it once and never again. A flag one thread sets and another polls may never be seen. The
wrong total is the mild outcome.

### ThreadSanitizer

ThreadSanitizer (`-fsanitize=thread`, MiniDAQ's `tsan` preset) instruments every memory access and
synchronization, and reports two accesses that nothing orders. It finds the race even when the
total happens to be right, and names both accesses with their stacks and threads. Exercise F5.1's
starter under `tsan`, abridged:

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

It slows the program 5 to 15 times and needs more memory, so it runs in CI, not the product. It
sees only the schedule that happened, so a race no test exercises is not found.

## Mutual exclusion

### `std::mutex` and the lock guards

A mutex lets one thread at a time into a *critical section*. `lock()` waits while another thread
holds it. The guards unlock on every path out of the scope, exceptions included:

- `std::lock_guard`: locks in its constructor, unlocks in its destructor. The default.
- `std::unique_lock`: the same, and it can unlock early, lock again and be moved. A condition
  variable needs one.
- `std::scoped_lock`: locks several mutexes at once without deadlock (see "Deadlock").
- `std::shared_mutex` with `std::shared_lock`: many readers or one writer. Worth it only when
  reads are long and much more frequent than writes.

```{.cpp include="exercises/f5/e1_race_counter/solution/counter.hpp" snippet="locked"}
```

### Short critical sections and the monitor

Hold a lock briefly: copy what you need, unlock, then do the slow work. Never call code you do not
control while holding a lock (a callback, a logger, a virtual function): it may take another
lock or call back into your class. Chapter 6 tells how that deadlocked MiniDAQ's state machine.

A *monitor* is a class whose state is reached only through member functions that each take its
one private mutex. Callers never see a lock, so they cannot forget it. The next section's bounded
queue is one, as is every MiniDAQ class that several threads call.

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
- The mutex is `mutable`.
- A comment on each member names its mutex, which a reviewer checks first. Clang's thread safety
  annotations check it at compile time.

An uncontended `std::mutex` on Linux costs a few tens of nanoseconds and no system call. A
contended one puts the waiter to sleep in the kernel: microseconds, and for a real-time stage an
unbounded wait if the holder is preempted. So MiniDAQ uses mutexes freely in its control plane, a
few calls a second, and none on an event's path (Chapter 3).

::: box-mistakes
- Locking in the writer and not in the reader: the reader still races.
- A mutex per member when two members must change together: each is consistent, the pair is not.
- Returning a reference or a pointer to guarded data: the caller uses it after the lock is gone.
- `mutable` forgotten on the mutex, so that `const` member functions cannot lock it, and the
  lock is left out instead.
:::

## Waiting

### Condition variables

A consumer that finds a queue empty must wait for a push. Polling wastes a core; sleeping between
polls adds latency. A `std::condition_variable` lets the consumer sleep until another thread
*notifies* it. The waiter holds a `unique_lock`, which `wait` releases while sleeping and retakes
before returning:

```{.cpp include="exercises/f5/e2_blocking_queue/solution/bounded_queue.hpp" snippet="queue"}
```

Always wait with a *predicate*. `wait(lock, pred)` means `while (!pred()) wait(lock);`. The loop is
needed twice over: the standard allows *spurious* wake-ups, and another consumer may take the item
before the woken one runs. `if` instead of `while` is the classic concurrency bug, and it shows
only under load.

The queue has two condition variables, because producers and consumers wait for different things.
Its bound is the point: a stage that falls behind blocks its producer instead of using all memory.
The pressure travels back to the source, where MiniDAQ decides whether to block or to drop and
count (Chapter 3).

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

**Change the condition under the mutex.** Suppose the producer set a flag without locking. The
consumer evaluates the predicate (false) at step 2, the producer sets the flag and notifies
*before* step 3, and the consumer sleeps having missed the only notification: a *lost wake-up*.
Step 3 releases the mutex and sleeps indivisibly. So a producer that holds the mutex to change
the condition acts before step 1 or after step 3, and the consumer sees it either way.

**A notification is not remembered.** `notify_one` wakes a thread waiting now; if none waits,
nothing is stored. The state lives in your variables; the condition variable only says "look
again". So the predicate is checked before the first sleep and after every wake-up.

`notify_one` is right when any one waiter can use the change (one item, one consumer).
`notify_all` is needed when the change concerns every waiter (`close()`), or when waiters wait for
different conditions on one variable. When in doubt, `notify_all` is correct and only slower.

### Semaphores, latches and barriers

C++20 added three simpler tools for common patterns:

- `std::counting_semaphore<N>`: a counter of permits. `acquire` takes one, waiting if none is
  left; `release` returns one. It limits concurrency, for example to four writes to a disk.
- `std::latch`: a one-shot countdown. Threads `count_down`, and `wait` returns when it reaches
  zero. MiniDAQ's pipeline uses one so that `start()` returns only when all five threads run.
- `std::barrier`: a reusable latch for phases. All threads arrive, an optional completion
  function runs, and all go on to the next phase together.

### Stop tokens

A waiting thread must also wake when asked to stop. `std::condition_variable_any` has a `wait`
that takes a `std::stop_token` and returns when the predicate holds or a stop was requested, so
`jthread::request_stop()` wakes it. The bounded queue's `close()` builds the same by hand: a flag
under the lock and a `notify_all`.

## Deadlock

### The four conditions

A deadlock is threads each waiting for something another holds. It needs four conditions at
once:

- *mutual exclusion*: a resource has one owner;
- *hold and wait*: a thread waits while holding;
- *no preemption*: nobody can take a resource away;
- *circular wait*: A waits for B, B for A.

Remove any one and there is no deadlock.

### Lock order

The common case: thread 1 takes `a` then wants `b`, and thread 2 takes `b` then wants `a`. If both
take their first lock before either takes its second, both wait forever, silently. The fix
removes the circular wait: take mutexes in one global order (by rank, by address), or together:

```cpp
std::scoped_lock both{a.mu, b.mu};  // std::lock's algorithm: waits for one, tries the others
```

`std::scoped_lock` on several mutexes uses `std::lock`, which never waits while holding: it locks
one, *tries* the rest, and on a failed try releases everything and starts again. That removes hold
and wait.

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

Neither can go on. If thread 1 had reached its second lock before step 2, as in the usual run,
nothing would have happened. The function is wrong in itself: its lock order depends on its
arguments. With `std::scoped_lock lock{from.mu, to.mu};` in place of the two guards, it is right
for every pair of calls.

### Looking at a program that hangs

A deadlocked process uses no CPU and prints nothing. Attach a debugger and ask where every thread
is:

```bash
gdb -p "$(pidof minidaq_server)" -batch -ex "thread apply all bt"
```

Each deadlocked thread is inside `pthread_mutex_lock` (shown as `__lll_lock_wait`), and the frames
above say which function wanted which mutex. Take this listing before you restart a hung system:
afterwards the evidence is gone.

### Found again: Chapter 6's inversion

A deadlock that needs one particular interleaving may never happen in tests and happen weekly in
the field. Check the *order* of the locks instead of waiting for a hang. ThreadSanitizer records
which mutexes each thread held when it took another, and reports a *lock-order inversion* when
those orders form a cycle, even if no run deadlocked. That is how MiniDAQ's state machine was
caught (Chapter 6). Exercise F5.4's small mutex does the same check, so its tests show a deadlock
without hanging.

::: box-regulated
A deadlock in the acquisition is a hazard: the scanner stops recording while the patient lies in
it and the tracer decays. A risk analysis cannot rely on "it did not hang in testing". MiniDAQ's
evidence is structural: ThreadSanitizer checks the lock order on every change (the `tsan` job),
Chapter 25's watchdog detects a stage that stops making progress, and every test that starts
threads says why it cannot hang or flake (CAPA-0001, the `threads:` tags).
:::

## Tasks

### Futures and promises

A *task* is work whose result someone wants later. `std::promise<T>` is the writing end
(`set_value`, `set_exception`). `std::future<T>` is the reading end: `get()` waits and returns the
value or throws the exception. `std::packaged_task<R()>` wraps a function so that calling it fills
its future, and `std::async` runs a function and returns its future.

A complete example, with the result and an error both coming back through the future:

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

An exception leaving a plain thread's function calls `std::terminate`. A task stores it, and
`get()` rethrows it on the thread that asked, where somebody can handle it. That, more than the
return value, is why tasks beat bare threads for work that can fail. The batch is moved into the
task, so the task owns its input and no lifetime question arises.

`std::async` is convenient and treacherous. With the default policy the library may run the
function later, on the thread that calls `get()`. And its future waits for the task in its
destructor, so a discarded future makes the call synchronous. Pass `std::launch::async` when you
mean "on another thread", or use a pool.

### A thread pool

A pool starts a fixed number of threads once and feeds them tasks through a queue. Starting a
thread costs tens of microseconds; handing a task to a waiting one costs a lock and a
notification.

```{.cpp include="exercises/f5/e3_thread_pool/solution/thread_pool.hpp" snippet="submit"}
```

```{.cpp include="exercises/f5/e3_thread_pool/solution/thread_pool.hpp" snippet="work"}
```

MiniDAQ uses both models. The acquisition runs a fixed thread per stage, each with its own
priority and CPU (Chapter 4), joined by bounded single-producer, single-consumer channels. Its work
never ends, and a pool would add a queue and a wait to every event. Reconstruction is independent
pieces of different sizes (subsets, slices), which is what a pool, or OpenMP, is for.

## The parallel algorithms

C++17 gave most algorithms an *execution policy*: `std::sort(std::execution::par, v.begin(),
v.end())` may sort on several threads, and `par_unseq` may also vectorize. The function you pass
must then be safe to call concurrently, and must not lock under `par_unseq`.

What the policy does depends on the library. libstdc++ runs the parallel policies on Intel's
Threading Building Blocks (TBB) when its headers are installed, and on a *serial* backend when
not (`_GLIBCXX_USE_TBB_PAR_BACKEND`): the code compiles and uses one thread. TBB is not an approved
MiniDAQ dependency, so the part on GPUs and parallel computing measures parallel reconstruction
with OpenMP. If a `par` algorithm is no faster, check the backend first.

## A first atomic

The first section's counter needs no mutex. `std::atomic<T>` makes each operation indivisible,
and `fetch_add` is one read-modify-write no other thread can split:

```{.cpp include="exercises/f5/e1_race_counter/solution/counter.hpp" snippet="atomic"}
```

On x86 that is one `lock xadd` instruction, much cheaper than a contended mutex, and it cannot
deadlock. An atomic protects one value. When two values change together (Exercise F5.4's two
stores), use a mutex.

`std::memory_order_relaxed` says this counter orders nothing else: no thread reads other memory
because of the value it sees. When one thread *publishes* data behind a flag, the flag needs
release and acquire ordering. That is Chapter 3's memory model, on which MiniDAQ's lock-free
channels are built.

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

- **Never synchronize a test with a sleep.** `sleep_for(100ms)` "to let the worker start" passes on
  your machine and fails on a loaded CI runner. Wait for the event itself, with a latch, a future
  or a condition variable. A test that needs a sleep has found a missing notification.
- **Assert on what is true in every order.** "Every item arrives exactly once" and "the total is
  80,000" hold for any schedule. "Item 3 arrives before item 4" holds only if the code promises
  it.
- **Stress, with many more threads than cores, under ThreadSanitizer.** Preemption inside a
  critical section is rare with one thread per core and common with sixteen threads on four. A
  stress test still samples the orders; it finds what the rule forgot, and does not replace it.
- **Widen the window on purpose.** A `std::this_thread::yield()` between load and store in
  Exercise F5.1's starter makes a one-in-a-million loss happen every run. Test-only hooks like it
  turn "sometimes" into "always", the only failure you can fix with confidence.
- **Give every wait in a test a time limit that fails the test.** A hang in CI is a job killed
  after an hour with no message. `wait_for` with a generous limit and an assertion names the
  test instead.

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
atomic. *Time:* 30 minutes. The starter, the acceptance tests and the hints are in
`exercises/f5/e1_race_counter/`.

**Exercise F5.2 (M): A bounded blocking queue.** *Goal:* write the queue of the worked example with
two condition variables, a bound and `close()`. *Time:* 60 minutes. The starter, the acceptance
tests and the hints are in `exercises/f5/e2_blocking_queue/`.

**Exercise F5.3 (M): A thread pool with futures.** *Goal:* start a fixed number of workers that take
tasks from a queue, return results and exceptions through futures, and finish queued work before the
destructor returns. *Time:* 90 minutes. The starter, the acceptance tests and the hints are in
`exercises/f5/e3_thread_pool/`.

**Exercise F5.4 (A): A deadlock under one schedule only.** *Goal:* audit a recorded change that
moves events between two stores under both stores' locks, find the lock-order inversion, write the
findings in `REVIEW.md` and fix it. *Time:* 45 minutes. The starter, the acceptance tests and the
hints are in `exercises/f5/e4_audit_deadlock/`.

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

## Summary {.unnumbered}

- A thread shares its process's memory. Use `std::jthread`, pass references explicitly, never
  detach, and read results only after `join` or through a future.
- Between any two steps of a thread, any other thread may run. Correctness comes from a rule
  that holds in every order; tests find where the rule was broken.
- A data race is undefined behavior. ThreadSanitizer finds the races that a test exercises. A
  check followed by an action in two critical sections is a race condition without a data race.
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
