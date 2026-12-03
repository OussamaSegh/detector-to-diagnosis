```{=latex}
\setcounter{chapter}{6}
\renewcommand{\thechapter}{F\arabic{chapter}}
\renewcommand{\theHchapter}{F\arabic{chapter}}
```

# Data structures and algorithms for a DAQ, up to lock-free {#chf7}

::: box-why
A data acquisition system is a few data structures under heavy load: a ring between two
threads, a heap that merges the boards' streams, a table of per-channel constants, a pool of
batches that never touches the allocator. Choosing them is half algorithm and half hardware: the
textbook's O(log n) loses to an O(n) scan that stays in the cache, and a lock-free queue that is
right on paper frees memory another thread is still reading. This chapter builds the structures
MiniDAQ uses from first principles, measures them on singles, and takes you as far as writing
and testing a lock-free structure, so that Chapters 2, 3 and 10 read as applications and not as
magic.
:::

**A day in the life.** A colleague replaces the mutex in the monitoring queue with a lock-free
queue from a well-known paper. The stress test passes fifty times. A week later the server
crashes once, during a long run, inside `pop`, on a pointer that looks like freed memory. The
queue was the paper's algorithm, written correctly; the paper assumed a garbage collector, and
C++ has none. You will audit that change in Exercise F7.4.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Estimate the cost of an algorithm with big-O and with the cache, and measure both.
2. Explain how the standard containers are built (growth, invalidation, buckets, trees), and pick
   one for a job by measurement.
3. Use flat maps, small-buffer vectors, intrusive lists, circular buffers and bitsets where the
   standard containers do not fit.
4. Write a binary heap and a k-way merge of time-ordered streams, and test it against a model.
5. Use arenas, pools and `std::pmr` to keep a hot loop free of allocations, and prove it in a
   test.
6. Write a compare-and-swap loop, show the ABA problem, fix it with a tag, and explain why memory
   reclamation (hazard pointers, epochs) is the hard part of lock-free code.
7. Test concurrent structures with stress tests, ThreadSanitizer, forced schedules and a
   sequential model.

## Prerequisites and estimated time {.unnumbered}

Chapters F1, F2 and F5: templates, containers, threads, mutexes and atomics. Reading: about 3
hours 30 minutes. Exercises: 4 hours 15 minutes. Reading MiniDAQ: 1 hour.

## Cost models

*Big-O* counts how the work grows with the input: a scan is O(n), a binary search O(log n), a
hash lookup O(1) on average. It says nothing about the constant, and on a modern processor the
constant is mostly memory. Chapter 2 measures it on this book's reference machine: a load that
hits the L1 cache costs about 1.7 ns, one that goes to the L3 about 36 ns, one that goes to main
memory about 200 ns. A structure that follows a pointer per element pays the far numbers for
every step; an array that is read in order pays them once per cache line and lets the prefetcher
hide the rest.

*Amortized* cost is the average over a sequence of operations. `std::vector::push_back` sometimes
copies the whole vector, but because the capacity doubles (GCC) or grows by half (MSVC), the
copies add up to a constant per element: O(1) amortized. Amortized is an average, not a bound:
the one `push_back` that reallocates a million singles takes milliseconds, which matters in a
loop with a deadline. `reserve` moves that cost to where you choose.

Both are estimates. The measurement decides, with the method of Chapter 2: a release build,
repeated runs, the machine written down.

## The standard containers inside

**`std::vector`** is a pointer to a heap array, a size and a capacity. Elements are contiguous,
so iteration is as fast as memory allows. Growing past the capacity allocates a new array, moves
the elements and frees the old one, which *invalidates* every pointer, reference and iterator to
the elements; inserting or erasing in the middle invalidates those after the position. It is the
default container, and in a DAQ almost always the right one.

**`std::deque`** is an array of pointers to fixed-size blocks. Pushing at either end never moves
existing elements, so references stay valid; iteration is nearly contiguous, with a jump per
block.

**`std::list`** allocates one node per element, with two pointers. Insertion and erasure anywhere
are O(1) and invalidate nothing else; iteration follows a pointer per element and goes wherever
the allocator put the nodes.

**`std::map`** and `std::set` are red-black trees: balanced binary trees with one node per
element, O(log n) lookup, iteration in key order, and references that stay valid. Each lookup is
about log2 n dependent pointer loads.

**`std::unordered_map`** is an array of buckets, each a linked list of nodes. A key's hash picks
the bucket; when the number of elements over the number of buckets (the *load factor*) passes
`max_load_factor()`, 1.0 by default, the table doubles and every element is rehashed.
References to elements survive a rehash; iterators do not.

Measured on singles (one million 16-byte singles, best of 5 runs, the 4-core Xeon of Chapter F6,
GCC 13, `-O2`):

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
case; a list built over hours of inserts and erases is slower still.

Two lessons. Iteration cost follows contiguity: the vector is ten times faster than the list on
the same data. And for a lookup the best structure is often none: channel numbers are small
dense integers, so the gain table is an array (MiniDAQ's calibration table is a vector indexed by
crystal). The sorted vector most likely loses here because the channels arrive in random order and
every binary search mispredicts its branches; when the keys arrive in order, or the table is
small enough for a linear scan, it wins.

## Containers the standard did not have

- **Flat map.** A sorted vector of keys and values with binary search: lookup O(log n) with no
  pointer chasing, insertion O(n), iteration contiguous. Right for a table that is built once
  and read many times. C++23 adds `std::flat_map`, which libstdc++ ships from GCC 15, the
  compiler of this book; with an older library, a sorted `std::vector<std::pair<K, V>>` and
  `lower_bound` do the job.
- **Small-buffer vector.** Keeps the first N elements inside the object and allocates only beyond
  that: the hits of one event usually fit in 8, and then nothing is allocated. Boost's
  `small_vector` and LLVM's `SmallVector` are the well-known ones; C++26's `std::inplace_vector`
  is the fixed-capacity cousin that never allocates.
- **Intrusive list.** The links live inside the elements, so the list allocates nothing and an
  element can be removed in O(1) given only a pointer to it. The Linux kernel's lists and the
  timers of an event loop are intrusive.
- **Circular buffer.** A fixed array with a read index and a write index that wrap around: a
  queue with no allocation, the shape of every ring in MiniDAQ. With a power-of-two capacity the
  wrap is a mask instead of a division.
- **Bitset of channels.** One bit per channel: 4,096 channels in 512 bytes, "is it dead?" in one
  load, "how many are dead?" in 64 population counts (`std::bitset`, or `std::popcount` on
  words).

## Heaps and merging

A *binary heap* is a complete binary tree stored in an array: the children of element `i` are at
`2i + 1` and `2i + 2`, and every parent is no larger (a min-heap) than its children. The smallest
element is at index 0; `push` appends and sifts up, `pop` moves the last element to the top and
sifts down, both O(log n) with no pointers. `std::push_heap`, `std::pop_heap` and
`std::priority_queue` implement it; `priority_queue` is a max-heap unless you give it
`std::greater<>`.

The heap's classic job in a DAQ is the *k-way merge*. Each board delivers its singles in time
order; the sorter needs one stream in time order. Keep a heap with one entry per board, the
time of its next single: pop the smallest, emit it, push that board's next. Each single costs
O(log k) instead of the O(k) of comparing every board's front:

```{.cpp include="exercises/f7/e1_kway_merge/solution/kway_merge.hpp" snippet="merge"}
```

The tuple compares time, then stream, then position, which makes the result independent of the
order in which the boards' packets arrived: equal times always come out in board order. MiniDAQ's
stream merger (`minidaq/src/processing/stream_merger.cpp`, Chapter 10) is this merge with
`std::push_heap` on board indices, plus a watermark that decides when a board has reported far
enough to release its singles.

## Memory

A general-purpose allocator (`malloc`, `operator new`) is fast on average and unpredictable in
the worst case: it takes a lock or a per-thread cache, it may ask the kernel for pages, and it
fragments over hours. The hot path of a DAQ avoids it entirely, with three tools.

- An **arena** (or *bump allocator*, *monotonic buffer*) hands out memory from one buffer by
  moving a pointer forward, and frees everything at once. Allocation is an addition and a
  comparison. It fits work whose objects all die together: one batch, one request.
- A **pool** hands out fixed-size blocks and keeps the freed ones on a *free list*, a singly
  linked list threaded through the free blocks themselves. It fits objects of one size with
  their own lifetimes: nodes, batches, connections.
- **`std::pmr`** (polymorphic memory resources, C++17) lets standard containers use either.
  A `std::pmr::vector<T>` takes a `std::pmr::memory_resource*` at construction and asks it for
  memory; `monotonic_buffer_resource` is the standard arena, `unsynchronized_pool_resource` and
  `synchronized_pool_resource` the standard pools, and `null_memory_resource()` throws on any
  request, which makes a good upstream for a buffer that must never overflow to the heap.

The arena of Exercise F7.2:

```{.cpp include="exercises/f7/e2_arena/solution/arena.hpp" snippet="arena"}
```

Two details carry the correctness. The address is rounded up to the requested alignment,
because a misaligned `std::int64_t` is undefined behavior (and merely slow on x86, which is why
the bug survives a quick test). And the fit check subtracts instead of adding, so that a huge
`n` cannot wrap around and pass. Wrapped as a `std::pmr::memory_resource`, the arena serves a
standard vector, and a test that replaces the global `operator new` with a counter proves that
the batch loop allocates nothing:

```{.cpp include="exercises/f7/e2_arena/solution/arena.hpp" snippet="batch"}
```

MiniDAQ does the same at a larger scale: a `Channel` owns a fixed pool of batches, allocated at
construction, and two rings carry them forward full and back empty (`channel.hpp`, Chapter 3).
No memory is allocated after start-up, and a full pipeline shows up as "no empty batch", where
the drop policy acts.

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
`desired`; otherwise tell me what it is". In C++ it is `compare_exchange_weak` and
`compare_exchange_strong` on a `std::atomic`. The weak form may fail spuriously (on Arm, where it
is built from load-linked and store-conditional) and belongs in a loop; the strong form fails
only when the value differs. On failure, both write the current value into `expected`, so the
loop can retry without another load.

Every lock-free structure is a CAS loop around a small change: read the shared state, compute
the new state privately, CAS it in, and retry if someone else got there first. Nobody waits for a
lock, so a thread that is preempted holds nobody up.

### The progress guarantees

- **Blocking**: a thread that stops (preempted, faulted) in the wrong place can stop the others
  forever. Every mutex is blocking.
- **Obstruction-free**: a thread that runs alone finishes in a bounded number of steps.
- **Lock-free**: at every moment *some* thread makes progress; one thread may retry forever, but
  only because others keep succeeding.
- **Wait-free**: *every* thread finishes in a bounded number of its own steps, whatever the
  others do.

MiniDAQ's single-producer single-consumer ring is wait-free: each side does a bounded number of
loads and stores. Its multi-producer queue is lock-free in the common case but not in the strict
sense: a producer preempted between claiming a slot and filling it holds up the consumer of that
slot, as its header comment says.

### The Treiber stack and the ABA problem

The simplest lock-free structure is a stack whose head is an atomic (R. Kent Treiber, 1986).
`push` points the new node at the head and CASes the head to the new node; `pop` reads the head
and its successor and CASes the head to the successor. Used as the free list of a node pool,
with node indices instead of pointers:

```{.cpp include="exercises/f7/e3_treiber_aba/starter/index_stack.hpp" snippet="aba"}
```

It has a famous bug. Thread A reads head 2 and its successor 1, and is preempted before its
CAS. Thread B pops 2, pops 1 and pushes 2 back. The head is 2 again, so A's CAS succeeds and
installs 1 as the head; but node 1 now belongs to B, and the stack hands it out a second time.
The value went from A to B and back to A, and the CAS, which compares values and not histories,
cannot tell: the *ABA problem*. A free list makes it likely, because it hands the same node out
again at once.

The fix is to make the history part of the value. A *tag* next to the index, in the same 64-bit
atomic word, is incremented by every successful CAS, so the head after B's three operations is
(2, t + 3), not (2, t), and A's CAS fails and retries:

```{.cpp include="exercises/f7/e3_treiber_aba/solution/index_stack.hpp" snippet="tagged"}
```

With pointers the same trick needs a double-width CAS (`cmpxchg16b` on x86-64) or a few spare
bits in the pointer, and it fixes only half the problem.

### Memory reclamation

The other half is freeing. When a `pop` with pointers unlinks a node, it would like to `delete`
it, but another thread may have read the same head a moment earlier and be about to read its
`next`. Unlinking stops new readers; it does nothing about the ones already on their way. In a
language with a garbage collector the node lives as long as anyone holds it, which is why the
papers' algorithms look so simple; in C++ the program must know when nobody can hold it.

- **Hazard pointers** (Maged Michael, 2004). A thread publishes the address it is about to read
  in a slot of its own, then checks that the node is still reachable. A node that has been
  unlinked is *retired*, not freed; from time to time the retired nodes that no slot holds are
  freed. The cost is a store and a fence per protected read; the number of nodes waiting is
  bounded.
- **Epoch-based reclamation**, and RCU in the Linux kernel. Threads announce when they enter and
  leave an operation; a retired node is freed once every thread has been outside an operation
  since it was retired. Reads are cheaper than with hazard pointers, but one thread that stalls
  inside an operation stops all freeing.
- **Reference counting** on every node: simple, and slow under contention, because every read
  writes a shared counter.

The hazard pointer protocol of Exercise F7.4:

```{.cpp include="exercises/f7/e4_audit_reclamation/solution/ms_queue.hpp" snippet="hazard"}
```

C++26 adds `std::hazard_pointer` and `std::rcu_domain` to the standard library (proposals P2530
and P2545). Neither ships with GCC 15 or Clang 21, the compilers of this book; check your
compiler's status page before you plan on them, and use a library (Folly, libcds) or your own
until then.

### The Michael-Scott queue

The standard lock-free queue (Maged Michael and Michael Scott, 1996) is a singly linked list with
two atomic pointers, `head` and `tail`, and a *dummy* node at the head, so that the queue is
never truly empty and producers and consumers do not touch the same node when there are values.
A push links a new node after the tail with a CAS on the tail node's `next`, then swings `tail`
forward; a pop reads the dummy's successor, takes its value and swings `head` to it, so that the
successor becomes the new dummy. When a thread finds `tail` lagging behind (its `next` is not
null), it swings `tail` forward itself before trying its own operation: threads help each other,
which is what keeps the queue lock-free. Exercise F7.4 gives it hazard pointers for the old
dummies.

### The seqlock: a snapshot without a lock

A *seqlock* lets one writer update a record that many readers copy, without the readers ever
blocking the writer. The writer increments a sequence number to an odd value, writes the record,
and increments it to an even value. A reader reads the number, copies the record, and reads the
number again; if it was odd or has changed, the copy may be torn and the reader tries again.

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

The fields must be atomics (relaxed is enough), or the reader's copy of a field the writer is
changing is a data race even if it is thrown away. MiniDAQ's flight recorder keeps a seqlock in
every event slot, so that a snapshot taken during a crash never shows half an event
(`minidaq/include/minidaq/core/flight_recorder.hpp`, Chapter 21).

### When a lock is faster

Lock-free is not a synonym for fast. An uncontended `std::mutex` costs two atomic operations,
one to lock and one to unlock, so about two CAS, the same order as a lock-free operation that
needs one or two; a lock-free structure under heavy contention retries, and every retry
moves a cache line between cores. A mutex around a `std::deque` is easier to get right, and often
as fast, for anything up to tens of thousands of operations a second. Go lock-free where a thread
must never wait for another (a real-time producer, a signal handler, a crash handler), and
measure before and after.

## Testing them

A concurrent structure that passes a stress test has shown that the schedules the test happened
to run are correct. Four techniques widen that:

1. **Stress tests**, with more threads than cores, many iterations, and invariants checked at the
   end (every node exactly once, every value received once). Cheap, and the first line.
2. **ThreadSanitizer** on the same tests (`cmake --preset tsan`): it reports every data race on
   the schedules that ran, including races on the "harmless" reads of a seqlock or a free list.
3. **Forced schedules.** A test hook in the structure, called at the dangerous point (between
   the read and the CAS, between reading the head and reading its successor), lets a test play a
   bad interleaving on one thread, every time. Exercises F7.3 and F7.4 do this. A small
   *exhaustive scheduler* goes further: it runs two threads' operations as explicit steps and
   tries every interleaving of the first few steps, which for two threads of five steps is 252
   schedules, a fraction of a second. Model checkers like CDSChecker and Relacy do it at the level
   of the memory model.
4. **Linearizability against a model.** Record each operation's call and return with timestamps
   from many threads, then check that some order consistent with the timestamps explains every
   result with a sequential model (a `std::deque` for a queue). The property test of Exercise
   F7.1 is the single-threaded form of the same idea: an obviously right model, many random
   inputs.

::: box-regulated
A lock-free structure is software of unusual risk: its failures are rare, depend on timing, and
look like memory corruption far from the cause. In a class B or C item, IEC 62304's verification
of the unit and of its integration needs more than "the stress test passed": a review against
the published algorithm, the reclamation scheme named and justified, ThreadSanitizer runs, and
forced-schedule tests for the interleavings the review found. Many teams simply forbid
hand-written lock-free structures outside a few reviewed modules. MiniDAQ has two: the
pipeline's rings and queue in `minidaq/pipeline/`, and the flight recorder.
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
2. **Make it reproducible.** Give the queue a hook called right after `head` is read, and a pool
   that marks a freed node instead of returning its memory and counts every read of a marked
   node. The test pops from inside the hook, on the same thread, and the count shows the read
   after free on every run.
3. **Choose a reclamation scheme.** Hazard pointers bound the memory that waits and do not stall
   on a slow thread; epochs would be cheaper per read but one stalled reader would stop all
   freeing. The queue's readers include the status thread, which can stall, so hazard pointers.
4. **Protect, check, retire.** A pop publishes the head in its first slot and reads `head_` again
   until they agree; it publishes the successor in its second slot and checks `head_` again; it
   retires the old head instead of freeing it. The push protects the tail the same way.
5. **Verify.** The forced schedule now reads no freed node; a thousand pushes and pops leave a
   bounded pile of retired nodes; destroying the queue frees every node exactly once; and two
   producers and two consumers move 100,000 values under ThreadSanitizer without a report.

```{.cpp include="exercises/f7/e4_audit_reclamation/solution/ms_queue.hpp" snippet="fixed"}
```

## Exercises {.unnumbered}

**Exercise F7.1 (E): The k-way merge, with a heap and a property test.** *Goal:* replace an O(n
k) merge that stops when one stream ends by a heap with one entry per stream, and keep equal
times in stream order. *Starter:* `exercises/f7/e1_kway_merge/`. *Acceptance:*
`tests/test_kway_merge.cpp`, including 300 random inputs checked against a model. *Time:* 45
minutes.

**Exercise F7.2 (M): An arena, and a hot loop that does not allocate.** *Goal:* make an arena
align its allocations, serve a `std::pmr::vector` from it, and show that 1,000 batches call
`operator new` zero times. *Starter:* `exercises/f7/e2_arena/`. *Acceptance:*
`tests/test_arena.cpp`. *Time:* 60 minutes.

**Exercise F7.3 (M): A Treiber stack, with ABA shown and then fixed.** *Goal:* play the ABA
schedule through a test hook, then fix it with a tagged head. *Starter:*
`exercises/f7/e3_treiber_aba/`. *Acceptance:* `tests/test_index_stack.cpp`, including four
threads under ThreadSanitizer. *Time:* 60 minutes.

**Exercise F7.4 (A): A lock-free queue that frees a node another thread still reads.** *Goal:*
audit a recorded Michael-Scott queue that frees the old head right after unlinking it, write the
findings in `REVIEW.md`, and fix it with hazard pointers. *Starter:*
`exercises/f7/e4_audit_reclamation/` (`CHANGE.md` holds the change). *Acceptance:*
`tests/test_ms_queue.cpp`. *Time:* 90 minutes.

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

## Check yourself {.unnumbered}

1. Why can an O(n) scan beat an O(log n) tree search?
2. What does "O(1) amortized" promise for `push_back`, and what does it not?
3. Which operations invalidate references into a `std::vector`, a `std::deque` and a `std::map`?
4. When does an `std::unordered_map` rehash, and how do you keep it from rehashing during a run?
5. When is a flat map better than `std::map`, and when worse?
6. Where are a node's children in an array heap, and what does `std::greater<>` change in a
   `std::priority_queue`?
7. What does the k-way merge cost per single, and what makes its result independent of arrival
   order?
8. When does an arena fit, and when a pool?
9. How can a test prove that a loop does not allocate?
10. What is the difference between lock-free and wait-free?
11. Describe the ABA schedule of a Treiber stack, and how a tag defeats it.
12. Why does a lock-free structure in C++ need a memory reclamation scheme, and what do hazard
    pointers and epochs each trade?
13. Why must a seqlock's fields be atomic, even though a torn copy is thrown away?
14. Name four ways to test a concurrent structure, and what each one misses.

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
- Paul E. McKenney, *Is Parallel Programming Hard, And, If So, What Can You Do About It?*, free
  online. RCU, seqlocks and the memory model, from the Linux kernel's maintainer of RCU.

```{=latex}
\setcounter{chapter}{0}
\renewcommand{\thechapter}{\arabic{chapter}}
\renewcommand{\theHchapter}{\arabic{chapter}}
```
