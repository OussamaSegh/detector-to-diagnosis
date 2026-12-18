# Parallel computing on the CPU {#ch46}

::: box-why
A reconstruction repeats arithmetic on large arrays. Chapter 29 gave the projector threads. This
chapter asks what comes before any GPU: how much faster can it get, what limits it, and what does
parallel code change in the result? The last question matters most. A tool whose image changes with
the number of cores cannot be verified once and trusted after.
:::

**A day in the life.** A colleague's twenty-line change makes the reconstruction three times faster,
and the tests pass. A month later, two reconstructions of one phantom, made on two machines, differ
by up to 4%, and the uniformity test blames the detector. The same machine also gives two different
images. The change had every thread add into one image; the test used a 5% tolerance "for rounding"
and ran on the build server's single core.

**Before you start.** Chapters 3, 5, 28 and 29. Threads, races and ThreadSanitizer from zero are in
Chapter F5. Reading: about 1.5 hours. Exercises: 7 hours. Milestone: 2 hours. If time is short, do
Exercise 46.2 and read the answers of 46.4.

## How much faster can it get

On this book's four-core virtual machine, the forward projection of MiniDAQ's sinogram (192 views
of 227 lines, a 128 × 128 image) took 25.9 ms on one thread and 7.5 ms on four
(`measurements/part12/ch46/scaling.txt`). A whole OSEM run of four iterations and eight subsets
went from 0.275 s to 0.112 s.

| Threads | Forward | Speed-up | Back | Speed-up | OSEM, 4 × 8 | Speed-up |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 25.9 ms | 1.00 | 30.0 ms | 1.00 | 0.275 s | 1.00 |
| 2 | 14.3 ms | 1.81 | 20.5 ms | 1.46 | 0.208 s | 1.32 |
| 3 | 12.6 ms | 2.05 | 14.5 ms | 2.07 | 0.137 s | 2.00 |
| 4 | 7.5 ms | 3.46 | 8.5 ms | 3.53 | 0.112 s | 2.45 |

### Amdahl's law

If a fraction f of the run time cannot be shared, p cores give at best

S(p) = 1 / (f + (1 − f) / p).

However many cores, the speed-up never exceeds 1 / f (G. Amdahl, 1967). Turned around, the law
measures f from a speed-up: f = (p / S − 1) / (p − 1). The projections give f near 0.05, so at most
about 20 times faster on any machine. OSEM gives f = 0.21, a ceiling of 4.7: between projections,
numpy works on one core, in Python. The projector no longer limits the reconstruction; the code
around it does. Measure the whole before you optimize a part again.

The rows are not a smooth curve, because other guests share the virtual machine's cores. Fit the
law to the whole table and distrust any single row.

### Gustafson's law

Amdahl fixes the problem and adds cores. Gustafson (1988) fixes the time and lets the problem grow:
S(p) = f + (1 − f) p. Strong scaling asks how much faster one problem gets; weak scaling asks how
large a problem fits in the same time. Given 48 views per thread, the projector took 13.6 ms on one
thread and 20.5 ms on four, an efficiency of 0.66. The threads share the memory system, which the
law ignores.

### The roofline

The roofline model (S. Williams, A. Waterman and D. Patterson, 2009) bounds a kernel by its
arithmetic intensity I, in flops per byte moved:

attainable = min(P, I × B),

where P is the machine's peak flop rate and B its memory bandwidth. Left of the ridge I = P / B a
kernel is memory-bound; right of it, compute-bound. The book's machine reached 44.7 GB/s (STREAM
triad) and 34.7 GFLOP/s (SSE2, as the projector is compiled) on four threads: a ridge near 0.8
flops per byte (`measurements/part12/ch46/parallel.cpp`).

The backprojector does 8 flops per step. Its image of 128 KiB stays in each core's 2 MiB L2 cache,
so memory sees little traffic and the intensity is near 29, far right of the ridge. Yet it ran at
5.2 GFLOP/s on four threads, below both roofs. What limits it is the chain inside each step: a
floor, an index, a bounds test and two dependent read-modify-writes. The roofline gives the
ceiling, not the reason a kernel sits under it. Far below both roofs, the remedy is fewer
instructions per step or more independent work in flight, not more threads.

::: box-mistakes
- **Reading f as a property of the code.** It belongs to the code on this machine at this size.
  Threads that compete for memory look like serial work.
- **Measuring on a busy machine.** The tables here are one run each; repeat them before you trust a
  difference of 10% (Chapter 5).
- **Timing the parallel part only.** Time what the user waits for.
:::

::: box-regulated
A performance claim in a tool's documentation is a statement a verification must support (Chapter
14). Write it with the machine, the thread count and the problem size, and keep the measurement and
its script, as `measurements/part12/ch46/` does.
:::

## Data and task parallelism

Data parallelism applies one operation to many elements, split among threads: the lines of a
sinogram. Task parallelism runs different operations at once, as MiniDAQ's pipeline runs its stages
(Chapter 10). A reconstruction is mostly data-parallel.

The split is the schedule. Chapter 29 gives thread t of T a fixed contiguous chunk of lines, which
works because every line costs about the same. When the cost varies, a static split leaves threads
idle. On a triangular loop, a static split on four threads reached a speed-up of 2.1; dynamic
chunks of 8 took 0.72 s against 1.21 s, and guided chunks 0.70 s. Dynamic schedules pay with a
shared counter and lost locality; work stealing (oneTBB) keeps locality and balances only when it
must. Measure before you choose.

## OpenMP

OpenMP writes threads as pragmas that a compiler without OpenMP ignores, so the code stays serial
C++. GCC enables it with `-fopenmp`; GCC 15 implements version 4.5 of the specification, Clang 21
version 5.1. A work-sharing loop:

```cpp
#pragma omp parallel for schedule(dynamic, 16) num_threads(t)
for (std::ptrdiff_t l = 0; l < lines; ++l) {
  double sum = 0.0;
  walk(g, l, [&](std::size_t p, double w) { sum += image[p] * w; });
  out[l] = sum;
}
```

The schedule clause chooses the split: `static`, `dynamic, k`, `guided` or `runtime`. Variables
declared inside the loop are private; those declared outside are shared. That default causes most
OpenMP bugs, and the compiler does not warn. A reduction clause gives each thread a private copy and
combines the copies at the end:

```cpp
double total = 0.0;
#pragma omp parallel for reduction(+ : total)
for (std::size_t i = 0; i < n; ++i) total += values[i];
```

The specification fixes neither the order in which the copies are combined nor, without a chunk
size, which iterations each thread takes. That is the right trade for most code and the wrong one
when the order is part of the result.

### The projector with OpenMP

CR-0040 adds the build option `MINIDAQ_BUILD_OPENMP`, off by default. With it, the projector runs
its own chunks on an OpenMP team instead of `std::jthread`s:

```{.cpp include="recon/src/joseph.cpp" snippet="chunks"}
```

Thread t takes chunks t, t + team, t + 2 team and so on. With a full team that is the chunk the
`std::jthread` version gives thread t, so the partial images are the same, added in the same order:
the same bits. With 24 views and a thread count that divides 24, the test computes the expected
image from single-thread backprojections added in order:

```{.cpp include="recon/tests/test_joseph.cpp" snippet="chunks-test"}
```

The test runs in the default build and in an OpenMP build that `cuda.yml` makes on every push. The
hashes of the backprojection on 1 to 4 threads are identical in both builds, and the speed is the
same within the machine's noise.

```{.cmake include="recon/CMakeLists.txt" snippet="openmp"}
```

::: box-mistakes
- **`schedule(static)` as "my chunks".** Without a chunk size the runtime chooses the blocks.
- **A shared temporary.** Declare temporaries inside the loop, or name them in `private`.
- **OpenMP under ThreadSanitizer.** libgomp is not built for TSan, which then reports false races.
  MiniDAQ's `tsan` preset builds without OpenMP and tests the same chunks with `std::jthread`.
- **`num_threads(0)`.** The clause needs a positive number; translate "every core" to
  `omp_get_max_threads()` first.
:::

## Reductions and reproducibility

Floating-point addition is not associative: in double, (1e16 + 1) − 1e16 is 0. Every parallel
reduction reorders a sum, so its bits depend on the thread count. Ten million random floats summed
in float, in contiguous shares:

| Threads | Sum | Relative error |
|---:|---:|---:|
| 1 | 4,998,868.0 | 7.6e-05 |
| 2 | 4,999,337.0 | 1.8e-05 |
| 4 | 4,999,187.0 | 1.2e-05 |
| 8 | 4,999,257.5 | 2.0e-06 |

The double sum is 4,999,247.4. Each thread count gives another answer, and one thread is the least
accurate. Parallel code is not less accurate; it is differently accurate.

A regulated tool needs to say which property it promises. MiniDAQ's projector promises (SRS-REC-006)
the same forward projection for every thread count, and a backprojection with the same bits for the
same thread count and within 1e-12 between counts. Three ways make a reduction reproducible:

- **A fixed order for a fixed thread count.** Combine per-thread results in thread order. Cheap,
  and enough when the thread count is recorded. The projector does this.
- **A fixed order for any thread count.** Reduce fixed-size blocks and combine them in block order.
  The block size becomes part of the result.
- **A more accurate sum.** Kahan's or Neumaier's compensated summation carries the lost low-order
  bits, for about four operations per addition.

Exercise 46.2 combines the last two: blocks of 4096 values, Neumaier's sum inside and across them.

```{.cpp include="exercises/ch46/e2_reproducible_sum/solution/sum.cpp" snippet="neumaier"}
```

It gives the same bits on 1 to 16 threads, and 10^16^, a thousand ones and −10^16^ sum to exactly
1000, where a plain sum gives 0.

Atomic additions into one shared image (`std::atomic_ref<double>`, `#pragma omp atomic`) remove the
race but not the order: the bits change from run to run, and colliding threads are slow on a CPU.
GPUs often use them anyway (Chapter 48).

::: box-regulated
"The same result" needs a definition before it is a requirement: the same bits for the same
configuration, the same bits for any, or the same to a stated tolerance. A tolerance must come from
an analysis of the rounding (about 10^−16^ relative per addition in double), not from the first
number that made a test pass. A tolerance of 1% hides a lost addition.
:::

## False sharing

Two threads that write different variables in one 64-byte cache line slow each other down. Four
threads each incrementing its own counter 10^8^ times took 0.278 s with the counters adjacent and
0.033 s with each `alignas(64)`: eight times faster. The projector avoids it: each thread's partial
image is its own allocation. Watch for a small per-thread array written in a hot loop. On a
two-socket machine, also watch first-touch NUMA placement (`OMP_PROC_BIND`, `OMP_PLACES`).

## Finding a race

A data race is two unordered accesses to one location, at least one a write; in C++ it is undefined
behavior. In `image[p] += v`, two threads read, add and write back, and one addition is lost.

Exercise 46.4 is a recorded agent change that parallelizes a backprojection and lets every thread
add into the caller's image. Its test compared with the serial result to 1% of the largest pixel and
passed fifty times out of fifty, because it called the function with `threads = 0`, which the
project's `parallel_chunks` takes as one thread. Run on four threads at MiniDAQ's size, the same
code lost additions in every one of 200 runs, and the worst differed by 28%.

Three tools find such a race without luck:

- **ThreadSanitizer** (the `tsan` preset, Chapter 7) reports two unordered accesses with both
  stacks, on the first run that has them.
- **Determinism tests** run the same input many times and compare bits.
- **Ownership checks**, like the exercise's `AuditedImage`, record which thread writes each element
  and fail when two do, even when no addition was lost.

::: box-askteam
1. Which of our tools' results must be the same bits on any machine, and which only to a tolerance?
2. Is the thread count of a reconstruction part of its recorded configuration?
3. Which tests run the parallel code with more than one thread, on more than one core?
4. Which tolerances come from an analysis, and which from the first value that passed?
:::

## What this leaves out

Hand vectorization, the C++17 parallel algorithms (libstdc++ needs TBB for them, and `std::reduce`
leaves its order unspecified) and distributed memory with MPI. The further reading covers each.

## Exercises {.unnumbered}

**Exercise 46.1 (M): The projector with OpenMP, and its scaling curve.** *Goal:* run a Joseph
projector on an OpenMP team, with the forward projection under `parallel for` and the backprojection
on chunks of your own, so that the result has the bits of the C++ projector's chunks for any thread
count, with or without OpenMP; then measure its scaling curve. *Time:* 2 hours. The starter, the
acceptance tests and the hints are in `exercises/ch46/e1_openmp_projector/`.

**Exercise 46.2 (M): A parallel sum with the same bits on any number of threads.** *Goal:* a sum of
a million doubles on several threads whose result does not depend on the thread count and stays
accurate when large values cancel. *Time:* 90 minutes. The starter, the acceptance tests and the
hints are in `exercises/ch46/e2_reproducible_sum/`.

**Exercise 46.3 (M): A roofline of the backprojector.** *Goal:* count what the backprojector
computes and moves, place it on your machine's roofline, and say what limits it. *Time:* 90 minutes.
The starter, the acceptance tests and the hints are in `exercises/ch46/e3_roofline/`.

**Exercise 46.4 (A): Review an agent's parallel backprojection.** *Goal:* review a change that a
coding agent proposed, find what is wrong with it and with the test that let it through, and correct
it. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch46/e4_audit_race/`.

## MiniDAQ milestone: the projector on OpenMP, with the same bits {.unnumbered}

::: box-milestone
**Goal.** The reconstruction tool's projector can run its threads as an OpenMP team, behind an
option that is off by default, and gives the same bits as without it. **Start:** tag `ch45`.
**End:** tag `ch46`.
:::

1. Under CR-0040, add the option `MINIDAQ_BUILD_OPENMP` to `recon/CMakeLists.txt`, linking
   `OpenMP::OpenMP_CXX` and defining `RECON_OPENMP`; make the installed package find OpenMP when it
   was built with it.
2. Run `parallel_chunks` on an OpenMP team with the same chunks, and add
   `recon::parallel_backend()`.
3. Add the test `EachThreadOwnsAFixedChunkOfLines` and the requirement it verifies, SRS-REC-010: the
   OpenMP path gives the bits of the `std::jthread` path for every thread count.
4. Add a job to the workflow `cuda.yml` that builds with `MINIDAQ_BUILD_OPENMP=ON` and runs the
   reconstruction tool's tests and this chapter's exercises.
5. Measure (`measurements/part12/ch46/run.sh`) and add Exercises 46.1 to 46.4.

**Definition of done.** `recon_tests` and `tools.recon_cpp` pass with and without OpenMP; the hashes
of the backprojection agree between the two builds; `docs.srs` and `docs.trace` pass; the sanitizer
and static analysis builds are clean; every starter of the chapter fails. Tag `ch46`.

## Summary {.unnumbered}

- Amdahl's law bounds the speed-up of a fixed problem by its serial fraction; on four threads the
  projector's serial fraction was about 5%, OSEM's 21%, because the numpy code between projections
  is serial.
- Gustafson's law scales the problem with the cores; the projector's weak scaling reached 0.66 on
  four threads, limited by shared resources the law ignores.
- The roofline bounds a kernel by min(P, I × B); the book's machine has 44.7 GB/s and 34.7 GFLOP/s
  on four threads, and the backprojector, at 5.2 GFLOP/s, sits below both, limited by the latency of
  each step.
- OpenMP expresses threads with pragmas; `parallel for`, schedules and reductions leave the split
  and the order of combination to the implementation.
- MiniDAQ's projector runs its own chunks on an OpenMP team (`MINIDAQ_BUILD_OPENMP`, off by default)
  and gives the same bits as with `std::jthread` (SRS-REC-010).
- Floating-point sums depend on their order; ten million floats gave five different sums on five
  thread counts.
- A reproducible reduction fixes the order: per thread for a fixed thread count, per block for any,
  with compensated summation for accuracy.
- False sharing made four independent counters eight times slower.
- A race in a backprojection lost additions in every run at MiniDAQ's size; a test that runs one
  thread, or a tolerance of 1%, does not see it.

## Further reading {.unnumbered}

- G. M. Amdahl, "Validity of the single processor approach to achieving large scale computing
  capabilities", *AFIPS Spring Joint Computer Conference*, 1967.
- J. L. Gustafson, "Reevaluating Amdahl's law", *Communications of the ACM* 31(5), 1988.
- S. Williams, A. Waterman and D. Patterson, "Roofline: an insightful visual performance model for
  multicore architectures", *Communications of the ACM* 52(4), 2009.
- OpenMP Architecture Review Board, *OpenMP Application Programming Interface*, the specification
  and its examples document, at openmp.org.

