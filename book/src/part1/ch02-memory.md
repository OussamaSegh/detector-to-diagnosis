# Memory, caches and data-oriented design {#ch02}

::: box-why
A DAQ processes a continuous stream of detector data as it arrives. At tens of millions of events
per second, arithmetic is almost free and memory is everything: one cache miss to DRAM costs as
much as a few hundred additions. The DAQ lead decides how events are laid out in memory, on the
wire and on disk. Those decisions are expensive to change once firmware, files and analysis code
depend on them.
:::

**A day in the life.** The physics team wants a pile-up flag and a depth-of-interaction estimate
on every single. A colleague's merge request adds a `bool` and a `float` to `Single`, and the
unit tests pass. Before approving, you run the throughput benchmark: the sorter drops from 41 to
33 million singles per second. The struct grew from 16 to 24 bytes, because the `bool` dragged in
padding. Every stage now moves 50% more bytes, and the sorter's working set no longer fits in
L2. You propose keeping the hot 16-byte record and a parallel "cold" array for the rare fields.

**Before you start.** Chapter 1 (strong types, `Single`, the build). Basic knowledge of what a CPU
cache is, and of how the standard containers store their elements (Chapter F7). Reading: about 3
hours. Exercises: 5 to 6 hours. Milestone: 2 hours.

## The memory hierarchy in numbers

### The intuition

A modern core retires several instructions per cycle, but only if the data is close. Data lives
in a hierarchy of memories, each larger and slower than the one above. The CPU moves data
between levels in [cache lines]{.idx key="cache line"} of 64 bytes on every current x86-64 and
most ARM server cores. Reading one byte brings in the whole line; writing one byte requires
owning it.

Everything in this chapter follows from three facts. Lines are 64 bytes. Each level is roughly
three to ten times slower than the one above. The hardware predicts sequential access very well
and random access very badly.

### Measure it yourself

The numbers that matter are the ones on your machine. MiniDAQ's `bm_latency` benchmark measures
load latency with a *pointer chase*: each node holds the address of the next in a random cyclic
order, so every load waits for the previous one and the prefetchers cannot help.

```{.cpp include="benchmarks/bm_latency.cpp" snippet="chase"}
```

On the book's machine (a 4 vCPU cloud VM on an Intel Xeon at 2.30 GHz, GCC 13.3, `-O2`, mean of
three runs, `build/release/benchmarks/bm_latency --benchmark_repetitions=3`):

| Working set | Where it lives (this machine) | Measured latency per load | Cycles at 2.3 GHz |
|---|---|---|---|
| 16 KiB | L1 data cache (48 KiB) | 1.7 ns | about 4 |
| 512 KiB | L2 (2 MiB per core) | 5.9 ns | about 13 |
| 8 MiB | L3 (shared) | 36 ns | about 83 |
| 64 MiB | L3 slices far away, partly DRAM | 138 ns | about 320 |
| 1 GiB | DRAM, plus TLB misses | 204 ns | about 470 |

The fastest and slowest rows differ by over 100. A loop that misses to DRAM on every event
processes at most about five million events per second on one core, whatever its arithmetic.
The L3 of this large server part is slow, tens of nanoseconds, because it is a big mesh shared
by many cores; a desktop CPU with a small L3 gives 10 to 15 ns. Run the benchmark on your
acquisition PC before you rely on these. Figure [](#fig-ch02-ladder) draws the table on a log scale.

```{.figure #fig-ch02-ladder src="book/figures/plots/ch02/ladder.py" caption="Load latency by working set on the book's VM (pointer chase, mean of three runs). Each level is several times slower than the one above; from L1 to DRAM the ratio is over 100." alt="Horizontal bars on a log scale of latency per dependent load. 16 KiB in L1: 1.7 ns, about 4 cycles. 512 KiB in L2: 5.9 ns, about 13 cycles. 8 MiB in L3: 36 ns, about 83 cycles. 64 MiB in far L3 and DRAM: 138 ns, about 320 cycles. 1 GiB in DRAM with TLB misses: 204 ns, about 470 cycles." width="85%"}
```

### Bandwidth, prefetching and why sequential access is cheap

Latency is the cost of one isolated miss. Streaming is different: the hardware prefetchers see a
sequential or constant-stride pattern and fetch lines ahead of use, and the core keeps many
misses in flight. One core typically streams 10 to 20 GB/s from DRAM, a socket several times
that. So a DAQ's `Single` stream, read mostly in order, is cheap to pass through a stage. A hash
table of per-crystal state accessed at random is expensive.

Rule of thumb: **sequential bytes are cheap, random lines are expensive.** Count both when
you design a stage.

### The TLB and huge pages

The translation lookaside buffer ([TLB]{.idx key="TLB (translation lookaside buffer)"}) caches
recent virtual-to-physical translations from the page tables. With 4 KiB pages, a 64-entry first-level data TLB
covers only 256 KiB. A random access over 1 GiB misses the TLB almost every time and pays a page
walk on top of the cache miss; that is part of why the table's last row is the slowest. A huge
page (2 MiB on x86-64) makes each TLB entry cover 512 times more memory. Chapter 4 allocates the
big ring buffers on huge pages, with `madvise(MADV_HUGEPAGE)` or reserved hugetlbfs pages.

### Putting a stream into numbers

Exercise 2.1 does this by hand; here is the template for every design discussion. A brain PET
scanner at high activity might produce 30 million singles per second
(*assumption: confirm with team*; the real number depends on activity, geometry and thresholds).

| Record | Bytes per single | Stream rate | Per pipeline pass (read + write) | Per hour on disk |
|---|---|---|---|---|
| Packed word (MDQ-P1) | 8 | 240 MB/s | 480 MB/s | 0.86 TB |
| `minidaq::Single` | 16 | 480 MB/s | 960 MB/s | 1.7 TB |

Neither rate stresses DRAM bandwidth. What stresses the system is *how* the data is touched: a
sorter's time window, a histogram with one bin per crystal pair, a per-crystal calibration
lookup. Each has a working set, and the question is always whether it fits in L1, L2 or L3.

A cache line holds four 16-byte singles or eight 8-byte packed words. A 10 ns coincidence window
at 30 Msingles/s holds 0.3 singles on average, so the sorter's active window is tiny. But a sorter
that merges 72 board streams keeps 72 input cursors and 72 partly filled buffers hot, and that is
where L1 starts to matter (Chapter 10).

::: box-mistakes
- Quoting average throughput and ignoring that a stage's random accesses decide its speed.
- Benchmarking with a data set that fits in L2 and deploying with one that does not.
- Assuming the acquisition PC has the same caches as your laptop.
:::

## AoS, SoA, hot and cold data

### The intuition

An array of structures (AoS) stores each event's fields together:
`time crystal energy | time crystal energy | ...`. A structure of arrays (SoA) stores each field
in its own array: `time time time ... | crystal crystal ... | energy energy ...`. Neither is
better in general. The right layout is the one where **each pass over the data reads only the
bytes it needs, sequentially**.

```{.dot caption="Array of structures versus structure of arrays for four singles. A pass that needs only energies (green) streams through every byte of the AoS layout but only through the energy array of the SoA layout." width="95%"}
digraph G {
  node [shape=plaintext, fontname="Helvetica", fontsize=11]; edge [style=invis]; rankdir=TB;
  aos [label=<<table border="0" cellborder="1" cellspacing="0" cellpadding="5">
    <tr><td colspan="12" align="left"><b>AoS: std::vector&lt;Single&gt;, 16 bytes per single, 4 per cache line</b></td></tr>
    <tr><td bgcolor="#cfe0f3">time 0</td><td bgcolor="#f3e3cf">crystal 0</td><td bgcolor="#cfeccf">energy 0</td>
        <td bgcolor="#cfe0f3">time 1</td><td bgcolor="#f3e3cf">crystal 1</td><td bgcolor="#cfeccf">energy 1</td>
        <td bgcolor="#cfe0f3">time 2</td><td bgcolor="#f3e3cf">crystal 2</td><td bgcolor="#cfeccf">energy 2</td>
        <td bgcolor="#cfe0f3">time 3</td><td bgcolor="#f3e3cf">crystal 3</td><td bgcolor="#cfeccf">energy 3</td></tr></table>>];
  soa [label=<<table border="0" cellborder="1" cellspacing="0" cellpadding="5">
    <tr><td colspan="4" align="left"><b>SoA: one array per field</b></td></tr>
    <tr><td bgcolor="#cfe0f3">time 0</td><td bgcolor="#cfe0f3">time 1</td><td bgcolor="#cfe0f3">time 2</td><td bgcolor="#cfe0f3">time 3</td></tr>
    <tr><td bgcolor="#f3e3cf">crystal 0</td><td bgcolor="#f3e3cf">crystal 1</td><td bgcolor="#f3e3cf">crystal 2</td><td bgcolor="#f3e3cf">crystal 3</td></tr>
    <tr><td bgcolor="#cfeccf">energy 0</td><td bgcolor="#cfeccf">energy 1</td><td bgcolor="#cfeccf">energy 2</td><td bgcolor="#cfeccf">energy 3</td></tr></table>>];
  aos -> soa;
}
```

### Measured: summing energies over 100 million singles

The benchmark `bm_layout` sums every single's energy twice: from a `std::vector<Single>` (16
bytes per event) and from a separate `std::vector<float>` (4 bytes per event):

```{.cpp include="benchmarks/bm_layout.cpp" snippet="sum"}
```

Results on the book's machine (GCC 13.3, `-O2`, mean of three repetitions):

| Benchmark | 64 Ki singles (1 MiB, in L2) | 100 M singles (1.6 GB, DRAM) |
|---|---|---|
| Sum energies, AoS | 45 µs (1.45 G singles/s) | 198 ms (508 M singles/s, 7.6 GiB/s) |
| Sum energies, SoA | 44 µs (1.50 G singles/s) | 84 ms (1.19 G singles/s) |
| Gate on all fields, AoS | | 277 ms (362 M singles/s) |
| Gate on all fields, SoA | | 161 ms (625 M singles/s) |

Read it as you would in a design review:

- **In cache, layout does not matter here.** Both run at about 1.5 billion singles per second.
  The limit is the chain of dependent `double` additions: GCC will not reorder floating-point
  additions without `-ffast-math`.
- **From DRAM, SoA is 2.3 times faster**, because it reads 4 bytes per event instead of 16. The
  gap is under 4x because at 1.2 billion singles per second SoA nears the arithmetic limit again.
- **When a pass needs every field, the advantage shrinks** but did not vanish here. I first
  assumed the SoA loop was vectorized; `g++ -O2 -fopt-info-vec-optimized` showed neither loop
  was. The VM exposes no hardware counters, so the rest of the difference stays unexplained;
  Exercise 2.2 measures it with `perf stat` on real hardware. Check an explanation with a tool
  before you write it in a report.

Figure [](#fig-ch02-layout) shows the two DRAM rows side by side.

```{.figure #fig-ch02-layout src="book/figures/plots/ch02/layout.py" caption="AoS against SoA over 100 M singles read from DRAM: reading only the energies, SoA is 2.3 times faster; gating on every field, the gap shrinks." alt="Grouped bars of million singles per second. Summing energies: AoS 508, SoA 1,190. Gating on all fields: AoS 362, SoA 625." width="60%"}
```

### Hot/cold splitting

Event records carry fields of very different importance. A sorter needs time, crystal and
energy for every single; a calibration job reads a pile-up flag or a raw ADC value once a week.
In one struct, every pass pays for every field. Hot/cold splitting keeps the fields every pass
needs in a compact struct and moves the rest to a parallel array with the same index, or drops
them before the hot path:

```cpp
struct SingleHot { Picoseconds time; CrystalId crystal; KeV energy; };   // 16 B
struct SingleCold { std::uint16_t adc_raw; std::uint8_t flags; };        // rarely read
std::vector<SingleHot> hot;    // the sorter streams through this
std::vector<SingleCold> cold;  // same index; read only by QC and calibration
```

### Alignment, padding and alignas

The compiler pads a struct so each member is aligned and the size is a multiple of the struct's
alignment. Exercise 2.6 shows a status struct that wastes 19 of its 40 bytes on padding because
of member order. One rule fixes almost every case: **order members from largest to smallest
alignment**. Guard the size with `static_assert(sizeof(T) == N)` in the header, as MiniDAQ does
for `Single`, so the next person who adds a field sees the cost at compile time.

`alignas(N)` raises a type's or variable's alignment. A DAQ needs it for three things: per-thread
data on separate cache lines (false sharing, below), buffers aligned for SIMD loads (Chapter 5),
and DMA or hardware requirements (Chapter 22).

::: box-mistakes
- Adding a `bool` to a hot struct without checking `sizeof`.
- Converting to SoA for a single pass that needs every field anyway.
- Sending a padded struct over the network with `memcpy`: padding bytes have unspecified
  values and the layout is ABI-specific.
:::

## Allocation strategies: keeping the heap out of the hot path

### The intuition

`new`, `delete` and the `malloc` beneath them handle any size, any lifetime and any thread. That
generality costs a lock or a per-thread cache lookup, occasional system calls (`brk`, `mmap`),
and page faults on first touch. None of it is slow on average. All of it is unpredictable, and
the slow cases come when the system is busiest. A real-time pipeline therefore allocates
everything at start-up and recycles it.

### Three patterns

**Pre-allocate and reuse.** A buffer created once and cleared per batch.
`std::vector::clear()` keeps the capacity, so after the first batch `push_back` never allocates.
Reserve the maximum at start-up and the first batch is allocation-free too.

**Object pools.** A fixed array of objects plus a free list. Stages pass *indices* or pointers
into the pool instead of allocating; the last stage returns the buffer. Chapter 3's pipeline
cycles a pool of fixed-size batches from receiver to writer and back.

**Arenas with `std::pmr`.** The polymorphic memory resources in `<memory_resource>` (C++17)
let standard containers allocate from a resource you choose:

- `std::pmr::monotonic_buffer_resource` bumps a pointer through a buffer and frees nothing until
  reset or destroyed. Ideal for temporary containers built per batch and thrown away at its end.
- `std::pmr::unsynchronized_pool_resource` and `synchronized_pool_resource` keep pools of
  fixed-size blocks, for many small objects with individual lifetimes.
- `std::pmr::null_memory_resource()` throws on every allocation. As an arena's upstream, it
  turns "the arena was too small" into an error instead of a silent `malloc`.

Figure [](#fig-ch02-alloc) sketches the three patterns.

```{.figure #fig-ch02-alloc src="book/figures/tikz/ch02/alloc.tex" caption="Three ways to keep the heap out of the hot path: a buffer reused batch after batch, a pool whose buffers cycle from receiver to writer and back, and an arena that allocates by moving a pointer and frees everything at once." alt="Three small diagrams. Pre-allocate and reuse: one long buffer, partly filled by this batch; clear keeps the capacity and reserve is called once at start-up. Object pool: six slots, some in use, with an arrow from one slot to the next and another returning a slot to the free list. Arena: a buffer filled from the left with a bump pointer at the end of the used part; allocating moves the pointer and freeing resets everything at the end of the batch." width="100%"}
```

```{.cpp include="benchmarks/bm_alloc.cpp" snippet="pmr"}
```

### Measured, and what the measurement says

`bm_alloc` filters 64 batches of 4,096 singles three ways:

| Variant | Time for 262,144 singles | Throughput |
|---|---|---|
| New `std::vector` per batch | 1.84 ms | 144 M singles/s |
| `pmr::monotonic_buffer_resource` per batch | 1.62 ms | 165 M singles/s |
| One reused `std::vector` (`clear()` per batch) | 1.66 ms | 159 M singles/s |

The arena is about 12% faster than allocating per batch, and about the same as reusing a vector.
glibc's allocator is very fast for repeated same-sized allocations, so the *average* cost is
small. The reason to remove allocation from the hot path is the *worst* case: a `malloc` that
calls `mmap`, a first touch that page-faults (more than a microsecond), a lock contended by
another thread. Chapter 4 measures those as tail latency. The habit: **allocate at start-up,
recycle in the loop, and prove it with a test.**

### Proving a loop does not allocate

"The decoder never allocates" belongs in a test, not a comment. A separate MiniDAQ test binary
replaces the global `operator new` with a counting version and asserts that decoding 100,000
words performs zero allocations:

```{.cpp include="minidaq/tests/unit/test_zero_alloc.cpp" snippet="test"}
```

The test is not built under AddressSanitizer, which installs its own allocator. If someone adds
a `std::string` or a `std::vector` to the decoder's hot path, it fails and names the problem.

::: box-mistakes
- **`reserve()` in the loop instead of at start-up.** It allocates on a fresh vector every
  batch.
- **Hidden allocations.** `std::string` concatenation, `std::function` holding a large
  lambda, `std::to_string`, exceptions, `std::vector` copies passed by value, and the first
  `push_back` after `shrink_to_fit` all allocate. The counting test finds them; reading the
  code often does not.
- **An arena without a limit.** With the default upstream, an exhausted
  `monotonic_buffer_resource` silently falls back to `new`. Use `null_memory_resource()` as
  the upstream when "too small" must be an error.
:::

## Bit-level packing: 64-bit event words

### The intuition

Front-end electronics do not send C++ structs. They send words: fixed-size groups of bits with
fields at defined positions, packed to save link bandwidth. The DAQ decodes them and often
stores its own output packed too. Bit positions, byte order and rollover are a large part of
real DAQ work, and the bugs are subtle: a time field one bit too short works for 0.7 seconds and
then wraps.

### MiniDAQ's packed single, MDQ-P1

```{.dot caption="The MDQ-P1 packed single: 15-bit crystal id, 11-bit energy in 0.5 keV steps, and a 38-bit time counter in 5 ps steps split into a 28-bit coarse part (5.12 ns ticks) and a 10-bit fine part."}
digraph G {
  node [shape=record, fontname="Helvetica", fontsize=10];
  w [label="{63 .. 49|crystal (15)} | {48 .. 38|energy (11)\n0.5 keV/LSB} | {37 .. 10|coarse (28)\n5.12 ns/LSB} | {9 .. 0|fine (10)\n5 ps/LSB}"];
}
```

```{.cpp include="minidaq/include/minidaq/format/packed_single.hpp" snippet="layout"}
```

Be ready to defend each choice in a review:

- **15 bits of crystal id** cover 32,768 crystals; MiniDAQ's reference scanner has 18,432.
- **0.5 keV energy steps up to 1023.5 keV.** Energy resolution is around 10% (about 50 keV FWHM
  at 511 keV), so the quantization is a hundred times finer than the physics. Energies above the
  range saturate to the maximum code. Wrapping would turn a 1,100 keV event into a 76 keV one.
- **A 38-bit time counter in 5 ps units.** A coarse counter of 5.12 ns ticks (a 195.3125 MHz
  clock, *assumption: confirm with team*) with a 10-bit fine interpolation forms one binary
  counter. It wraps every $2^{38} \times 5\,\text{ps} = 1.374$ s, so the decoder must
  reconstruct absolute time.

### Shifts and masks, not bit-fields

C++ bit-fields (`std::uint64_t crystal : 15;`) look like the obvious tool. Do not use them for
formats. The order of bit-fields within a unit, whether a field may straddle units, and the byte
layout in memory are all implementation-defined. A bit-field struct describes one compiler's
ABI, not a format. Shifts and masks operate on *values*, so the same code gives the same result
on every compiler and host:

```{.cpp include="minidaq/include/minidaq/format/packed_single.hpp" snippet="codec"}
```

These functions are `constexpr`, so tests can check them with `static_assert`, and they compile
to a handful of shift and AND instructions.

### Byte order

A 64-bit word's value does not depend on byte order; its *representation in memory or on the
wire* does. MiniDAQ defines all wire and file formats as little-endian, the native order of
x86-64 and of ARM as usually configured. The conversion is a no-op on every machine you will use,
and the code stays correct on a big-endian host. The helpers from Chapter 1 convert;
`std::byteswap` is the C++23 standard version, and `std::endian::native` (C++20) gives the host
order at compile time.

To reinterpret bits between types, such as a `float`'s bits as a `uint32_t`, use
`std::bit_cast<std::uint32_t>(f)` (C++20). It is `constexpr`, well-defined, and compiles to
nothing. `reinterpret_cast` between unrelated types and type punning through a `union` are
undefined behavior in C++ (the union trick is allowed in C, not in C++).

### Rollover: getting absolute time back

The decoder sees a 38-bit counter that wraps every 1.374 s, and rebuilds absolute time by
counting wraps: a value much smaller than the last one means a wrap. "Much smaller" needs a
definition, because real hardware streams are only *approximately* ordered. MiniDAQ's threshold
is half the wrap period: a backwards jump of more than 0.69 s is a wrap, a smaller one a
slightly late word.

```{.cpp include="minidaq/include/minidaq/format/packed_single.hpp" snippet="unwrap"}
```

The unit tests drive this through twenty wraps, and through the nasty case of a word stamped
just before a wrap that arrives just after it. A lost burst longer than half a period would
silently shift time by 1.374 s; Chapter 9 adds explicit time markers from the hardware against
that. Figure [](#fig-ch02-rollover) shows the counter and the reconstruction.

```{.figure #fig-ch02-rollover src="book/figures/tikz/ch02/rollover.tex" caption="A 38-bit time counter wraps every 1.374 s. Counting wraps gives absolute time back; a backwards jump of less than half a period is a late word, not a wrap." alt="A sawtooth: the 38-bit counter rises to 2 to the 38 and drops to zero at wrap 1, wrap 2 and wrap 3, every 1.374 seconds. A straight rising line through the teeth is the absolute time, wraps times 2 to the 38 plus the counter. A dot just before wrap 2 marks a word stamped before the wrap that arrives after it; a note says a backwards jump of less than 0.69 seconds is late, not a wrap." width="100%"}
```

### The zero-allocation decoder

The decoder writes into storage the caller provides, so it never allocates, and it counts words
it cannot use instead of throwing:

```{.cpp include="minidaq/src/format/packed_single.cpp" snippet="decode"}
```

The branch for rare crystal IDs is where Chapter 24 adds time markers; a single takes one
comparison. On the book's machine it decodes about 260 to 320 million words per second on one
core (`bm_decode`: 4 Mi words in 16.0 ms; 64 Ki words, which fit in L2, in 0.20 ms). At 30
million singles per second that is about 10% of one core, leaving the budget for sorting.

::: box-mistakes
- Using C++ bit-fields to describe a wire format.
- Letting an out-of-range value wrap into a field instead of saturating or rejecting it.
- Testing a narrow time field only within its first wrap period.
:::

## False sharing

### The intuition

Cache coherence works on lines, not variables. If thread A writes `a` and thread B writes `b`,
and both sit in one 64-byte line, each write moves the line between the two cores' caches. The
threads share nothing logically and fight over one line physically. That is [false sharing]{.idx}. It is common in exactly the code a DAQ lead writes: per-stage statistics counters,
per-thread histograms, a queue's head and tail indices.

### Measured

`bm_false_sharing` has two threads each increment their own atomic counter one million times,
once with the counters adjacent (same line) and once padded to separate lines:

```{.cpp include="benchmarks/bm_false_sharing.cpp" snippet="counters"}
```

| Layout | 1 thread | 2 threads (each its own counter) |
|---|---|---|
| Same cache line | 6.2 ms | 36.1 ms |
| Padded to separate lines | 5.9 ms | 5.9 ms |

Same work per thread, six times slower, with no data shared at all. More threads, and cores on
different sockets, make it worse. Figure [](#fig-ch02-falsesharing) shows why.

```{.figure #fig-ch02-falsesharing src="book/figures/tikz/ch02/falsesharing.tex" caption="False sharing. Two cores write two different counters that share one cache line, so the line moves between their caches on every write; padded to separate lines, each line stays in one cache." alt="Left, same line, 36.1 ms: core 0 writes counter a and core 1 writes counter b, both in one 64-byte line, and a double arrow between the cores says the line moves on every write. Right, padded, 5.9 ms: counter a and counter b each sit at the start of their own line, aligned to 64 bytes, and each line stays in one cache." width="100%"}
```

### Why std::hardware_destructive_interference_size exists, and why MiniDAQ does not use it

C++17 added `std::hardware_destructive_interference_size` (in `<new>`) as the portable distance
that prevents false sharing. In practice it is awkward. GCC warns when a header uses it
(`-Winterference-size`): its value can change with `-mtune` and silently change struct layouts
between translation units, an ABI hazard. Clang with libstdc++ does not provide it before Clang
19. MiniDAQ uses a named 64-byte constant and a small wrapper:

```{.cpp include="minidaq/include/minidaq/core/cache.hpp" snippet="padding"}
```

On x86, Intel's adjacent-line prefetcher fetches lines in pairs, so 128 bytes of separation is
safer when memory is not tight; Apple's M-series cores have 128-byte lines.

### How to spot it

In code review: any array or struct of mutable per-thread data, or two atomics written by
different threads declared side by side. In a profile: an innocent increment or store that takes
hundreds of cycles. On bare-metal Linux, `perf c2c record` then `perf c2c report` lists cache
lines with "HITM" accesses (hit in another core's modified line) and the offsets touched in
each. Two threads at different offsets of one line means false sharing.

### Worked example: laying out per-stage counters

Chapter 3's pipeline has five stages. Each counts items in and out, batches, drops, filtered
items, stalls and idle polls: seven 64-bit counters, 56 bytes. Each stage increments its own
counters on every batch; a monitor thread reads them all about once a second.

In a plain array, stage 0 occupies bytes 0 to 55, stage 1 bytes 56 to 111, stage 2 bytes 112 to
167, and so on. Stage 1's first counter, bytes 56 to 63, shares a line with stage 0; stage 2
starts in the line where stage 1 ends. Neighboring stages run on different cores and now write a
shared line on every batch. The measurement above gives the cost: a factor of six on the
increments, for data that is logically private.

MiniDAQ's `StageStats` is `alignas(cache_line_size)`. Alignment rounds the size up to 64 bytes,
so an array of five fills five lines, one stage per line. Check two consequences whenever you
change such a struct:

- An eighth counter still fits in 64 bytes; a ninth makes the struct 128 bytes. Nothing breaks,
  but memory doubles. A `static_assert(sizeof(StageStats) == 64)` next to the struct makes that
  a decision someone has to take.
- The monitor's reads still move each line to its core once a second. That is true sharing at a
  rate nobody can measure. False sharing matters when *both* sides write, or one side reads, at
  the rate of the data.

The same reasoning sets the layout of `SpscRing` in Chapter 3. The producer's index and its
private copy of the consumer's index share one line, written only by the producer; the consumer
has its own line.

::: box-mistakes
- **Padding the array, not the element.** `alignas(64)` on the array aligns only its start.
  Align the element type.
- **Padding everything.** A line per small object multiplies memory and spreads one thread's
  hot data. Pad only data written by different threads.
- **Per-thread data in a `std::vector<T>` sized at run time.** Neighboring elements share
  lines. Use an aligned element type.
- **Trusting a VM benchmark to show it.** Two vCPUs may share a physical core, where false
  sharing costs less. Find it by reading the layout, and confirm with `perf c2c` where you can.
:::

::: box-regulated
Memory layout decisions become regulated artifacts in three ways.

- **Formats are interfaces.** The decoder, the list-mode writer and the Python analysis all use
  MDQ-P1. In a 62304 project its specification is a versioned, controlled document (part of the
  architecture or an interface control document, Chapter 24), and every change goes through
  change control with an impact analysis (Chapter 16). The `static_assert`s and round-trip tests
  are the verification evidence.
- **Quantization and saturation are risk-relevant.** An energy that wraps instead of
  saturating, or a time field that wraps undetected, silently corrupts data that feeds
  quantitative images. List them as causes in the hazard analysis (Chapter 15) and point to the
  tests that verify the controls (saturation, multi-wrap unwrapping).
- **Performance claims need evidence.** If the requirements state a throughput (Chapter 14),
  the benchmark that demonstrates it, with machine and compiler recorded, is part of the
  verification record.
:::

::: box-askteam
1. What is the exact word format the front-end boards send, who owns its specification,
   and how is it versioned?
2. How is time represented end to end (clock frequency, coarse/fine split, rollover
   period), and where is absolute time reconstructed?
3. What is the peak singles rate per board and for the whole scanner, and what record size
   does the acquisition PC handle internally?
4. What are the acquisition PC's CPU model, cache sizes, memory channels and NUMA
   layout?
5. Has anyone profiled the DAQ for cache misses or false sharing, and are those results
   kept anywhere?
:::

## Exercises {.unnumbered}

**Exercise 2.1 (E): How many bytes per second?** *Goal:* compute bytes/s, GiB/s and Gbit/s for 30 M
singles/s at 8, 12 and 16 bytes per single, and singles per cache line; interpret each number for
the network, memory and disk. *Time:* 30 minutes. The starter, the acceptance tests and the hints
are in `exercises/ch02/e1_stream_budget/`.

**Exercise 2.2 (M): AoS vs SoA on 100 M events.** *Goal:* implement the conversion and both sums,
benchmark them on 100 million singles and explain the gap with bytes per event and, on bare metal,
`perf stat` cache-miss counts. *Time:* 60 to 90 minutes. The starter, the acceptance tests and the
hints are in `exercises/ch02/e2_aos_soa/`.

**Exercise 2.3 (M): Take the heap out of the event loop.** *Goal:* make a filter stage
allocation-free in the steady state with a `std::pmr::monotonic_buffer_resource`, and reject batches
above capacity. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch02/e3_pmr_arena/`.

**Exercise 2.4 (H): Design a 64-bit packed single.** *Goal:* a 64-bit word with crystal, coarse
time, fine time and energy, encode/decode functions and a design note justifying every field width.
*Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch02/e4_packed_word/`.

**Exercise 2.5 (M, extra): Per-stage counters without false sharing.** *Goal:* lay out per-stage
counters so that no two stages share a cache line, and measure the speedup. *Time:* 45 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch02/e5_false_sharing/`.

**Exercise 2.6 (E, extra): Shrink a struct by reordering its fields.** *Goal:* reduce a 40-byte
status struct to 24 bytes by reordering members only, and account for every padding byte. *Time:* 20
to 30 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch02/e6_struct_layout/`.

## MiniDAQ milestone: packed format and zero-allocation decoder {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ gets its compact binary format (MDQ-P1), a stream decoder that
reconstructs absolute time across counter wraps without allocating, and its first
benchmarks. **Start:** tag `ch01`. **End:** tag `ch02`.
:::

1. Add `minidaq/include/minidaq/format/packed_single.hpp` and
   `minidaq/src/format/packed_single.cpp` as shown in this chapter, plus
   `minidaq/include/minidaq/core/cache.hpp`.
2. Add `minidaq/tests/unit/test_packed_single.cpp`: field independence, round-trip property
   test (100,000 random singles), saturation and NaN handling, unwrapping across 20 wraps,
   the late-word case, invalid crystal counting, little-endian byte decoding.
3. Add the separate `minidaq_alloc_tests` binary with the counting `operator new`.
4. Add Google Benchmark (pinned by commit in `cmake/Dependencies.cmake`) and the
   `benchmarks/` directory with `bm_latency`, `bm_layout`, `bm_alloc`, `bm_false_sharing`
   and `bm_decode`.
5. Record your machine's numbers in your learning log, using the tables in this chapter as
   the template: CPU model, compiler, flags, command line, mean of at least three
   repetitions.

**Definition of done.** `ci/run_all.sh` is green on all three presets; `minidaq_alloc_tests`
passes in the GCC debug and release builds; `bm_decode` decodes more than 100 million words
per second on your machine in a Release build. Tag `ch02`.

## Summary {.unnumbered}

- Cache lines are 64 bytes; latency grows from about 1.7 ns (L1) to about 200 ns (DRAM with
  TLB misses) here. Measure yours with `bm_latency`.
- Sequential bytes are cheap, random lines expensive. Design stages around their working set.
- Choose AoS or SoA per pass, split hot from cold fields, and guard struct sizes with
  `static_assert`.
- Allocate at start-up, recycle in the loop, and prove it with an allocation-counting test.
  The gain is predictability more than throughput.
- Define formats with shifts, masks and explicit little-endian byte order, never bit-fields or
  `reinterpret_cast`. Narrow counters wrap: test across many wraps.
- Pad per-thread data to its own line; false sharing cost a factor of six here.
- Formats and their quantization rules are controlled interfaces with risk relevance.

## Further reading {.unnumbered}

- Ulrich Drepper, "What Every Programmer Should Know About Memory", 2007,
  <https://people.freebsd.org/~lstewart/articles/cpumemory.pdf>. Old hardware, timeless
  principles.
- Richard Fabian, *Data-Oriented Design*, 2018, free online at
  <https://www.dataorienteddesign.com/dodbook/>.
- Mike Acton, "Data-Oriented Design and C++", CppCon 2014 (video on YouTube).
- Denis Bakhvalov, *Performance Analysis and Tuning on Modern CPUs*, 2nd edition, 2024,
  free online at <https://book.easyperf.net/perf_book>. Chapters on the memory hierarchy
  and on measuring cache behavior.
