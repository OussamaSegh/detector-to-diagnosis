# Concurrency and lock-free pipelines {#ch03}

::: box-why
A data acquisition system (DAQ) is a pipeline: receive, decode, sort, pair, write. At tens of
millions of events per second no single core can do it all, so each stage runs on its own core
and the stages talk through queues. That takes three things: hand-offs that cost nanoseconds, a
shutdown that never loses data, and a precise answer to "what happens when the disk is slower
than the detector?". A race that corrupts one batch in a million will not show in a five-minute
test, but it will show in a patient scan.
:::

**A day in the life.** A long phantom acquisition produced a list-mode file with 0.3% fewer
coincidences than the hardware counters say were sent. No error was logged. On the test bench
nothing goes wrong for an hour. Then you notice that the writer warned about slow disk writes at
the moment of the gap, while the decoder's "dropped" counter is zero. Batches were thrown away
between the network and the disk, and nobody counted them. The fix takes an afternoon; finding
it took a week, because the pipeline kept no accounts.

This chapter builds a pipeline in which every item that enters is either delivered or counted, at
every stage, and in which TSan, the ThreadSanitizer, checks the hand-offs on every CI run.

**Before you start.** Chapters 1 and 2: strong types, `Single`, the MDQ-P1 format and its decoder,
cache lines and false sharing. You should have written a program with `std::thread` before; if you
have not, read Chapter F5 first. You do not need prior experience with atomics. Reading: about 3.5
hours. Exercises: 10 to 14 hours, of which Exercise 3.3 alone takes 4 to 6. Milestone: 3 hours.

## Threads, std::jthread and stop tokens

### The intuition

Chapter F5 teaches threads, `std::jthread`, condition variables and stop tokens from zero. This
section shows only how MiniDAQ's pipeline uses them. A DAQ runs a small, fixed number of
long-lived threads, one per stage, created at start-up and stopped at the end of an acquisition.
It never creates a thread per packet or batch: creation costs tens of microseconds in the kernel,
which the hot path must avoid (Chapter 4).

### std::jthread: a thread that cleans up after itself

A [`std::jthread`]{.idx key="jthread"} requests a stop and joins in its destructor, and passes a
[stop token]{.idx key="stop token"}, a cooperative cancellation flag, to its function (Chapter
F5). MiniDAQ's pipeline starts its
five stages like this:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" from="void AcquisitionPipeline::start()" to="=}"}
```

Two design choices matter. Consumers start before producers, so the source never fills a queue
nobody reads. And only the source receives a stop token. Stopping a pipeline means stopping the
*input*; every later stage runs until its input is closed and drained, so a stop never discards
accepted data. Those threads end because their input ends. Figure [](#fig-ch03-jthread) shows the order.

```{.figure #fig-ch03-jthread src="book/figures/tikz/ch03/jthread.tex" caption="Starting and stopping the pipeline. The consumers start first and the source last; only the source has a stop token, and every later stage ends because its input ends." alt="Five boxes in a row, source, decode, sort, pair and write, joined by arrows, numbered in start order: write first, source fifth. A stop token points only at the source. A note says that on stop the source ends its input, each stage drains what it accepted, sees its input closed and returns, so no accepted data is discarded, and each std::jthread's destructor then requests stop and joins, so an early return cannot call std::terminate." width="90%"}
```

### Waiting without polling: condition_variable_any and stop tokens

A waiting stage can spin (fast to wake, burns a core), sleep in a loop (adds latency) or block on
a [condition variable]{.idx}. C++20's `std::condition_variable_any` can wait on a predicate *and*
a stop token, so a blocked worker still wakes for a stop (Chapter F5). Exercise 3.6 builds a
worker on it:

```{.cpp include="exercises/ch03/e6_stop_token/solution/worker.hpp" from="void run(std::stop_token st) {" to="=}"}
```

When the wait returns, an empty queue means "stopped and drained"; anything else is work. The
handler runs without the lock: calling unknown code under a lock invites deadlock and blocks the
producers meanwhile.

MiniDAQ's hot-path stages do not use condition variables. A notify costs a system call when a
thread is waiting: acceptable at 10,000 batches per second, not at 10 million items. They use the
`Backoff` policy instead: spin briefly, then yield, then sleep for short intervals. Condition
variables are right for the control plane: commands, configuration and state changes.

```{.cpp include="minidaq/include/minidaq/pipeline/backoff.hpp" from="class Backoff {" to="=};"}
```

The `PAUSE` instruction tells an x86 core it is spinning, which saves power and frees resources
for the other hyper-thread. The policy is configurable because the answer depends on the machine.
On an isolated core under Chapter 4's real-time profile, spin only. On a shared CI runner,
sleeping keeps idle stages from starving busy ones.

### Thread pools: right for reconstruction, wrong for acquisition

A [thread pool]{.idx} runs many short independent tasks on fixed workers: image slices,
normalization factors, Monte Carlo batches. It fits a DAQ pipeline badly, for three reasons.
Order matters: batch 1001 is paired after batch 1000. Each stage's latency must be bounded, not
queued behind unrelated tasks. And each stage has state that belongs to one thread: the time
unwrapper, the carried single, the open file. Dedicated, pinned threads give all three. If a
stage is too slow for one core, split it by data (boards 0 to 11 on one thread, 12 to 23 on
another) and merge downstream (Chapter 9).

::: box-mistakes
- **Detached threads.** You cannot know when one has finished touching shared objects. Join
  every thread before the objects it uses are destroyed; `std::jthread` makes that the default.
- **Stopping every stage at once.** Batches in flight are lost without a count. Stop the
  source, then let each stage drain and close its output.
- **Notifying under the lock, or forgetting to notify.** The first wakes a thread that blocks
  at once on the mutex; the second hangs the waiter. Change the state under the lock, release
  it, then notify.
- **Member order with a thread member.** Declared before the members its function uses, the
  thread can start before they exist and run after they die. Declare it last.
:::

## The memory model: atomics, orders and happens-before

### The intuition

On one thread, a program behaves as if every statement runs in order. With several threads that
illusion breaks. Compilers reorder memory accesses, CPUs execute out of order and buffer stores,
and each core sees memory through its own caches. The [C++ memory model]{.idx key="memory model"} says which reorderings you can observe and how to forbid the ones you cannot
tolerate.

The key rule: **a [data race]{.idx} is undefined behavior.** A data race is two accesses to one
memory location from different threads, at least one a write, neither ordered by happens-before
and not both atomic. The compiler assumes there are none. It may keep a variable in a register
forever, or read a struct as one 8-byte word in one build and two 4-byte words in another.
Section 3.5 shows a tool missing a race for this kind of reason.

### Happens-before, in one picture

[Happens-before]{.idx key="happens-before"} is the order the model guarantees. Within a thread,
program order applies ("sequenced-before"). Between threads, the main tool is a **release** in one
thread observed by an **acquire** in another. If thread P writes data, then stores a flag with
`memory_order_release`, and thread C loads the flag with `memory_order_acquire` and sees the
value, everything P wrote before the store happens-before everything C does after the load. That
is the [message-passing]{.idx key="message passing"} pattern, and every queue in this chapter is
built on it.

```{.dot caption="Message passing with release and acquire. The release store and the acquire load that reads its value synchronize. Program order inside each thread plus that synchronization edge make the write of the payload happen before its read." width="50%"}
digraph mp {
  rankdir=TB; nodesep=0.5; ranksep=0.35;
  node [shape=box, style="rounded,filled", fontname="Helvetica", fontsize=11, fillcolor="#eef3fb", color="#4a6fa5"];
  edge [fontname="Helvetica", fontsize=10];
  subgraph cluster_p { label="producer thread"; labeljust=l; margin=18; fontname="Helvetica"; color="#999999";
    p1 [label="payload = 42\n(plain write)"];
    p2 [label="ready.store(true,\n  release)", fillcolor="#dff0d8", color="#3c763d"];
    p1 -> p2 [label=" sequenced-before"];
  }
  subgraph cluster_c { label="consumer thread"; labeljust=l; labelloc=b; margin=18; fontname="Helvetica"; color="#999999";
    c1 [label="ready.load(acquire)\n== true", fillcolor="#dff0d8", color="#3c763d"];
    c2 [label="read payload\n(sees 42)"];
    c1 -> c2 [label=" sequenced-before"];
  }
  p2 -> c1 [label=" synchronizes-with", color="#3c763d", fontcolor="#3c763d", penwidth=2];
}
```

MiniDAQ's tests include this pattern as a stress test:

```{.cpp include="minidaq/tests/unit/test_memory_model.cpp" snippet="mp"}
```

### The memory orders you will actually use

| Order | What it guarantees | Where MiniDAQ uses it |
|---|---|---|
| `relaxed` | The operation is atomic (no torn values, no lost increments). No ordering with other memory. | Statistics counters; reading your *own* index in a ring |
| `acquire` (loads) | Later reads and writes in this thread cannot move before it. Pairs with a release. | Reading the other side's index in a ring |
| `release` (stores) | Earlier reads and writes in this thread cannot move after it. Pairs with an acquire. | Publishing a slot or a batch |
| `acq_rel` (read-modify-write) | Both of the above | Not needed in this chapter |
| `seq_cst` (default) | Acquire/release plus a single total order of all seq_cst operations, agreed on by every thread | Simple flags where cost does not matter |

Every `std::atomic` operation defaults to `seq_cst`: the easiest to reason about and, on x86, the
most expensive for stores. On x86, GCC and Clang compile an acquire load and a release store to
plain `MOV`s, because x86 ordinary loads and stores already give those guarantees. A `seq_cst`
store becomes an `XCHG` (or `MOV` plus `MFENCE`), which waits for the store buffer to drain. On
AArch64, acquire and release map to `LDAR` and `STLR`. Compiler Explorer shows all of this
(Chapter 5).

### What seq_cst buys: store buffering, measured

What does `seq_cst` forbid that acquire/release allows? The classic case is [store buffering]{.idx key="store buffering"}. Two threads each store to one variable and then load the other. Under
`seq_cst`, at least one sees the other's store. Under acquire/release both can read the old value,
because nothing orders a store before a *later load of a different variable*. This is real: a
store waits in the core's store buffer for a few nanoseconds, and the next load can complete
first.

```{.cpp include="minidaq/tests/unit/test_memory_model.cpp" snippet="sb"}
```

On the book's machine (4 vCPU Intel Xeon VM at 2.30 GHz, GCC 13.3, -O2), five runs of one million
trials gave 2, 7, 4, 11 and 5 "both read zero" outcomes with acquire/release, and 0 every time
with `seq_cst`. The rate is tiny, because the harness lets one thread run ahead most of the time,
but it is not zero. A one-in-200,000 event happens many times per second in a DAQ.

Why does an SPSC queue not need `seq_cst`? It never relies on store-then-load ordering across
*different* variables in one thread. The producer writes a slot, then releases `tail`; the
consumer acquires `tail`, then reads the slot. Each decision ("is there data?", "is there
space?") depends on one index written by one thread: exactly message passing. Store buffering
would matter only if, say, the producer stored `tail` and then decided something from a load of
`head` that had to follow its own store. Our ring never does. Algorithms that do, such as
Dekker-style mutual exclusion or some hazard-pointer schemes, need `seq_cst` or explicit fences.
Figure [](#fig-ch03-storebuffer) shows the store-buffering case.

```{.figure #fig-ch03-storebuffer src="book/figures/tikz/ch03/storebuffer.tex" caption="Store buffering. Each thread stores one variable and then loads the other; while the stores wait in the cores' store buffers, both loads can read 0 under acquire/release, never under seq_cst." alt="Two threads side by side. Thread 1 does x.store(1) then r1 = y.load(); thread 2 does y.store(1) then r2 = x.load(). Each store goes into a store buffer drawn between them, x equals 1 in store buffer 1 and y equals 1 in store buffer 2. Below: with acquire/release, r1 and r2 can both be 0, 2 to 11 times per million trials here; with seq_cst at least one thread sees the other's store, 0 times." width="75%"}
```

### Fences, briefly

`std::atomic_thread_fence(order)` orders without an atomic variable of its own: a release fence
then a relaxed store acts like a release store, and likewise for acquire. Fences help when one
synchronization covers many relaxed operations, or when porting algorithms written with fences.
MiniDAQ uses none. An explicit order on the variable that carries the information is easier to
review, and reviewability is a safety property.

### The ABA problem

Chapter F7 explains the [ABA problem]{.idx key="ABA problem"} of compare-and-swap (CAS) on
pointers, and its defenses. MiniDAQ's queues avoid it by design. The SPSC ring's 64-bit indices
only grow and never repeat in practice (at a billion operations per second, 2^64 takes about 584
years). The multi-producer queue below uses per-slot sequence numbers. Neither frees memory while
running.

::: box-mistakes
- **"It's atomic, so it's safe."** `if (q.size() > 0) q.pop()` on two threads is a race even
  if both calls are atomic.
- **Relaxed flags that publish data.** The reader can see the flag and stale data. Exercise
  3.2 seeds exactly this bug.
- **`volatile` for threads.** It gives no atomicity and no ordering. It is for memory-mapped
  hardware registers.
- **Reasoning from x86.** A missing acquire often works on x86 and fails on ARM, or at -O2.
  If you cannot point to the release/acquire pair that orders an access, the code is wrong.
:::

## Ring buffers: SPSC, MPMC and batching

### The intuition

A [ring buffer]{.idx} is an array used as a circular queue. The producer writes at `tail` and
advances it; the consumer reads at `head` and advances it. When each index has exactly one
writer, producer and consumer never write the same variable. That makes the single-producer
single-consumer case cheap: no locks, no compare-and-swap, just loads and stores with the right
orders. Leslie Lamport proved such a queue correct without locks in 1983. MiniDAQ's version
follows Erik Rigtorp's `SPSCQueue`.

```{.dot caption="An SPSC ring of capacity 8 holding three items (indices 10, 11 and 12 in slots 2, 3 and 4). Indices grow without bound and are masked with capacity - 1 to find the slot, so tail - head is the fill level and the ring can use all eight slots. The producer owns tail, the consumer owns head, and each keeps a cached copy of the other's index on its own cache line." width="85%"}
digraph ring {
  rankdir=TB; nodesep=0.4; ranksep=0.5;
  node [fontname="Helvetica", fontsize=11];
  edge [fontname="Helvetica", fontsize=10];
  slots [shape=record, style=filled, fillcolor="#f7f7f7",
         label="<s0> 0|<s1> 1|<s2> 2\ndata|<s3> 3\ndata|<s4> 4\ndata|<s5> 5\nfree|<s6> 6|<s7> 7"];
  cons [shape=box, style="rounded,filled", fillcolor="#fcf8e3", color="#8a6d3b",
        label="consumer cache line\nhead = 10 (atomic)\ncached_tail"];
  prod [shape=box, style="rounded,filled", fillcolor="#dff0d8", color="#3c763d",
        label="producer cache line\ntail = 13 (atomic)\ncached_head"];
  cons -> slots:s2:n [label="reads next: 10 & 7 = 2"];
  slots:s5:s -> prod [dir=back, label="writes next: 13 & 7 = 5"];
}
```

### Design choices, one at a time

**Power-of-two capacity.** Then `index & (capacity - 1)` is the slot number, cheaper than `%`.
The indices grow without bound and wrap modulo 2^64, which is defined for unsigned integers, so
`tail - head` is always the item count. Every slot is usable and "full" stays distinct from
"empty". Wrapping the indices at the capacity instead costs a wasted slot or an extra flag.

**Separate cache lines.** The consumer writes `head` and the producer `tail`. In one cache line,
every update would steal the line from the other core: Chapter 2's false sharing.

```{.cpp include="minidaq/include/minidaq/pipeline/spsc_ring.hpp" snippet="layout"}
```

**Cached indices.** To check for space, the producer must read `head`, a line the consumer keeps
writing, so each read can miss. Instead the producer keeps a private copy of `head` and re-reads
the shared one only when the copy says "full". The consumer does the same with `tail`. When the
ring is neither nearly full nor nearly empty, most operations touch only lines their own core
owns.

**Memory orders.** Each side reads its own index `relaxed` (nobody else writes it), reads the
other side's index with `acquire`, and publishes its own with `release`:

```{.cpp include="minidaq/include/minidaq/pipeline/spsc_ring.hpp" snippet="push"}
```

```{.cpp include="minidaq/include/minidaq/pipeline/spsc_ring.hpp" snippet="pop"}
```

Read the pairs. The producer's release store of `tail + 1` publishes the slot it wrote; the
consumer's acquire load of `tail` makes the contents visible before it reads them. In the other
direction, the consumer's release store of `head + 1` says "I have finished reading this slot",
and the producer's acquire load of `head` guarantees the read is complete before the slot is
overwritten. Without that second pair, the producer could overwrite a slot still being read.

### Measured: what each choice is worth

The benchmark `bm_spsc` moves 4 Mi (4,194,304) 64-bit values from a producer to a consumer per
iteration, with the threads pinned to CPUs 0 and 1. Each variant isolates one decision.
`NaiveRing` and `AcqRelRing` are the ring without cached indices, with `seq_cst` and with
acquire/release:

```{.cpp include="benchmarks/bm_spsc.cpp" snippet="naive"}
```

Measured on the book's machine (4 vCPU Intel Xeon VM at 2.30 GHz, GCC 13.3, -O2,
`bm_spsc --benchmark_repetitions=10`), in millions of items per second:

| Variant | min | median | max |
|---|---|---|---|
| `std::mutex` + `std::deque` | 4.9 | 5.2 | 5.6 |
| Ring, `seq_cst`, no cached indices | 5.5 | 7.1 | 7.6 |
| Ring, acquire/release, no cached indices | 36.4 | 61.7 | 140.4 |
| `minidaq::SpscRing` (acquire/release, cached indices) | 39.8 | 51.6 | 63.7 |
| `minidaq::MpmcQueue`, used with one producer and one consumer | 25.7 | 28.7 | 35.0 |
| `SpscRing`, batches of 16 | 142.3 | 159.0 | 227.6 |
| `SpscRing`, batches of 256 | 363.7 | 386.8 | 462.7 |

Three conclusions held in every run, with gaps far larger than the noise:

1. **The memory order is worth almost an order of magnitude.** The `seq_cst` ring barely beats a
   mutex: every store waits for the store buffer to drain, twice per item.
2. **Batching is the biggest lever of all.** Moving 256 items per index update gives seven times
   the per-item rate. A hand-off costs per synchronization, not per byte, so you pay once per
   batch. That is why MiniDAQ's pipeline passes batches, not singles.
3. **Generality costs.** The multi-producer queue pays for a compare-and-swap on every operation,
   even with one producer.

This machine does **not** answer one question: what cached indices are worth. The uncached
acquire/release ring varied from 36 to 140 M/s between runs; the cached ring stayed between 40
and 64 M/s, and once reached 363 M/s in a heap-allocated rerun. Per-item hand-off between two
threads in lockstep is very sensitive to the hypervisor, and to whether the ring settles nearly
empty, nearly full or in between. Only in between do cached indices save anything. Repeat the
comparison on bare metal with isolated cores (Chapter 4) before you conclude. Rigtorp's
`SPSCQueue` documentation calls them its key optimization, on its author's machine. Chapter 5
makes the honest summary a rule: a result that changes by 4x between repetitions is not a
result, and you report the spread with the median.

Exercise 3.1 asks for 50 M singles per second between two pinned threads. With 16-byte `Single`
values, the reference solution's per-item median was 33 M/s on this VM, and batches of 64 reached
314 M/s: batching meets the target with a large margin. Figure [](#fig-ch03-spsc) shows the table on a log scale, with the spread of every variant.

```{.figure #fig-ch03-spsc src="book/figures/plots/ch03/spsc.py" caption="Hand-off rates between two pinned threads (ten repetitions; bar the median, line from min to max). The memory order is worth almost ten times, and batching more than that again." alt="Horizontal bars on a log scale of million items per second, with a line from min to max. Mutex and deque 5.2; ring with seq_cst 7.1; ring with acquire/release 61.7, spread from 36 to 140; SpscRing with cached indices 51.6; MpmcQueue with one producer 28.7; SpscRing with batches of 16, 159; with batches of 256, 386.8." width="90%"}
```

### Multiple producers: Vyukov's bounded queue

Sometimes several threads feed one queue: in Chapter 9, one receiver thread per group of boards
feeds a merger. With two producers, "one writer per index" is gone, and the producers must agree
on slots. MiniDAQ uses Dmitry Vyukov's [bounded MPMC queue]{.idx key="MPMC queue"}
(multi-producer multi-consumer). Each slot carries a sequence number that says whose turn it is.
A producer claims a position with a CAS on `enqueue_pos_`, writes the value, then releases the
slot by storing `pos + 1` into its sequence:

```{.cpp include="minidaq/include/minidaq/pipeline/mpmc_queue.hpp" snippet="push"}
```

It has no lock and is often called lock-free, but strictly it is not even that. A producer
preempted between winning the CAS and publishing the slot blocks that slot's consumer until it
runs again. A structure where one stalled thread can stop another is blocking in the formal
sense. With pinned threads on a real-time machine such a stall is rare; on an overloaded one it
is a latency spike, and Chapter 4's histograms show it. An MPSC queue is this queue with one
consumer; a dedicated design can save the consumer's CAS. But the cost measured above (29 M/s
against 52 M/s for SPSC, both single-item) says: keep multi-producer queues off the hottest path,
and restructure as several SPSC queues where you can.

### When to use what

| Situation | Use | Why |
|---|---|---|
| Stage to stage, one thread each side, high rate | SPSC ring of batches | Cheapest correct hand-off |
| Several producers, one consumer, moderate rate | MPMC (or MPSC) queue of batches | Avoids a lock, keeps order per producer |
| Commands, configuration, state changes | `std::mutex` + `std::condition_variable_any` | Rare, needs blocking waits; simplest correct code |
| Counters read by a monitor | `std::atomic` with `relaxed` | Atomicity without ordering |
| Large configuration read by hot threads | Immutable object published through an atomic pointer, or a mutex | Readers never see a half-written object |

::: box-mistakes
- **Calling a ring from the wrong side.** Reviewing this chapter's code found a
  `Channel::release_unused()` that pushed onto the ring of empty batches *from the producer
  side*, making it a two-producer ring. No test failed, because the path was rare. The spare
  batch now stays in a producer-local slot. Write in the header which thread may call each
  function, and check every call site.
- **Non-power-of-two capacity with masking.** Round up in the constructor, as `std::bit_ceil`
  does.
- **Benchmarking per-item hand-off and calling it throughput.** Measure the batched hand-off
  you will actually use.
:::

## Pipeline design: batches, back-pressure and drop accounting

### The intuition

A pipeline is a chain of stages joined by bounded queues. Its throughput is that of its slowest
stage; its latency is the sum of stage latencies plus queueing time. Queues must be bounded: an
unbounded queue in front of a slow stage grows until memory runs out, turning a slowdown into a
crash. When a bounded queue is full, something has to give, and the design question is what.

```{.dot caption="MiniDAQ's acquisition pipeline in Chapter 3. Five threads, four channels. Each channel is a pool of pre-allocated batches that circulate between two SPSC rings: full batches flow downstream, empty ones flow back. Only the source may drop data, and only under the drop policy; every stage counts what it receives, emits, drops and filters." width="45%"}
digraph pipeline {
  rankdir=TB; nodesep=0.3; ranksep=0.3;
  node [shape=box, style="rounded,filled", fontname="Helvetica", fontsize=11, fillcolor="#eef3fb", color="#4a6fa5"];
  edge [fontname="Helvetica", fontsize=9];
  hw [label="front-end\nboards", shape=box3d, fillcolor="#f7f7f7", color="#777777"];
  src [label="source\n(block | drop)"];
  dec [label="decode\nMDQ-P1"];
  srt [label="sort\n(per batch)"];
  par [label="pair\n(window)"];
  wri [label="write\n(sink)"];
  disk [label="list-mode\nfile", shape=cylinder, fillcolor="#f7f7f7", color="#777777"];
  hw -> src [label="words"];
  src -> dec [label="Channel<uint64_t>"];
  dec -> srt [label="Channel<Single>"];
  srt -> par [label="Channel<Single>"];
  par -> wri [label="Channel<Coincidence>"];
  wri -> disk;
}
```

### Batches and channels

MiniDAQ's `Channel<T>` connects exactly one producer stage to one consumer stage. It owns a fixed
pool of `Batch<T>` objects, each a pre-sized vector plus a size and a sequence number. Two SPSC
rings carry *pointers* to batches: full ones forward, empty ones back. The producer acquires an
empty batch, fills and publishes it; the consumer receives, processes and releases it. After
construction nothing is allocated (Chapter 2's rule), and "the pipeline is full" shows in one
place only: the producer finds no empty batch.

```{.cpp include="minidaq/include/minidaq/pipeline/channel.hpp" from="// Producer side." to="queued_approx"}
```

The `closed()` comment states an essential rule. The producer publishes its last batch, then
closes the channel. A consumer that sees `receive()` return nothing and then sees `closed()` must
call `receive()` once more: the batch may have arrived between its two checks. `close()` is a
release store and `closed()` an acquire load, so seeing the flag guarantees every batch published
before it is visible. The test `ChannelStress.CloseAfterLastPublishIsNeverMissed` runs that race
200 times.

How big should a batch be? Bigger batches amortize the hand-off and per-batch work; smaller ones
cut latency and cache footprint. At 10 M singles/s, a batch of 4,096 singles holds about 0.4 ms
of data, and 64 batches per channel about 26 ms: comfortable for disk hiccups, negligible for a
display updated every second. The measurement below shows the per-stage cost matters as much as
the hand-off.

### Back-pressure or drop: the policy is a requirement

When the source finds no empty batch, it has two choices. With **back-pressure** it waits, and
the delay propagates upstream: to the network stack, the switch buffers and finally the boards'
FIFOs. On a flow-controlled link (TCP, or a custom protocol with credits) that is lossless until
the hardware buffers overflow. With **drop**, the source still reads the data, so the boards never
stall, but it throws the batch away and counts every word.

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="source"}
```

Neither policy is correct in the abstract; it depends on what the front-end does when it is not
drained. assumption: confirm with team whether the boards have flow control, how deep their
buffers are, and whether losing a burst or stalling the detector is the lesser harm. What *is*
non-negotiable: a loss is counted where it happens, and reported. Dead-time and randoms
corrections in quantitative PET assume you know how much data was lost (Chapter 11). Exercise 3.5
implements three policies (reject, drop newest, drop oldest) with exact accounting, and discusses
why only the entry stage may drop at all.

**Stages inside the PC always block.** If the writer falls behind, the pair stage waits for an
empty batch, then the sort stage, and so on back to the source, where the policy decides. That
answers this chapter's second check-yourself question. The DAQ applies back-pressure up to one
deliberate decision point, never drops silently in the middle, and raises an alarm when the drop
counter moves. Figure [](#fig-ch03-backpressure) shows the one decision point.

```{.figure #fig-ch03-backpressure src="book/figures/tikz/ch03/backpressure.tex" caption="Back-pressure inside the PC, one decision at the entry. When the writer falls behind, every stage waits for an empty batch in turn, back to the source; only there does the policy choose between stalling the boards and dropping with a count." alt="A row: the boards' FIFOs, the source highlighted, decode, sort, pair, and write marked as falling behind. Arrows under the row run backwards from write to the source: inside the PC every stage blocks, and waiting propagates back. A dashed arrow from the source back to the boards says waits propagate to hardware. Under the source: the decision point; back-pressure waits and stalls the boards when they fill, drop reads, discards and counts." width="95%"}
```

### Keeping accounts

Every stage owns a `StageStats` on its own cache line. With a single writer, relaxed atomic
increments suffice, and the control API reads them without stopping the pipeline (Chapter 6).
Keep two counters apart:

- `items_dropped`: data lost because the system was too slow. Only the source, only under the
  drop policy.
- `items_filtered`: data removed *by design*. Invalid words rejected by the decoder, singles that
  found no coincidence partner.

The test `Pipeline.MatchesSingleThreadedReference` checks the books at every boundary. Source
`in == out + dropped`. Decode `in == out + dropped + filtered`. Sort `in == out`. Pair
`in == 2 * out + filtered`, since two singles make one coincidence. Write receives exactly what
pair emitted. A first draft of Exercise 3.3 stated `in == out + dropped` for every stage, and the
reference solution failed at once: the pair stage turns 300,000 singles into about 73,000
coincidences. A test written as an equation finds a wrong specification as fast as a wrong
implementation.

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="decode"}
```

### Determinism: sort by a total order

The Chapter 3 sort stage simply sorts each batch by time; Chapter 10 replaces it with a proper
merge. Even so, it taught a lesson in review. The first version sorted by time only, and the test
comparing threaded output with a single-threaded reference failed on coincidence number 998.
MDQ-P1 time has 5 ps resolution, so at 10 M singles/s two singles now and then share a
timestamp. `std::sort` is not stable, so equal elements came out in an unspecified order, and the
pairing changed. The fix is a total order:

```{.cpp include="minidaq/include/minidaq/pipeline/acquisition_pipeline.hpp" snippet="order"}
```

Reproducibility is not a nicety. If two runs over the same input differ, a regression test
cannot tell a bug from noise, and a field problem cannot be reproduced from a recorded raw file.
(The fix left a gap no unit test could see: two singles with one time that fall into two
batches. A system test found it much later; Chapter 19 tells that story.)

### Measured: the pipeline runs at the speed of its slowest stage

`bm_pipeline` pushes 8 Mi pre-generated MDQ-P1 words through the five-stage pipeline (book's
machine, GCC 13.3, -O2, five threads on four vCPUs, five repetitions), in millions of words per
second:

| Batch size | Batches per channel | min | median | max |
|---|---|---|---|---|
| 64 | 64 | 40.1 | 42.6 | 43.6 |
| 512 | 64 | 45.5 | 47.3 | 48.3 |
| 4,096 | 64 | 32.6 | 33.1 | 33.7 |
| 4,096 | 8 | (one run) | 34.4 | |

Why is the largest batch slowest? The first hypothesis was cache footprint: 64 batches of 4,096
singles is 4 MiB per channel, far beyond the 2 MiB L2. But 8 batches barely helped, so that
hypothesis is wrong. Timing the stages separately finds the cause. Decoding runs at 230 to 260 M
words/s here (one run per batch size, at this chapter's tag; Chapter 5's dedicated benchmark
measures 330), so it is not the problem. Sorting a batch alone runs at about 90 M singles/s for
batches of 64, 42 to 50 for 512, and 35 to 37 for 4,096. Sorting is O(n log n), so its cost *per
single* grows with batch size; at 4,096 the sort stage alone sets the pipeline's speed. At 64
sorting is cheap, and the hand-off and scheduling overhead of five threads on four cores
dominates. Exercise 3.3 adds busy-time accounting, so the pipeline reports its own bottleneck.
Chapter 5 uses a profiler and finds the sort also three times slower than it had to be.

Even the slowest configuration handles 33 M words/s: more than three times the 10 M singles/s
this book uses as its working rate (assumption: confirm with team), but only just above Chapter
2's high-activity estimate of 30 M. No margin at all. Expect better on the real acquisition PC,
with pinned cores and no hypervisor, and measure it. Figure [](#fig-ch03-batches) shows the pipeline and its sort stage against the batch size.

```{.figure #fig-ch03-batches src="book/figures/plots/ch03/batches.py" caption="The five-stage pipeline against the batch size, and the sort stage timed alone. At 4,096 singles per batch the sort sets the pipeline's speed; at 64 the hand-offs do." alt="A line chart against singles per batch, 64, 512 and 4,096. The whole pipeline runs at 42.6, 47.3 and 33.1 million singles per second, with a narrow band for min to max. The sort stage alone falls from about 90 to about 46 and 36. A dotted line at 30 million marks Chapter 2's high-activity estimate, just under the slowest point." width="62%"}
```

::: box-mistakes
- **Unbounded queues.** A `std::queue` between stages grows during every disk hiccup until it
  takes the machine down. Every queue has a capacity, and every capacity a reason.
- **Dropping in the middle.** It is invisible to the hardware counters and breaks dead-time
  accounting. Drop at the entry or not at all.
- **Counting at the wrong place.** Count a drop in the statement that decides it; a counter
  updated "later" misses the early-exit path.
:::

## Testing concurrent code: TSan, stress tests, latches and barriers

### The intuition

A concurrency bug belongs to an interleaving, and interleavings are astronomically many. A
passing test says only that the ones it ran were fine. Two things improve the odds. *Stress
tests* make bad interleavings likely: small queues, many iterations, payloads that reveal loss
and reordering. *Race detectors* such as ThreadSanitizer report a race even when it did no harm
in this run. Neither proves absence of bugs. Together with code whose synchronization you can
point to, they are the best evidence you can produce.

### ThreadSanitizer

Chapter F5 shows how [ThreadSanitizer]{.idx key="ThreadSanitizer (TSan)"} (TSan,
`-fsanitize=thread`) tracks happens-before and reports two unordered accesses with both stacks.
The Clang documentation quotes a 5x to 15x slowdown and 5x to 10x memory: too slow for
production, fine for CI. TSan cannot share a build with AddressSanitizer, so MiniDAQ has separate
`asan-ubsan` and `tsan` presets and CI runs both.

Exercise 3.2 seeds two races. Here is TSan's report for the first, two decoder threads
incrementing the same histogram bin (abridged; the full report is in the solution's
`REPORT.md`):

```text
WARNING: ThreadSanitizer: data race
  Write of size 8 at 0x7ffec91e6618 by thread T2:
    #0 ex::EnergyMonitor::record(float) .../starter/monitor.hpp:24:48
  Previous write of size 8 at 0x7ffec91e6618 by thread T1:
    #0 ex::EnergyMonitor::record(float) .../starter/monitor.hpp:24:48
  Location is stack of main thread.
```

Read a report from the top: the two accesses, the variable (the location line), then the thread
creation stacks that tell you *which* threads. The fix is almost never "add a mutex around this
line". Ask which thread should own the data, and what ordering the readers need.

### What TSan missed, and why the preset builds at -O0

The second seeded race publishes a configuration through a relaxed flag. Under the `tsan` preset
as first configured, at -O2 like most sanitizer setups, TSan **never reported it**. The test even
saw a torn window (a new `low` with an old `high`) in one of ten runs, so the race was real.
Investigation with Clang 18 showed:

| Monitor object | -O0 | -O1 | -O2 | -O3 |
|---|---|---|---|---|
| on the stack of the test | reported 3/3 | 0/6 | 0/6 | 0/6 |
| on the heap | reported 4/4 | not measured | reported 4/4 | not measured |
| static | not measured | not measured | reported 4/4 | not measured |

In the optimized builds, the reader's two `float` loads from the stack object were not
instrumented at all (the LLVM IR has no `__tsan_read` call before them), although the object's
address reached the other thread through a lambda capture. The book did not trace the cause
inside LLVM. Its TSan pass skips stack objects that escape analysis considers local to one
thread, and this object was evidently judged so. The consequences for MiniDAQ are concrete. The
`tsan` preset now builds at -O0, the exercise test keeps the shared object on the heap, and the
review checklist says: **a clean TSan run is evidence, not proof**. TSan also cannot see races in
code that does not run, or atomicity violations built from atomic operations, such as
check-then-act on two atomics.

### Stress tests that find bugs

A good concurrent stress test has five properties, each visible in `minidaq/tests/unit/`:

1. **Small capacities.** A ring of 1,024 slots fills and empties constantly. A channel of 2 to 8
   batches makes "full" and "closed" happen often.
2. **Payloads that encode their identity.** Sequence numbers (and a second field derived from
   them, such as `~i`) reveal lost, duplicated, reordered and torn items.
3. **A reference.** `Pipeline.MatchesSingleThreadedReference` computes the expected
   coincidences with a plain loop over the same words and compares element by element.
4. **Repetition of the dangerous moment.** The close/drain race happens once per run, so the
   test runs it 200 times:

   ```{.cpp include="minidaq/tests/unit/test_channel.cpp" from="TEST(ChannelStress, CloseAfterLastPublishIsNeverMissed)" to="=}"}
   ```

5. **A deadline.** A broken queue makes a stress test spin forever, and a hung CI job says
   nothing. The first tests of Exercise 3.1 did exactly that against the unfinished starter. They
   now give up after 30 seconds and release the producer through a scope guard, so the failure
   is a clear message, not a timeout.

### std::latch and std::barrier

Chapter F5 introduces both. A [`std::latch`]{.idx key="latch"} is a single-use countdown: the
right tool to start all stages at the same moment in a benchmark or stress test. A
[`std::barrier`]{.idx key="barrier"} is reusable and runs a completion function once per phase,
after every participant arrives and before any is released. Iterative calibrations that
alternate "every worker computes" and "one step merges" map onto it directly. The barrier orders
every worker's writes before the completion function, and its writes before the next phase, so
the completion function can read and reset per-worker partial results without atomics:

```{.cpp include="exercises/ch03/e4_latch_barrier/solution/sync.hpp" snippet="barrier"}
```

::: box-mistakes
- **Trusting a green run.** Run stress tests many times (`ctest --repeat until-fail:50`) and
  under TSan, and read the code for the release/acquire pairs anyway.
- **Tests without timeouts.** A hang is the most common symptom of a concurrency bug. Every
  concurrent test needs a deadline, and every thread a way to be released.
- **`sleep_for` as synchronization.** It is a race with a long fuse. Use a latch.
- **Ignoring TSan reports "because it's only a counter".** A racy counter is undefined
  behavior, and it hides real reports in the noise. Make it atomic.
:::

::: box-regulated
Concurrency is where software risk analysis and code review meet.

- **Unit acceptance criteria.** For class C software, IEC 62304 asks for additional unit
  acceptance criteria, among them proper event sequence, data and control flow, and planned
  resource allocation (clause 5.5.4). This chapter's thread ownership rules, queue capacities
  and drain-on-stop sequence are such criteria. Write them in the detailed design, where
  reviewers can check code against them.
- **Data loss is a hazard input.** Silently dropped batches bias count rates and quantitative
  values. The drop policy and its counters are risk controls, verified by the tests of
  `in == out + dropped + filtered` at every stage (Chapters 14 and 15).
- **Tools are part of the evidence.** A claim of "race-free under the tested scenarios" records
  the TSan build configuration with it. The -O0 finding is the kind of tool limitation a
  verification plan should mention.
- **SOUP.** The standard library's threading and atomics are SOUP like any library you did not
  develop. Record the toolchain version in the SOUP list (Chapter 14).
:::

::: box-askteam
1. How many threads does the current acquisition software run, which ones are on the hot path,
   and how do they communicate (locks, queues, shared memory)?
2. What happens today when the writer falls behind? Is there back-pressure to the front-end,
   and do the boards have flow control and how much buffering?
3. Where are data losses counted, and do the counts reach the acquisition log and the
   service tools?
4. Is ThreadSanitizer (or another race detector) run in CI, and on which tests?
5. Has the team ever had a race condition in the field? How was it found and fixed?
:::

## Exercises {.unnumbered}

**Exercise 3.1 (M): An SPSC ring for singles.** *Goal:* implement a lock-free SPSC ring of `Single`
with single and batched push/pop, and reach at least 50 M singles per second between two pinned
threads. *Time:* 2 to 3 hours. The starter, the acceptance tests and the hints are in
`exercises/ch03/e1_spsc_ring/`.

**Exercise 3.2 (M): Catch a seeded race with ThreadSanitizer.** *Goal:* find the two data races in
`EnergyMonitor` with TSan, fix them with the weakest correct synchronization, and write a report
with the TSan excerpts, causes and fixes. *Time:* 90 minutes. The starter, the acceptance tests and
the hints are in `exercises/ch03/e2_seeded_race/`.

**Exercise 3.3 (H): A four-stage pipeline that reports on itself.** *Goal:* decode, sort, pair and
write on four threads with bounded queues. Each stage reports items in, out, dropped and filtered,
and busy time. *Time:* 4 to 6 hours. The starter, the acceptance tests and the hints are in
`exercises/ch03/e3_four_stage_pipeline/`.

**Exercise 3.4 (E, extra): Start together, step together.** *Goal:* use `std::latch` to start `n`
threads at once and `std::barrier` with a completion function to run phased sums. *Time:* 45
minutes. The starter, the acceptance tests and the hints are in `exercises/ch03/e4_latch_barrier/`.

**Exercise 3.5 (M, extra): Drop policies you can account for.** *Goal:* implement reject,
drop-newest and drop-oldest with exact accounting, plus loss detection from batch sequence numbers.
*Time:* 90 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch03/e5_drop_policy/`.

**Exercise 3.6 (M, extra): Shut down a waiting worker promptly.** *Goal:* a worker thread that
blocks on `std::condition_variable_any` with its stop token, drains queued items on stop and refuses
new ones. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch03/e6_stop_token/`.

## MiniDAQ milestone: a threaded acquisition pipeline {.unnumbered}

::: box-milestone
**Goal.** The acquisition core becomes a five-thread pipeline (source, decode, sort, pair,
write) connected by lock-free channels of pre-allocated batches, with per-stage counters that
account for every item, a block or drop policy at the entry, and a drain-on-stop shutdown.
**Start:** tag `ch02`. **End:** tag `ch03`.
:::

1. Add the pipeline headers under `minidaq/include/minidaq/pipeline/`: `spsc_ring.hpp`,
   `mpmc_queue.hpp`, `backoff.hpp`, `channel.hpp`, `stage_stats.hpp` and
   `acquisition_pipeline.hpp`, plus `minidaq/src/pipeline/acquisition_pipeline.cpp`.
2. Add the synthetic source `minidaq/include/minidaq/sim/synthetic_source.hpp` and its `.cpp`.
   It emits a Poisson stream of MDQ-P1 words with about 30% partner singles. This is not physics;
   Chapter 8 replaces it.
3. Link `Threads::Threads` publicly from `minidaq_core`.
4. Add the unit tests `test_spsc_ring.cpp`, `test_mpmc_queue.cpp`, `test_channel.cpp`,
   `test_pipeline.cpp` and `test_memory_model.cpp`, with stress tests sized to finish in seconds
   under TSan.
5. Add the `tsan` preset (Clang, -O0, `-fsanitize=thread`) to `ci/run_all.sh` and to the CI
   matrix.
6. Add `benchmarks/bm_spsc.cpp` and `benchmarks/bm_pipeline.cpp`. Record your machine's numbers
   in your learning log: CPU, compiler, flags, pinning, and median and spread over at least five
   repetitions.

**Definition of done.** `ci/run_all.sh` is green on all four presets (debug, clang-release,
asan-ubsan, tsan). The pipeline tests `MatchesSingleThreadedReference` and
`DropPolicyCountsEveryLostWord` pass 50 times in a row (with `ctest --preset tsan -R Pipeline`
and `--repeat until-fail:50`). `bm_pipeline` moves more than 10 M words/s in a Release build
on your machine. Tag `ch03`.

## Summary {.unnumbered}

- A data race is undefined behavior. Every cross-thread access needs a happens-before edge,
  usually a release store observed by an acquire load.
- SPSC rings need only acquire/release; `seq_cst` matters only for algorithms that order a
  store before a load of another variable.
- Hand off batches: about 5 M items/s through a mutex queue, 50 through an acquire/release
  ring, 390 in batches of 256.
- Report the median and the spread of noisy benchmarks, and confirm on bare metal.
- Bound every queue, block inside the PC, and decide drop-or-block once, at the entry.
- Count every item: `in == out + dropped + filtered` at every boundary, with "lost" apart from
  "removed by design".
- Stop the source, then drain. Sort by a total order, so runs are reproducible.
- Run TSan in CI (at -O0, after a measured blind spot), and stress tests with small
  capacities, identity payloads, references and deadlines.

## Further reading {.unnumbered}

- Anthony Williams, *C++ Concurrency in Action*, 2nd edition, Manning, 2019. The standard
  reference for the memory model, atomics and lock-free design in C++.
- Erik Rigtorp, `SPSCQueue`, <https://github.com/rigtorp/SPSCQueue>. A compact, well-explained
  SPSC ring. Compare it with `spsc_ring.hpp`.
- Jeff Preshing, "Acquire and Release Semantics", 2012,
  <https://preshing.com/20120913/acquire-and-release-semantics/>, and the rest of his series on
  lock-free programming.
- Dmitry Vyukov, "Bounded MPMC queue",
  <https://www.1024cores.net/home/lock-free-algorithms/queues/bounded-mpmc-queue>.
