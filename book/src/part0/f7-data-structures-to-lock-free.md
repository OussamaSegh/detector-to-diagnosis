```{=latex}
\setcounter{chapter}{6}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Data structures and algorithms for a DAQ, up to lock-free {#chf7}

::: box-why
A data acquisition system is a few data structures under heavy load: a ring between two threads,
a heap that merges the boards' streams, a table of per-channel constants, a pool of batches that
never touches the allocator. Choosing them is half algorithm and half hardware. The textbook's
O(log n) loses to an O(n) scan that stays in the cache, and a lock-free queue right on paper frees
memory another thread still reads. This chapter builds MiniDAQ's structures from first
principles, measures them on singles, and goes as far as writing and testing a lock-free one.
:::

**A day in the life.** A colleague replaces the monitoring queue's mutex with a lock-free queue
from a well-known paper. The stress test passes fifty times. A week later the server crashes once,
during a long run, inside `pop`, on what looks like freed memory. The algorithm was written
correctly, but the paper assumed a garbage collector, and C++ has none. You will audit that change
in Exercise F7.4.

**Before you start.** Chapters F1, F2 and F5: templates, containers, threads, mutexes and atomics.
Reading: about 3 hours 30 minutes. Exercises: 4 hours 15 minutes. Reading MiniDAQ: 1 hour.

## Cost models

*Big-O* counts how work grows with the input: a scan is O(n), a binary search O(log n), a hash
lookup O(1) on average. It ignores the constant, and on a modern processor the constant is mostly
memory. On this book's reference machine (Chapter 2), a load costs about 1.7 ns from the L1 cache,
36 ns from L3 and 200 ns from main memory. A structure that follows a pointer per element pays the
far numbers at every step. An array read in order pays them once per cache line, and the prefetcher
hides the rest.

*Amortized* cost is the average over a sequence of operations. `push_back` sometimes copies the
whole vector, but the capacity doubles (GCC) or grows by half (MSVC), so the copies add up to a
constant per element: O(1) amortized. It is an average, not a bound: the one `push_back` that
reallocates a million singles takes milliseconds, which matters in a loop with a deadline.
`reserve` moves that cost to where you choose.

Both are estimates. The measurement decides, with Chapter 2's method: a release build, repeated
runs, the machine written down.

## The standard containers inside

**`std::vector`** is a pointer to a heap array, a size and a capacity. Contiguous elements make
iteration as fast as memory allows. Growing past the capacity moves the elements to a new array,
which *invalidates* every pointer, reference and iterator to them; a middle insert or erase
invalidates those after it. It is the default, and in a DAQ almost always right.

**`std::deque`** is an array of pointers to fixed-size blocks. Pushing at either end never moves
elements, so references stay valid. Iteration jumps once per block.

**`std::list`** allocates one node per element, with two pointers. Insertion and erasure anywhere
are O(1) and invalidate nothing else; iteration follows a pointer per element, wherever the
allocator put it.

**`std::map`** and `std::set` are red-black trees, one node per element: O(log n) lookup, key-order
iteration, stable references. Each lookup is about log2 n dependent pointer loads.

**`std::unordered_map`** is an array of buckets, each a linked list of nodes. When elements per
bucket (the *load factor*) pass `max_load_factor()`, 1.0 by default, the table doubles and
rehashes everything. References survive a rehash; iterators do not.

Measured on one million 16-byte singles (best of 5 runs, Chapter F6's 4-core Xeon, GCC 13,
`-O2`):

| Operation | Container | Time |
|---|---|---|
| Sum the energies of 1 M singles | `std::vector` | 0.9 ms |
| | `std::deque` | 1.8 ms |
| | `std::list` | 10 ms |
| Look up 1 M random channels' gains among 4,096 | array indexed by channel | 1.0 ms |
| | `std::unordered_map` | 3 ms |
| | sorted `std::vector` and `lower_bound` | 62 ms |
| | `std::map` | 64 ms |

Table: Iterating and looking up, measured. The list's nodes were allocated in order, its best
case.

Two lessons. Iteration cost follows contiguity: the vector is ten times faster than the list. And
the best lookup structure is often none: channel numbers are small dense integers, so the gain
table is an array (MiniDAQ's calibration table is a vector indexed by crystal). The sorted vector
most likely loses because random keys make every binary search mispredict; with ordered keys, or
a table small enough for a linear scan, it wins.

## Containers the standard did not have

- **Flat map.** A sorted vector of keys and values: O(log n) lookup with no pointer chasing, O(n)
  insertion, contiguous iteration. Right for a table built once and read often. C++23's
  `std::flat_map` ships in libstdc++ from GCC 15, this book's compiler; otherwise a sorted
  `std::vector<std::pair<K, V>>` and `lower_bound` do the job.
- **Small-buffer vector.** Keeps the first N elements inside the object and allocates only beyond:
  one event's hits usually fit in 8. Boost's `small_vector` and LLVM's `SmallVector` are the
  well-known ones; C++26's `std::inplace_vector` is the fixed-capacity cousin that never
  allocates.
- **Intrusive list.** The links live inside the elements, so the list allocates nothing, and an
  element is removed in O(1) from a pointer to it. The Linux kernel's lists and an event loop's
  timers are intrusive.
- **Circular buffer.** A fixed array with read and write indices that wrap around: a queue with no
  allocation, the shape of every MiniDAQ ring. With a power-of-two capacity the wrap is a mask.
- **Bitset of channels.** 4,096 channels in 512 bytes: "is it dead?" in one load, "how many are
  dead?" in 64 population counts (`std::bitset`, or `std::popcount` on words).

## Heaps and merging

A *binary heap* is a complete binary tree in an array: element `i` has children at `2i + 1` and
`2i + 2`, and no parent is larger than its children (a min-heap). The smallest element is at
index 0. `push` appends and sifts up, `pop` moves the last element to the top and sifts down, both
O(log n) with no pointers. `std::push_heap`, `std::pop_heap` and `std::priority_queue` implement
it; `priority_queue` is a max-heap unless given `std::greater<>`.

The heap's classic DAQ job is the *k-way merge*. Each board delivers singles in time order, and
the sorter needs one stream in time order. Keep one heap entry per board, the time of its next
single: pop the smallest, emit it, push that board's next. Each single costs O(log k) instead of
O(k):

```{.cpp include="exercises/f7/e1_kway_merge/solution/kway_merge.hpp" snippet="merge"}
```

The tuple compares time, then stream, then position, so equal times always come out in board
order, whatever the packets' arrival order. MiniDAQ's stream merger
(`minidaq/src/processing/stream_merger.cpp`, Chapter 10) is this merge on board indices, plus a
watermark that decides when a board has reported far enough to release its singles.

## Memory

A general-purpose allocator (`malloc`, `operator new`) is fast on average and unpredictable at
worst: it takes a lock or a per-thread cache, may ask the kernel for pages, and fragments over
hours. A DAQ's hot path avoids it with three tools:

- An **arena** (*bump allocator*, *monotonic buffer*) hands out memory from one buffer by moving
  a pointer, and frees everything at once. Allocation is an addition and a comparison. It fits
  objects that die together: one batch, one request.
- A **pool** hands out fixed-size blocks and keeps freed ones on a *free list* threaded through
  the blocks themselves. It fits same-size objects with their own lifetimes: nodes, batches,
  connections.
- **`std::pmr`** (polymorphic memory resources, C++17) lets standard containers use either. A
  `std::pmr::vector<T>` asks a `std::pmr::memory_resource*` for memory. `monotonic_buffer_resource`
  is the standard arena, the `unsynchronized_` and `synchronized_pool_resource` the pools, and
  `null_memory_resource()` throws on any request: a good upstream for a buffer that must never
  overflow to the heap.

The arena of Exercise F7.2:

```{.cpp include="exercises/f7/e2_arena/solution/arena.hpp" snippet="arena"}
```

Two details carry the correctness. The address is rounded up to the requested alignment: a
misaligned `std::int64_t` is undefined behavior, and merely slow on x86, so the bug survives a
quick test. And the fit check subtracts instead of adding, so a huge `n` cannot wrap around and
pass. As a `std::pmr::memory_resource`, the arena serves a standard vector, and a test that
replaces the global `operator new` with a counter proves the batch loop allocates nothing:

```{.cpp include="exercises/f7/e2_arena/solution/arena.hpp" snippet="batch"}
```

MiniDAQ does the same at scale: a `Channel` owns a fixed pool of batches, allocated at
construction, and two rings carry them forward full and back empty (`channel.hpp`, Chapter 3).
Nothing is allocated after start-up, and a full pipeline shows up as "no empty batch", where the
drop policy acts.

::: box-mistakes
- A `std::list` or `std::map` in the per-event path, because the textbook said O(1) or O(log n).
- Keeping a pointer into a `std::vector` across a `push_back`.
- An `std::unordered_map` rehashing in the middle of a run: `reserve` it at start-up.
- An arena without alignment, or with an overflow in its fit check.
- A memory resource that silently falls back to the heap when its buffer is full, in the loop
  that must not allocate.
:::

## Lock-free from zero

### Compare-and-swap

A *compare-and-swap* (CAS) is one indivisible step: "if the value is still `expected`, make it
`desired`; otherwise tell me what it is". In C++ it is `compare_exchange_weak` or
`compare_exchange_strong` on a `std::atomic`. The weak form may fail spuriously (on Arm) and
belongs in a loop; the strong form fails only when the value differs. On failure, both write the
current value into `expected`, so the loop retries without another load.

Every lock-free structure is a CAS loop around a small change: read the shared state, compute the
new state privately, CAS it in, and retry if someone got there first. Nobody waits for a lock, so
a preempted thread holds nobody up.

### The progress guarantees

- **Blocking**: a thread that stops (preempted, faulted) in the wrong place can stop the others
  forever. Every mutex is blocking.
- **Obstruction-free**: a thread that runs alone finishes in a bounded number of steps.
- **Lock-free**: at every moment *some* thread makes progress; one thread may retry forever, but
  only because others keep succeeding.
- **Wait-free**: *every* thread finishes in a bounded number of its own steps, whatever the
  others do.

MiniDAQ's single-producer single-consumer ring is wait-free: each side does a bounded number of
loads and stores. Its multi-producer queue is lock-free only in the common case: a producer
preempted between claiming and filling a slot holds up that slot's consumer, as its header
says.

### The Treiber stack and the ABA problem

The simplest lock-free structure is a stack with an atomic head (R. Kent Treiber, 1986). `push`
points the new node at the head and CASes the head to it; `pop` reads the head and its successor
and CASes the head to the successor. As a node pool's free list, with indices instead of
pointers:

```{.cpp include="exercises/f7/e3_treiber_aba/starter/index_stack.hpp" snippet="aba"}
```

It has a famous bug. Thread A reads head 2 and its successor 1, and is preempted before its CAS.
Thread B pops 2, pops 1 and pushes 2 back. The head is 2 again, so A's CAS succeeds and installs 1,
which now belongs to B: the stack hands it out twice. The value went from A to B and back to A,
and the CAS compares values, not histories: the *ABA problem*. A free list makes it likely,
because it reuses a node at once.

The fix makes the history part of the value. A *tag* beside the index, in the same 64-bit atomic
word, grows with every successful CAS. After B's three operations the head is (2, t + 3), not
(2, t), so A's CAS fails and retries:

```{.cpp include="exercises/f7/e3_treiber_aba/solution/index_stack.hpp" snippet="tagged"}
```

With pointers the trick needs a double-width CAS (`cmpxchg16b` on x86-64) or spare pointer bits,
and fixes only half the problem.

### Memory reclamation

The other half is freeing. A `pop` that unlinks a node would like to `delete` it, but another
thread may have read the same head a moment earlier and be about to read its `next`. Unlinking
stops new readers, not those already on their way. With a garbage collector the node lives as
long as anyone holds it, which is why the papers look simple. In C++ the program must know when
nobody can hold it:

- **Hazard pointers** (Maged Michael, 2004). A thread publishes the address it is about to read
  in a slot of its own, then checks that the node is still reachable. An unlinked node is
  *retired*, not freed, and retired nodes that no slot holds are freed from time to time. A
  protected read costs a store and a fence, and the waiting nodes are bounded.
- **Epoch-based reclamation**, and RCU in the Linux kernel. Threads announce entering and leaving
  an operation, and a retired node is freed once every thread has been outside an operation
  since. Reads are cheaper, but one thread stalled inside an operation stops all freeing.
- **Reference counting** on every node: simple, and slow under contention, because every read
  writes a shared counter.

The hazard pointer protocol of Exercise F7.4:

```{.cpp include="exercises/f7/e4_audit_reclamation/solution/ms_queue.hpp" snippet="hazard"}
```

C++26 adds `std::hazard_pointer` and `std::rcu_domain` (proposals P2530 and P2545). Neither ships
with GCC 15 or Clang 21, this book's compilers. Check your compiler's status page, and until then
use a library (Folly, libcds) or your own.

### The Michael-Scott queue

The standard lock-free queue (Maged Michael and Michael Scott, 1996) is a singly linked list with
atomic `head` and `tail` pointers and a *dummy* node at the head. The queue is never truly empty,
so producers and consumers do not touch the same node while it holds values. A push links a new
node after the tail with a CAS on the tail node's `next`, then swings `tail` forward. A pop takes
the dummy's successor's value and swings `head` to it, making it the new dummy. A thread that
finds `tail` lagging swings it forward before its own operation; that mutual help keeps the queue
lock-free. Exercise F7.4 adds hazard pointers for the old dummies.

### The seqlock: a snapshot without a lock

A *seqlock* lets one writer update a record that many readers copy, without readers ever blocking
the writer. The writer makes a sequence number odd, writes the record, and makes it even. A reader
reads the number, copies the record, and reads the number again. If it was odd or has changed, the
copy may be torn, and the reader tries again.

```cpp
// Writer (one thread).
seq.store(s + 1, std::memory_order_relaxed);       // odd: writing
std::atomic_thread_fence(std::memory_order_release);
write_fields(record);                              // each field a relaxed atomic
seq.store(s + 2, std::memory_order_release);       // even: done

// Reader (any thread).
do {
  s1 = seq.load(std::memory_order_acquire);
  copy = read_fields(record);
  std::atomic_thread_fence(std::memory_order_acquire);
} while ((s1 & 1) != 0 || seq.load(std::memory_order_relaxed) != s1);
```

The fields must be atomics (relaxed is enough); otherwise copying a field mid-write is a data
race, even if the copy is thrown away. MiniDAQ's flight recorder keeps a seqlock in every event
slot, so a snapshot taken during a crash never shows half an event
(`minidaq/include/minidaq/core/flight_recorder.hpp`, Chapter 21).

### When a lock is faster

Lock-free does not mean fast. An uncontended `std::mutex` costs two atomic operations, the same
order as a lock-free operation. Under heavy contention a lock-free structure retries, and every
retry moves a cache line between cores. A mutex around a `std::deque` is easier to get right, and
often as fast, up to tens of thousands of operations a second. Go lock-free where a thread must
never wait for another (a real-time producer, a signal or crash handler), and measure before and
after.

## Testing them

A passing stress test shows only that the schedules it happened to run are correct. Four
techniques widen that:

1. **Stress tests**: more threads than cores, many iterations, and invariants checked at the end
   (every value received once). Cheap, and the first line.
2. **ThreadSanitizer** on the same tests (`cmake --preset tsan`): every data race on the schedules
   that ran, including "harmless" reads of a seqlock or a free list.
3. **Forced schedules.** A test hook at the dangerous point (between the read and the CAS) lets a
   test play a bad interleaving on one thread, every time, as Exercises F7.3 and F7.4 do. A small
   *exhaustive scheduler* runs two threads' operations as explicit steps and tries every
   interleaving of the first few: 252 schedules for two threads of five steps, a fraction of a
   second. Model checkers like CDSChecker and Relacy work at the level of the memory model.
4. **Linearizability against a model.** Record each operation's call and return times across many
   threads, then check that some order consistent with them explains every result with a
   sequential model (a `std::deque` for a queue). Exercise F7.1's property test is the
   single-threaded form: an obviously right model, many random inputs.

::: box-regulated
A lock-free structure is software of unusual risk: its failures are rare, timing-dependent, and
look like memory corruption far from the cause. In a class B or C item, IEC 62304's unit and
integration verification needs more than "the stress test passed": a review against the published
algorithm, a named and justified reclamation scheme, ThreadSanitizer runs, and forced-schedule
tests for the interleavings the review found. Many teams forbid hand-written lock-free structures
outside a few reviewed modules. MiniDAQ has two: the pipeline's rings and queue in
`minidaq/pipeline/`, and the flight recorder.
:::

::: box-askteam
Ask whether the team has a list of approved concurrent containers, who reviewed them, and how
they are tested. Ask which allocator the product uses and whether the real-time threads are
allowed to allocate after start-up.
:::

## Worked example: freeing what someone still reads

The queue of the opening scene, its `pop`:

```{.cpp include="exercises/f7/e4_audit_reclamation/starter/ms_queue.hpp" snippet="change"}
```

1. **Name the schedule.** Thread A loads `head` (the dummy D). Thread B pops a value: it swings
   `head` from D to the first node and frees D. A now reads `D->next` from freed memory.
2. **Make it reproducible.** Add a hook called right after `head` is read, and a pool that marks
   freed nodes instead of returning them and counts reads of marked nodes. The test pops from
   inside the hook, on the same thread, and the count shows the read after free on every run.
3. **Choose a reclamation scheme.** Hazard pointers bound the waiting memory and do not stall on a
   slow thread; epochs are cheaper per read, but one stalled reader stops all freeing. The status
   thread reads the queue and can stall, so hazard pointers.
4. **Protect, check, retire.** A pop publishes the head in its first slot and rereads `head_` until
   they agree, publishes the successor in its second slot and checks `head_` again, and retires
   the old head instead of freeing it. The push protects the tail the same way.
5. **Verify.** The forced schedule reads no freed node; a thousand pushes and pops leave a bounded
   pile of retired nodes; destroying the queue frees every node once; and two producers and two
   consumers move 100,000 values under ThreadSanitizer without a report.

```{.cpp include="exercises/f7/e4_audit_reclamation/solution/ms_queue.hpp" snippet="fixed"}
```

## Exercises {.unnumbered}

**Exercise F7.1 (E): The k-way merge, with a heap and a property test.** *Goal:* replace an O(n k)
merge that stops when one stream ends by a heap with one entry per stream, and keep equal times in
stream order. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/f7/e1_kway_merge/`.

**Exercise F7.2 (M): An arena, and a hot loop that does not allocate.** *Goal:* make an arena align
its allocations, serve a `std::pmr::vector` from it, and show that 1,000 batches call `operator new`
zero times. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/f7/e2_arena/`.

**Exercise F7.3 (M): A Treiber stack, with ABA shown and then fixed.** *Goal:* play the ABA schedule
through a test hook, then fix it with a tagged head. *Time:* 60 minutes. The starter, the acceptance
tests and the hints are in `exercises/f7/e3_treiber_aba/`.

**Exercise F7.4 (A): A lock-free queue that frees a node another thread still reads.** *Goal:* audit
a recorded Michael-Scott queue that frees the old head right after unlinking it, write the findings
in `REVIEW.md`, and fix it with hazard pointers. *Time:* 90 minutes. The starter, the acceptance
tests and the hints are in `exercises/f7/e4_audit_reclamation/`.

## Reading MiniDAQ {.unnumbered}

1. **`minidaq/include/minidaq/pipeline/spsc_ring.hpp`.** Why is the capacity a power of two, and
   why do the indices grow without bound instead of wrapping? Find the cached copy of the other
   side's index: what does it save, and when is the shared atomic read again? Which memory orders
   are used, and why is no `seq_cst` needed?
2. **`minidaq/include/minidaq/pipeline/mpmc_queue.hpp`.** Read the per-slot sequence numbers.
   Why has this queue no ABA problem, and no reclamation problem? In which state does a
   preempted producer hold up a consumer?
3. **`minidaq/include/minidaq/pipeline/channel.hpp`.** Follow one batch from `acquire` to
   `release`. Where would an allocation have been without the pool, and what does a full
   pipeline look like to the producer?
4. **`minidaq/include/minidaq/core/flight_recorder.hpp`.** Find the seqlock in each event slot.
   Why must the fields be atomics, and why is the recorder safe to read from a signal handler?
5. **`minidaq/src/processing/stream_merger.cpp`.** Find the heap of the k-way merge, and the
   comparison that keeps equal times in board order.

Then read Chapter 3's account of the rings' memory orders, and Chapter 10's of the merger's
watermark.

## Summary {.unnumbered}

- Big-O gives the growth, the cache gives the constant, and the measurement decides.
  Contiguous beats linked, and an array indexed by a dense key beats every map.
- Know what each standard container is inside, and what invalidates its references.
- Flat maps, small-buffer vectors, intrusive lists, rings and bitsets fill the gaps; C++23 and
  C++26 standardize some of them.
- A heap with one entry per stream merges k sorted streams in O(n log k).
- Arenas, pools and `std::pmr` keep the hot path off the allocator, and a counting
  `operator new` proves it.
- Lock-free code is a CAS loop plus two hard problems: ABA, fixed with tags, and reclamation,
  fixed with hazard pointers or epochs. A lock is often as fast and always simpler.
- Test concurrent structures with stress, ThreadSanitizer, forced schedules and a model.

## Further reading {.unnumbered}

- Maurice Herlihy, Nir Shavit, Victor Luchangco and Michael Spear, *The Art of Multiprocessor
  Programming*, 2nd edition, Morgan Kaufmann, 2020. Progress guarantees, linearizability, the
  classic lock-free structures.
- Anthony Williams, *C++ Concurrency in Action*, 2nd edition, Manning, 2019. Chapter 7 builds
  lock-free stacks and queues in C++, with hazard pointers and reference counting.
- Maged M. Michael and Michael L. Scott, "Simple, Fast, and Practical Non-Blocking and Blocking
  Concurrent Queue Algorithms", PODC 1996. The queue of Exercise F7.4.
- Maged M. Michael, "Hazard Pointers: Safe Memory Reclamation for Lock-Free Objects", IEEE
  Transactions on Parallel and Distributed Systems 15(6), 2004.

