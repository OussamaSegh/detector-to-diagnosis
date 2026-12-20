# Concurrency and lock-free pipelines {#ch03}

::: box-why
A data acquisition system (DAQ) is a pipeline: receive, decode, sort, pair, write, each stage on its
own core, talking through queues. It needs nanosecond hand-offs, a shutdown that loses no data, and
an answer to "what if the disk is slower than the detector?". A phantom run's file held 0.3% fewer
coincidences than the hardware sent, with no error logged; the writer had warned of slow disk writes
while the decoder's "dropped" counter read zero. The fix took an afternoon; finding it took a week.
:::

**Before you start.** Chapters 1 and 2 (`Single`, MDQ-P1, false sharing) and Chapter F5's threads,
mutexes and condition variables. No prior experience with atomics. Reading: about 3.5 hours.
Exercises: 10 to 14 hours, of which Exercise 3.3 alone takes 4 to 6. Milestone: 3 hours.

## Threads, std::jthread and stop tokens

### The intuition

This section shows how MiniDAQ's pipeline uses Chapter F5's threads, `std::jthread`, condition
variables and stop tokens: a few long-lived threads, one per stage, never one per packet or batch.

### std::jthread: a thread that cleans up after itself

A [`std::jthread`]{.idx key="jthread"} requests a stop and joins in its destructor, and passes a
[stop token]{.idx key="stop token"}, a cooperative cancellation flag, to its function. MiniDAQ
starts its five stages like this:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" from="void AcquisitionPipeline::start()" to="=}"}
```

Two design choices matter. Consumers start before producers, so the source never fills a queue
nobody reads. And only the source receives a stop token: stopping a pipeline means stopping the
*input*, and every later stage runs until its input is closed and drained, so a stop never discards
accepted data. Figure [](#fig-ch03-jthread) shows the order.

```{.figure #fig-ch03-jthread src="book/figures/tikz/ch03/jthread.tex" caption="Starting and stopping the pipeline. The consumers start first and the source last; only the source has a stop token, and every later stage ends because its input ends." alt="Five boxes in a row, source, decode, sort, pair and write, joined by arrows, numbered in start order: write first, source fifth. A stop token points only at the source. A note says that on stop the source ends its input, each stage drains what it accepted, sees its input closed and returns, so no accepted data is discarded, and each std::jthread's destructor then requests stop and joins, so an early return cannot call std::terminate." width="90%"}
```

### Waiting without polling: condition_variable_any and stop tokens

A waiting stage can spin (burns a core), sleep in a loop (adds latency) or block on a
[condition variable]{.idx}. `std::condition_variable_any` waits on a predicate *and* a stop token,
so a blocked worker still wakes for a stop. Exercise 3.6 builds a worker on it:

```{.cpp include="exercises/ch03/e6_stop_token/solution/worker.hpp" from="void run(std::stop_token st) {" to="=}"}
```

When the wait returns, an empty queue means "stopped and drained"; anything else is work, handled
without the lock (Chapter F5).

MiniDAQ's hot-path stages avoid condition variables: a notify costs a system call when a thread
waits, fine at 10,000 batches per second, not at 10 million items. They use the `Backoff` policy:
spin (with x86's `PAUSE` instruction, which frees resources for the other hyper-thread), then yield,
then sleep for short intervals. On an isolated core under Chapter 4's real-time profile, spin only;
on a shared CI runner, sleeping keeps idle stages from starving busy ones. The class `Backoff`, in
`minidaq/include/minidaq/pipeline/backoff.hpp`, counts its pauses; `reset()` starts over:

```{.cpp include="minidaq/include/minidaq/pipeline/backoff.hpp" from="void pause() noexcept {" to="=}"}
```

### Thread pools: right for reconstruction, wrong for acquisition

A [thread pool]{.idx} (Chapter F5) suits reconstruction (image slices, normalization factors, Monte
Carlo batches) but not a DAQ pipeline: order matters (batch 1001 is paired after batch 1000), stage
latency must be bounded, and each stage's state (the time unwrapper, the carried single, the open
file) belongs to one thread. A stage too slow for one core is split by data (boards 0 to 11 on one
thread, 12 to 23 on another) and merged downstream (Chapter 9).

::: box-mistakes
- **Stopping every stage at once.** Batches in flight are lost without a count. Stop the
  source, then let each stage drain and close its output.
:::

## The memory model: atomics, orders and happens-before

### The intuition

Compilers reorder memory accesses, CPUs execute out of order and buffer stores, and each core sees
memory through its own caches. The [C++ memory model]{.idx key="memory model"} says which
reorderings you can observe and how to forbid them. Its key rule, from Chapter F5: **a
[data race]{.idx} is undefined behavior**; the compiler may read a struct as one 8-byte word in one
build and two 4-byte words in another.

### Happens-before, in one picture

[Happens-before]{.idx key="happens-before"} is the order the model guarantees: program order within
a thread and, between threads, mainly a **release** observed by an **acquire**. If thread P writes
data and then stores a flag with `memory_order_release`, and thread C loads the flag with
`memory_order_acquire` and sees the value, everything P wrote before the store happens-before
everything C does after the load: the [message-passing]{.idx key="message passing"} pattern under
every queue in this chapter.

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

Every `std::atomic` operation defaults to `seq_cst`, the easiest to reason about and, on x86, the
costliest for stores: acquire loads and release stores are plain `MOV`s, but a `seq_cst` store is an
`XCHG` (or `MOV` plus `MFENCE`) that drains the store buffer. On AArch64, acquire and release map to
`LDAR` and `STLR`.

### What seq_cst buys: store buffering, measured

What does `seq_cst` forbid that acquire/release allows? The classic case is
[store buffering]{.idx key="store buffering"}: two threads each store to one variable, then load the
other. Under `seq_cst` at least one sees the other's store; under acquire/release both can read the
old value, because a store waits in the store buffer while a later load of another variable
completes. The heart of `store_buffering()` in `minidaq/tests/unit/test_memory_model.cpp`, with
the two orders as template parameters:

```{.cpp include="minidaq/tests/unit/test_memory_model.cpp" from="std::jthread b([&] {" to="=}"}
```

On the book's machine (4 vCPU Intel Xeon VM at 2.30 GHz, GCC 13.3, -O2), five runs of one million
trials gave 2, 7, 4, 11 and 5 "both read zero" outcomes with acquire/release, and 0 every time
with `seq_cst`. A one-in-200,000 event happens many times per second in a DAQ.

An SPSC queue needs no `seq_cst`: each decision ("is there data?", "is there space?") reads one
index written by one thread. Dekker-style mutual exclusion and some hazard-pointer schemes rely on
store-then-load order across *different* variables and need `seq_cst` or fences.
Figure [](#fig-ch03-storebuffer) shows the store-buffering case.

```{.figure #fig-ch03-storebuffer src="book/figures/tikz/ch03/storebuffer.tex" caption="Store buffering. Each thread stores one variable and then loads the other; while the stores wait in the cores' store buffers, both loads can read 0 under acquire/release, never under seq_cst." alt="Two threads side by side. Thread 1 does x.store(1) then r1 = y.load(); thread 2 does y.store(1) then r2 = x.load(). Each store goes into a store buffer drawn between them, x equals 1 in store buffer 1 and y equals 1 in store buffer 2. Below: with acquire/release, r1 and r2 can both be 0, 2 to 11 times per million trials here; with seq_cst at least one thread sees the other's store, 0 times." width="75%"}
```

### Fences, briefly

`std::atomic_thread_fence(order)` orders without an atomic variable of its own. MiniDAQ uses none:
an explicit order on the variable that carries the information is easier to review, and
reviewability is a safety property.

### The ABA problem

Chapter F7 explains the [ABA problem]{.idx key="ABA problem"} of compare-and-swap (CAS) on pointers.
MiniDAQ's queues avoid it by design: the SPSC ring's 64-bit indices never repeat in practice (at a
billion operations per second, 2^64 takes about 584 years), the multi-producer queue below uses
per-slot sequence numbers, and neither frees memory while running.

::: box-mistakes
- **Relaxed flags that publish data.** The reader can see the flag and stale data; Exercise 3.2
  seeds exactly this bug.
- **`volatile` for threads.** No atomicity, no ordering: it is for memory-mapped hardware registers.
- **Reasoning from x86.** A missing acquire often works on x86 and fails on ARM, or at -O2: if you
  cannot name the release/acquire pair that orders an access, the code is wrong.
:::

## Ring buffers: SPSC, MPMC and batching

### The intuition

A [ring buffer]{.idx} is an array used as a circular queue (Chapter F7): the producer writes at
`tail`, the consumer reads at `head`, and each index has one writer, so the single-producer
single-consumer case needs only loads and stores with the right orders (Leslie Lamport, 1983).
MiniDAQ's version follows Erik Rigtorp's `SPSCQueue`.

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
The indices grow without bound and wrap modulo 2^64, so `tail - head` is always the item count and
"full" stays distinct from "empty" without a wasted slot.

**Separate cache lines** for `head` and `tail`, against Chapter 2's false sharing.

```{.cpp include="minidaq/include/minidaq/pipeline/spsc_ring.hpp" snippet="layout"}
```

**Cached indices.** The producer keeps a private copy of `head`, a line the consumer keeps writing,
and re-reads the shared one only when the copy says "full"; the consumer does the same with `tail`.

**Memory orders.** Each side reads its own index `relaxed` (nobody else writes it), reads the
other side's index with `acquire`, and publishes its own with `release`:

```{.cpp include="minidaq/include/minidaq/pipeline/spsc_ring.hpp" snippet="push"}
```

```{.cpp include="minidaq/include/minidaq/pipeline/spsc_ring.hpp" snippet="pop"}
```

Read the pairs. The producer's release store of `tail + 1` publishes the slot, and the consumer's
acquire load of `tail` makes it visible. The consumer's release store of `head + 1` says "done
reading this slot"; without it, the producer could overwrite a slot still being read.

### Measured: what each choice is worth

The benchmark `bm_spsc` moves 4 Mi (4,194,304) 64-bit values per iteration between a producer and a
consumer pinned to CPUs 0 and 1. `NaiveRing` and `AcqRelRing` are the ring without cached indices,
with `seq_cst` and with acquire/release. Both instantiate `UncachedRing` in
`benchmarks/bm_spsc.cpp`, whose push loads the consumer's `head` on every call:

```{.cpp include="benchmarks/bm_spsc.cpp" from="const std::size_t t = tail_.load(std::memory_order_relaxed);" to="tail_.store(t + 1, Store);"}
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

Three conclusions held in every run, far beyond the noise:

1. **The memory order is worth almost an order of magnitude.** The `seq_cst` ring barely beats a
   mutex: each store drains the store buffer, twice per item.
2. **Batching is the biggest lever of all.** A hand-off costs per synchronization, not per byte, so
   256 items per index update give seven times the per-item rate. MiniDAQ passes batches, not
   singles.
3. **Generality costs.** The multi-producer queue pays a compare-and-swap on every operation, even
   with one producer.

This machine does **not** say what cached indices are worth: the uncached ring varied from 36 to 140
M/s between runs, the cached one stayed between 40 and 64 M/s and once reached 363 M/s in a
heap-allocated rerun. Lockstep hand-off is sensitive to the hypervisor and to whether the ring
settles nearly empty or nearly full; repeat it on bare metal with isolated cores (Chapter 4). A
result that changes by 4x between repetitions is not a result: report the spread with the median
(Chapter 5).

Exercise 3.1 asks for 50 M singles per second between two pinned threads. The reference solution's
per-item median was 33 M/s on this VM, and batches of 64 reached 314 M/s.
Figure [](#fig-ch03-spsc) shows the table on a log scale, with the spread of every variant.

```{.figure #fig-ch03-spsc src="book/figures/plots/ch03/spsc.py" caption="Hand-off rates between two pinned threads (ten repetitions; bar the median, line from min to max). The memory order is worth almost ten times, and batching more than that again." alt="Horizontal bars on a log scale of million items per second, with a line from min to max. Mutex and deque 5.2; ring with seq_cst 7.1; ring with acquire/release 61.7, spread from 36 to 140; SpscRing with cached indices 51.6; MpmcQueue with one producer 28.7; SpscRing with batches of 16, 159; with batches of 256, 386.8." width="90%"}
```

### Multiple producers: Vyukov's bounded queue

In Chapter 9, one receiver thread per group of boards feeds a merger. For several producers MiniDAQ
uses Dmitry Vyukov's [bounded MPMC queue]{.idx key="MPMC queue"} (multi-producer multi-consumer):
each slot carries a sequence number that says whose turn it is. A producer claims a position with a
CAS on `enqueue_pos_`, writes the value, then releases the slot by storing `pos + 1` into its
sequence:

```{.cpp include="minidaq/include/minidaq/pipeline/mpmc_queue.hpp" snippet="push"}
```

It has no lock but is not strictly lock-free: a producer preempted between its CAS and publishing
the slot blocks that slot's consumer (Chapter F7's progress guarantees), a latency spike on an
overloaded machine. At 29 M/s against 52 M/s for SPSC, both single-item, keep it off the hottest
path and use several SPSC queues where you can.

### When to use what

| Situation | Use | Why |
|---|---|---|
| Stage to stage, one thread each side, high rate | SPSC ring of batches | Cheapest correct hand-off |
| Several producers, one consumer, moderate rate | MPMC (or MPSC) queue of batches | Avoids a lock, keeps order per producer |
| Commands, configuration, state changes | `std::mutex` + `std::condition_variable_any` | Rare, needs blocking waits; simplest correct code |
| Counters read by a monitor | `std::atomic` with `relaxed` | Atomicity without ordering |
| Large configuration read by hot threads | Immutable object published through an atomic pointer, or a mutex | Readers never see a half-written object |

::: box-mistakes
- **Calling a ring from the wrong side.** Review found a `Channel::release_unused()` that pushed
  empty batches *from the producer side*, making a two-producer ring; no test failed, because the
  path was rare. Write in the header which thread may call each function, and check every call site.
- **Non-power-of-two capacity with masking.** Round up in the constructor with `std::bit_ceil`.
- **Benchmarking per-item hand-off and calling it throughput.** Measure the batched hand-off you
  will use.
:::

## Pipeline design: batches, back-pressure and drop accounting

### The intuition

A pipeline is a chain of stages joined by bounded queues: its throughput is its slowest stage's, its
latency the sum of stage latencies plus queueing. An unbounded queue before a slow stage grows until
memory runs out, turning a slowdown into a crash. When a bounded queue is full, something has to
give: the design question is what.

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

MiniDAQ's `Channel<T>` connects one producer stage to one consumer stage. It owns a fixed pool of
`Batch<T>` objects (a pre-sized vector, a size and a sequence number), and two SPSC rings carry
*pointers* to them: full ones forward, empty ones back. Nothing is allocated after construction, and
"the pipeline is full" shows in one place: the producer finds no empty batch. The producer side,
`acquire()`, `publish()`, `release_unused()` and `close()`, is in
`minidaq/include/minidaq/pipeline/channel.hpp`; the consumer side is:

```{.cpp include="minidaq/include/minidaq/pipeline/channel.hpp" from="// Consumer side." to="closed_.load("}
```

The `closed()` comment states an essential rule: a consumer that sees `receive()` return nothing and
then `closed()` must call `receive()` once more, since the last batch may have arrived between its
two checks. `close()` is a release store and `closed()` an acquire load, so every batch published
before the flag is visible. The test `ChannelStress.CloseAfterLastPublishIsNeverMissed` runs that
race 200 times.

Bigger batches amortize the hand-off; smaller ones cut latency and cache footprint. At 10 M
singles/s, a batch of 4,096 singles holds about 0.4 ms of data, and 64 batches per channel about
26 ms: comfortable for disk hiccups.

### Back-pressure or drop: the policy is a requirement

When the source finds no empty batch, it can apply **back-pressure**: wait, and let the delay
propagate to the network stack, the switch buffers and the boards' FIFOs, lossless on a
flow-controlled link until the hardware buffers overflow. Or it can **drop**: still read the data,
so the boards never stall, but throw the batch away and count every word. The drop branch of
`AcquisitionPipeline::run_source()` (`minidaq/src/pipeline/acquisition_pipeline.cpp`):

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" from="b = words_.acquire();" to="=}"}
```

Under back-pressure the source instead counts an output stall and pauses until a batch comes back.

Which policy is right depends on the front-end. assumption: confirm with team whether the boards
have flow control, how deep their buffers are, and whether losing a burst or stalling the detector
is the lesser harm. Non-negotiable: a loss is counted where it happens and reported, because
dead-time and randoms corrections need to know how much data was lost (Chapter 11). Exercise 3.5
implements three drop policies with exact accounting.

**Stages inside the PC always block.** If the writer falls behind, the pair stage waits for an empty
batch, then the sort stage, back to the source, where the policy decides. Nothing drops silently in
the middle, and an alarm fires when the drop counter moves. Figure [](#fig-ch03-backpressure) shows
the one decision point.

```{.figure #fig-ch03-backpressure src="book/figures/tikz/ch03/backpressure.tex" caption="Back-pressure inside the PC, one decision at the entry. When the writer falls behind, every stage waits for an empty batch in turn, back to the source; only there does the policy choose between stalling the boards and dropping with a count." alt="A row: the boards' FIFOs, the source highlighted, decode, sort, pair, and write marked as falling behind. Arrows under the row run backwards from write to the source: inside the PC every stage blocks, and waiting propagates back. A dashed arrow from the source back to the boards says waits propagate to hardware. Under the source: the decision point; back-pressure waits and stalls the boards when they fill, drop reads, discards and counts." width="95%"}
```

### Keeping accounts

Every stage owns a `StageStats` on its own cache line, with relaxed atomic increments the control
API reads without stopping the pipeline (Chapter 6). Keep two counters apart:

- `items_dropped`: data lost because the system was too slow; only the source, only under the drop
  policy.
- `items_filtered`: data removed *by design*: invalid words rejected by the decoder, singles that
  found no coincidence partner.

The test `Pipeline.MatchesSingleThreadedReference` checks the books at every boundary. Source
`in == out + dropped`. Decode `in == out + dropped + filtered`. Sort `in == out`. Pair
`in == 2 * out + filtered`, since two singles make one coincidence. A first draft of Exercise 3.3
stated `in == out + dropped` for every stage, and the reference solution failed at once: an equation
finds a wrong specification as fast as a wrong implementation. The decode stage, in the same file,
keeps its books like this:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" from="out->size = decoder.decode(" to="markers_.fetch_add("}
```

### Determinism: sort by a total order

This chapter's sort stage sorts each batch by time (Chapter 10 replaces it with a merge). Sorting by
time only, the test against a single-threaded reference failed on coincidence number 998: at 5 ps
resolution and 10 M singles/s two singles now and then share a timestamp, and `std::sort` is not
stable. The fix is a total order (Chapter F1):

```{.cpp include="minidaq/include/minidaq/pipeline/acquisition_pipeline.hpp" snippet="order"}
```

If two runs over the same input differ, a regression test cannot tell a bug from noise, and a field
problem cannot be reproduced from a recorded raw file. (Two singles with one time in two batches
still escaped; Chapter 19 tells that story.)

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

Why is the largest batch slowest? Cache footprint was the first hypothesis, but 8 batches barely
helped; timing the stages separately found the cause. Decoding runs at 230 to 260 M words/s here
(Chapter 5's dedicated benchmark measures 330). Sorting a batch alone runs at about 90 M singles/s
for batches of 64, 42 to 50 for 512, and 35 to 37 for 4,096: O(n log n) grows *per single* with
batch size, so at 4,096 the sort stage sets the pace. At 64, the hand-off and scheduling of five
threads on four cores dominate. Exercise 3.3 adds busy-time accounting, and Chapter 5's profiler
finds the sort three times slower than it had to be.

Even the slowest configuration handles 33 M words/s: three times the working rate of 10 M
singles/s (assumption: confirm with team), but only just above Chapter 2's high-activity estimate
of 30 M. Measure on the real acquisition PC. Figure [](#fig-ch03-batches) shows the pipeline and
its sort stage against the batch size.

```{.figure #fig-ch03-batches src="book/figures/plots/ch03/batches.py" caption="The five-stage pipeline against the batch size, and the sort stage timed alone. At 4,096 singles per batch the sort sets the pipeline's speed; at 64 the hand-offs do." alt="A line chart against singles per batch, 64, 512 and 4,096. The whole pipeline runs at 42.6, 47.3 and 33.1 million singles per second, with a narrow band for min to max. The sort stage alone falls from about 90 to about 46 and 36. A dotted line at 30 million marks Chapter 2's high-activity estimate, just under the slowest point." width="62%"}
```

::: box-mistakes
- **Unbounded queues.** A `std::queue` between stages grows during every disk hiccup until it
  takes the machine down. Every queue has a capacity, and every capacity a reason.
- **Counting at the wrong place.** Count a drop in the statement that decides it; a counter
  updated "later" misses the early-exit path.
:::

## Testing concurrent code: TSan, stress tests, latches and barriers

### The intuition

A passing test shows only that the interleavings it ran were fine (Chapter F5). *Stress tests* make
bad interleavings likely; *race detectors* report a race even when it did no harm. Neither proves
absence of bugs, but with synchronization you can point to, they are the best evidence there is.

### ThreadSanitizer

Chapter F5 shows how [ThreadSanitizer]{.idx key="ThreadSanitizer (TSan)"} (TSan) reports two
unordered accesses with both stacks. It cannot share a build with AddressSanitizer, so MiniDAQ has
separate `asan-ubsan` and `tsan` presets, both in CI. Exercise 3.2 seeds two races; TSan's report
for the first, two decoder threads incrementing one histogram bin (abridged):

```text
WARNING: ThreadSanitizer: data race
  Write of size 8 at 0x7ffec91e6618 by thread T2:
    #0 ex::EnergyMonitor::record(float) .../starter/monitor.hpp:24:48
  Previous write of size 8 at 0x7ffec91e6618 by thread T1:
    #0 ex::EnergyMonitor::record(float) .../starter/monitor.hpp:24:48
  Location is stack of main thread.
```

Read a report from the top: the two accesses, the variable, then the thread creation stacks. The fix
is rarely "a mutex around this line": ask which thread should own the data, and what ordering the
readers need.

### What TSan missed, and why the preset builds at -O0

The second seeded race publishes a configuration through a relaxed flag. Under the first `tsan`
preset, at -O2 like most sanitizer setups, TSan **never reported it**, although the test saw a torn
window (a new `low` with an old `high`) in one of ten runs. Investigation with Clang 18 showed:

| Monitor object | -O0 | -O1 | -O2 | -O3 |
|---|---|---|---|---|
| on the stack of the test | reported 3/3 | 0/6 | 0/6 | 0/6 |
| on the heap | reported 4/4 | not measured | reported 4/4 | not measured |
| static | not measured | not measured | reported 4/4 | not measured |

In the optimized builds the reader's two `float` loads from the stack object were not instrumented
at all (no `__tsan_read` call in the LLVM IR), although its address reached the other thread through
a lambda capture: LLVM's TSan pass skips stack objects that escape analysis judges thread-local. So
the `tsan` preset builds at -O0, the exercise test keeps the shared object on the heap, and the
review checklist says: **a clean TSan run is evidence, not proof**. TSan also cannot see
check-then-act on two atomics.

### Stress tests that find bugs

A good concurrent stress test has five properties, each visible in `minidaq/tests/unit/`:

1. **Small capacities.** A ring of 1,024 slots fills and empties constantly; a channel of 2 to 8
   batches makes "full" and "closed" frequent.
2. **Payloads that encode their identity.** Sequence numbers (and a derived field such as `~i`)
   reveal lost, duplicated, reordered and torn items.
3. **A reference.** `Pipeline.MatchesSingleThreadedReference` computes the expected coincidences
   with a plain loop over the same words and compares element by element.
4. **Repetition of the dangerous moment.** The close/drain race happens once per run, so the
   test `ChannelStress.CloseAfterLastPublishIsNeverMissed` in `minidaq/tests/unit/test_channel.cpp`
   runs it 200 times. Its consumer:

   ```{.cpp include="minidaq/tests/unit/test_channel.cpp" from="std::uint64_t got = 0;" to="ASSERT_EQ(got, batches)"}
   ```

5. **A deadline.** The first tests of Exercise 3.1 spun forever against the unfinished starter; they
   now give up after 30 seconds and release the producer through a scope guard, so the failure is a
   clear message, not a timeout.

### std::latch and std::barrier

A [`std::latch`]{.idx key="latch"} (Chapter F5) starts all stages at once in a benchmark or stress
test. A [`std::barrier`]{.idx key="barrier"} runs a completion function once per phase, after every
participant arrives, as iterative calibrations need ("every worker computes", then "one step
merges"). It orders every worker's writes before the completion function, which can read and reset
per-worker partial results without atomics. In Exercise 3.4's solution
(`exercises/ch03/e4_latch_barrier/solution/sync.hpp`), each worker adds to its own slot and calls
`sync.arrive_and_wait()` once per phase:

```{.cpp include="exercises/ch03/e4_latch_barrier/solution/sync.hpp" from="std::vector<std::int64_t> partial(workers, 0);" to="std::barrier sync{"}
```

::: box-mistakes
- **Trusting a green run.** Run stress tests many times (`ctest --repeat until-fail:50`) and
  under TSan, and read the code for the release/acquire pairs anyway.
- **Ignoring TSan reports "because it's only a counter".** A racy counter is undefined behavior and
  hides real reports in the noise. Make it atomic.
:::

::: box-regulated

- **Unit acceptance criteria.** For class C, IEC 62304 lists proper event sequence, data and control
  flow, and planned resource allocation among further unit acceptance criteria (clause 5.5.4). This
  chapter's thread ownership rules, queue capacities and drain-on-stop sequence are such criteria:
  write them in the detailed design, where reviewers check code against them.
- **Data loss is a hazard input.** Silently dropped batches bias count rates and quantitative
  values. The drop policy and its counters are risk controls, verified by tests of
  `in == out + dropped + filtered` at every stage (Chapters 14 and 15).
- **Tools are part of the evidence.** A claim of "race-free under the tested scenarios" records the
  TSan build configuration; the -O0 finding is the kind of tool limitation a verification plan
  should mention.
- **SOUP.** The standard library's threading and atomics are SOUP; record the toolchain version in
  the SOUP list (Chapter 14).
:::

::: box-askteam
1. How many threads does the acquisition software run, which are on the hot path, and how do they
   communicate (locks, queues, shared memory)?
2. What happens when the writer falls behind? Is there back-pressure to the front-end, and do the
   boards have flow control and buffering?
3. Where are data losses counted, and do the counts reach the acquisition log and the
   service tools?
4. Is ThreadSanitizer (or another race detector) run in CI, and on which tests?
5. Has the team had a race condition in the field? How was it found and fixed?
:::

## Exercises {.unnumbered}

**Exercise 3.1 (M): An SPSC ring for singles.** *Goal:* implement a lock-free SPSC ring of `Single`
with single and batched push/pop, and reach at least 50 M singles per second between two pinned
threads. *Time:* 2 to 3 hours. Files:
`exercises/ch03/e1_spsc_ring/`.

**Exercise 3.2 (M): Catch a seeded race with ThreadSanitizer.** *Goal:* find the two data races in
`EnergyMonitor` with TSan, fix them with the weakest correct synchronization, and write a report
with the TSan excerpts, causes and fixes. *Time:* 90 minutes. Files:
`exercises/ch03/e2_seeded_race/`.

**Exercise 3.3 (H): A four-stage pipeline that reports on itself.** *Goal:* decode, sort, pair and
write on four threads with bounded queues. Each stage reports items in, out, dropped and filtered,
and busy time. *Time:* 4 to 6 hours. Files:
`exercises/ch03/e3_four_stage_pipeline/`.

**Exercise 3.4 (E, extra): Start together, step together.** *Goal:* use `std::latch` to start `n`
threads at once and `std::barrier` with a completion function to run phased sums. *Time:* 45
minutes. Files: `exercises/ch03/e4_latch_barrier/`.

**Exercise 3.5 (M, extra): Drop policies you can account for.** *Goal:* implement reject,
drop-newest and drop-oldest with exact accounting, plus loss detection from batch sequence numbers.
*Time:* 90 minutes. Files:
`exercises/ch03/e5_drop_policy/`.

**Exercise 3.6 (M, extra): Shut down a waiting worker promptly.** *Goal:* a worker thread that
blocks on `std::condition_variable_any` with its stop token, drains queued items on stop and refuses
new ones. *Time:* 60 minutes. Files:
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
2. Add the synthetic source `minidaq/include/minidaq/sim/synthetic_source.hpp` and its `.cpp`: a
   Poisson stream of MDQ-P1 words with about 30% partner singles, not physics (Chapter 8 replaces
   it).
3. Link `Threads::Threads` publicly from `minidaq_core`.
4. Add the unit tests `test_spsc_ring.cpp`, `test_mpmc_queue.cpp`, `test_channel.cpp`,
   `test_pipeline.cpp` and `test_memory_model.cpp`, with stress tests sized to finish in seconds
   under TSan.
5. Add the `tsan` preset (Clang, -O0, `-fsanitize=thread`) to `ci/run_all.sh` and to the CI
   matrix.
6. Add `benchmarks/bm_spsc.cpp` and `benchmarks/bm_pipeline.cpp`, and record your machine's numbers
   in your learning log: CPU, compiler, flags, pinning, and median and spread over at least five
   repetitions.

**Definition of done.** `ci/run_all.sh` is green on all four presets (debug, clang-release,
asan-ubsan, tsan). The pipeline tests `MatchesSingleThreadedReference` and
`DropPolicyCountsEveryLostWord` pass 50 times in a row (with `ctest --preset tsan -R Pipeline`
and `--repeat until-fail:50`). `bm_pipeline` moves more than 10 M words/s in a Release build
on your machine. Tag `ch03`.

## Summary {.unnumbered}

- Every cross-thread access needs a happens-before edge, usually a release store observed by an
  acquire load; SPSC rings need nothing stronger.
- Hand off batches: about 5 M items/s through a mutex queue, 50 through an acquire/release
  ring, 390 in batches of 256.
- Bound every queue, block inside the PC, and decide drop-or-block once, at the entry.
- Count every item: `in == out + dropped + filtered` at every boundary. Stop the source, then
  drain.
- Run TSan in CI at -O0, and stress tests with small capacities, identity payloads, references
  and deadlines.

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
