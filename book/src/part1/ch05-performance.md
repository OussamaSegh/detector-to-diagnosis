# Profiling and performance engineering {#ch05}

::: box-why
In a product team, *optimize* means improving a measured number by an amount you can state with
confidence, on the product's machine, without breaking anything. A plain loop with an `if`
benchmarks five times faster than it runs on real data only because the benchmark reuses one batch
and the branch predictor learned it. "The sort stage went from 37 to 130 M singles/s on the reference PC (10
repetitions each, 95% interval for the speedup 3.4x to 3.6x)" is engineering. This chapter teaches
that kind.
:::

**Before you start.** Chapters 2 to 4: caches and data layout, the five-stage pipeline, and
real-time measurement. You need `perf`, from the package `linux-tools` on Ubuntu. On a kernel
without a matching package, the binary from any recent `linux-tools-<version>` directory works. You
also need permission to use it (root, or `kernel.perf_event_paranoid` at 1 or lower). Reading: about
3 hours. Exercises:
10 to 13 hours. Milestone: 2 hours.

Numbers come from Chapter 4's machine: a 4-vCPU Intel Xeon at 2.30 GHz in a Firecracker VM, with
AVX2 and AVX-512 F, BW, VL, and Linux 6.18. They use GCC 13.3 at `-O2` unless stated, and Google
Benchmark 1.9.1. Single-threaded benchmarks are pinned to CPU 2 with `taskset`, and each number is
the median of 5 repetitions. The hypervisor
hides the hardware counters, so the chapter also shows what you learn without them.

## Benchmark hygiene

A benchmark is an experiment, with a control, noise and ways to be wrong. The compiler may have
deleted the code. The data may always be in cache, or a predictor may have memorized the input. The
frequency may have changed, or one run may have been quiet. Ask:
"what would the hardware have to be doing for this number to be true?"

### Anatomy of a Google Benchmark

Google Benchmark runs your loop body until the time per iteration is stable and reports time and
your counters. The energy filter benchmark used throughout:

```{.cpp include="benchmarks/bm_energy_filter.cpp" snippet="loop"}
```

Four details each prevent a mistake:

- **`benchmark::DoNotOptimize(kept)`** forces the compiler to compute `kept`; without
  `DoNotOptimize` the call may be deleted, giving "0.3 ns per iteration" at any size.
- **`benchmark::ClobberMemory()`** is a compiler barrier that makes the writes to `out` happen.
- **A different batch in every iteration**, from a pool of 64 batches of 4,096 singles (4 MiB): the
  most important line, as the next section shows.
- **`SetItemsProcessed`**, on the line after the loop in `benchmarks/bm_energy_filter.cpp`,
  reports items per second, the unit of the pipeline's requirements.

Run benchmarks from a release build, pinned, with repetitions:

```text
taskset -c 2 build/release/benchmarks/bm_energy_filter \
    --benchmark_filter='BM_EnergyFilter/./50/0/4096' --benchmark_repetitions=5
```

With repetitions, Google Benchmark also prints the coefficient of variation (CV). Read it first.
Below 2% is quiet on this machine. Above 5%, a 5% difference between versions means nothing.

### The trap of the repeated input

The energy filter keeps the singles whose energy lies in a window, such as 400 to 650 keV around the
511 keV photopeak. The obvious implementation branches:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="branchy"}
```

Here is the same batch every iteration against a different one, with energies uniform over 0 to 1,000 keV, a
window that passes 50%:

| Input, 4,096 singles per iteration | M singles/s, branchy |
|---|---|
| The same batch every iteration | 1,028 |
| A different batch every iteration (64 in turn) | 193 |

A factor of 5.3 from one line of benchmark code: the predictor learned 4,096 singles repeated a
million times. The same trap exists for caches, the allocator and lookup tables. The rule: **the
benchmark's input must have the statistics and the cache state of the real input**. Cycle through a
pool of batches, or generate inputs outside the timed region.

### Frequency, pinning and other noise

A core's frequency is not constant: turbo raises it when few cores are busy, heat and idle lower it.
Google Benchmark warns ("CPU scaling is enabled") unless the governor is `performance`. On a
dedicated benchmark machine:

- **Fix the frequency**: `cpupower frequency-set -g performance`, and disable turbo (with
  `intel_pstate`, write 1 to `/sys/devices/system/cpu/intel_pstate/no_turbo`). You want
  reproducible, not fast.
- **Pin** with `taskset -c 2`, on a core that takes no interrupts and whose SMT sibling is idle
  (Chapter 4).
- **Repeat**: 5 repetitions for a look, 10 or more for a decision. Report the median: interruptions
  only add time.
- **Interleave** two builds' runs (A, B, A, B) so drift affects both; within one binary,
  `--benchmark_enable_random_interleaving=true`.

In a VM, the hypervisor controls frequency and shares the core: use more repetitions and compare two
versions in one session, never today's number with last week's.

### Other ways to measure the wrong thing

- **`PauseTiming` around small bodies.** Pausing reads clocks, which is fine around a sort of tens
  of microseconds. For a body of a few nanoseconds, move the preparation out of the loop.
- **Measuring the debug build.** "Library was built as DEBUG" means the benchmark library. Check
  your own code too.
- **Benchmarking a different machine.** An AVX-512 kernel on a laptop without AVX-512 measures the
  fallback.
- **Ignoring the share.** Make 2% of the workload 10 times faster and you save 1.8%. Profile first.

::: box-mistakes
- **Comparing numbers from different sessions or machines.** Interleave A and B on one
  machine, in one session.
- **Reporting a number without the CV.** A difference smaller than the noise is not a result.
:::

## Finding where the time goes: perf and flame graphs

A benchmark answers "how fast is this piece?", a profiler "which piece matters?" A sampling profiler
records each thread's call stack, say 999 times per second; a function in 12% of the samples used
about 12% of the CPU. With 10,000 samples, 12% is known to about one point, and 0.1% is noise.

### perf stat: counting

`perf stat` counts events. On bare metal the interesting ones come from the CPU's performance
monitoring unit (PMU): cycles, instructions (their ratio, IPC, is the first number to read), branch
misses and cache misses. The book's VM has no PMU:

```text
$ perf stat -- taskset -c 2 build/release/benchmarks/bm_energy_filter \
      --benchmark_filter='BM_EnergyFilter/1/50/0/4096$'
...
 Performance counter stats for 'taskset -c 2 build/release/benchmarks/bm_energy_filter ...':

           1238.87 msec task-clock                #    0.999 CPUs utilized
                 3      context-switches          #    2.422 /sec
                 1      cpu-migrations            #    0.807 /sec
              2274      page-faults               #    1.836 K/sec
   <not supported>      cycles
   <not supported>      instructions
   <not supported>      branches
   <not supported>      branch-misses
```

Software events still answer questions. One CPU used, three context switches in 1.2 seconds and one
migration (`taskset` itself) mean an undisturbed run. Thousands of switches per second mean that a
stage blocks. Migrations mean an unpinned thread. On the acquisition PC, ask for hardware events:

```text
perf stat -e cycles,instructions,branches,branch-misses,cache-references,cache-misses -- cmd
perf stat --topdown -- cmd      # Intel: top-down breakdown, where supported
```

**Top-down analysis** (Yasin's method) sorts every pipeline slot into four kinds: *retiring* (useful
work), *bad speculation* (work thrown away after a branch misprediction), *front-end bound* (waiting
for instructions) and *back-end bound* (waiting for data or execution units). Removing branches will
not help a back-end-bound loop. Bakhvalov's book (Further reading) is the practical reference.

### perf record and perf report: sampling

Sample the latency tool for 8 seconds, then list the hottest functions:

```text
perf record -e cpu-clock -F 999 -g -- build/profile/minidaq/apps/minidaq_latency --rate 10e6 --seconds 8
perf report --no-children --sort symbol
```

- **`-e cpu-clock`** samples on a software timer, which works in a VM. On bare metal the default
  `cycles` also sees time with interrupts disabled.
- **`-F 999`**: an odd rate avoids lockstep with the 1,000 Hz or 250 Hz timer tick.
- **`-g`** records call stacks. The `profile` preset compiles at
  `-O2 -g -fno-omit-frame-pointer -mno-omit-leaf-frame-pointer`, so `perf` follows frame pointers,
  which is cheap and reliable. The alternatives are `--call-graph dwarf` (large files) and
  `--call-graph lbr` (Intel, bare metal).
- **`perf report`** lists *self* time with `--no-children`, and inclusive time without it.
  `perf annotate <function>` shows samples per instruction.

Stacks through a library built without frame pointers may be cut short. Ubuntu 24.04 and Fedora 38
and later build their packages with them.

### A flame graph of MiniDAQ

A flame graph shows all the stacks at once: each box is a function, its width the share of samples
with it on the stack, the boxes above it its callees. Wide *plateaus*, boxes with nothing on top,
spend time in their own code. This book's figures highlight the sort stage's path and leave out
frames under 0.3%. `tools/flamegraph.sh` records with `perf` and renders with Brendan Gregg's
FlameGraph scripts:

```text
tools/flamegraph.sh before.svg build/profile/minidaq/apps/minidaq_latency --rate 10e6 --seconds 8
```

```{.figure #fig-ch05-flame-before src="book/figures/plots/ch05/flame_before.py" caption="MiniDAQ at 10 M singles/s with the default profile, before the fix (cpu-clock, 999 Hz, 8 seconds, all threads). The source thread and its synthetic generator take about half of all samples; the widest box in the product's own code is `time_order` under the sort stage. The interactive SVG is in `measurements/ch05/flame/`." alt="A flame graph, the share of samples from 0 to 100 percent across, stacks growing upward. The bottom row splits by thread: decode, pair, sort, the source with about half of all samples, and write. Inside the source, the synthetic generator's random number functions are wide. Under the sort thread, a highlighted tower of std::sort and introsort frames ends in time_order, the widest box in the product's own code." width="100%" inputs="measurements/ch05/flame book/figures/plots/ch05/flamelib.py"}
```

Reading Figure [](#fig-ch05-flame-before) from the bottom, the samples divide by thread:

- **The source thread, 52%.** Most of it is the *synthetic* data generator (27%): random
  distributions and the Mersenne Twister. It is test infrastructure, but it competes for the same
  cores. Exercise 5.2 fixes it.
- **The sort stage, 18% inclusive**, of which **`time_order` alone is 11.7% self time**, more than
  the sort around it. It is a comparison of two 64-bit integers, made as a call millions of times.
- **Kernel entries and `[vdso]`.** `[vdso]` (12.8% self) is the source reading the clock to pace its
  output, which is a simulator cost. `finish_task_switch` (14.5% self) is threads blocking and
  waking on
  their channels (Chapter 3), not a hotspot.

### The fix: let the compiler inline the comparison

The sort stage called `std::sort(v.begin(), v.end(), time_order)`. A function passed by name is a
function pointer, `bool (*)(const Single&, const Single&)`, so each comparison is an indirect call,
which GCC 13 at `-O2` does not resolve. A lambda or function object has its *own type*, so the call
is direct and inlinable:

```{.cpp include="minidaq/include/minidaq/pipeline/acquisition_pipeline.hpp" snippet="order"}
```

`bm_sort` sorts batches as the decoder produces them, almost in time order, three ways:

| Comparator (4,096 singles, decoded order) | M singles/s |
|---|---|
| `time_order` (function pointer) | 37.9 |
| Lambda calling `time_order` | 136.5 |
| `TimeOrder{}` (function object) | 117.3 |

Inlined, the comparator is 3.1 to 3.6 times faster; the lambda and the function object trade places
across builds. On shuffled input the gap almost closes (14.3, 18.7 and 19.1 M singles/s) because
mispredictions and data movement dominate, but the decoder delivers almost-sorted input.

The pipeline benchmark, before and after one changed line:

| Batch size | Before (median M words/s) | After (min / median / max) |
|---|---|---|
| 64 | (not limited by sort) | 45.7 / 46.7 / 48.5 |
| 512 | (not limited by sort) | 98.0 / 100.0 / 102.3 |
| 4,096 | 33.1 | 79.5 / 84.2 / 87.5 |

Batches of 4,096 are 2.5 times faster, and the bottleneck moved: after the fix
(Figure [](#fig-ch05-flame-after)) the sort stage is 11.4% inclusive, and batches of 512 are
fastest. Fix the top item, profile again.

```{.figure #fig-ch05-flame-after src="book/figures/plots/ch05/flame_after.py" caption="The same run after the fix. `time_order` is gone as a separate frame (inlined); the sort stage shrank from 18% to 11% of samples." alt="The same flame graph after the fix. The highlighted sort path under the sort thread is narrower, about 11 percent of the samples instead of 18, and time_order no longer appears as a frame of its own because the comparison is inlined. The source thread is still the widest part." width="100%" inputs="measurements/ch05/flame book/figures/plots/ch05/flamelib.py"}
```

### VTune and uProf

`perf` is scriptable, so it serves CI and remote machines. Intel VTune and AMD uProf, free graphical
profilers, add guided top-down analysis, memory-access analysis by source line and lock-wait
timelines; the first two need hardware counters.

::: box-mistakes
- **Profiling a debug build.** Profile the optimized build, with frame pointers and debug
  information added.
- **Too few samples.** 0.5% between two profiles of 2,000 samples is noise.
- **Fixing the test harness and calling it the product.** Know which boxes are yours.
:::

## The compiler as a tool

Compiler options are measurable inputs. `-O2`, this book's release default, does nearly every
optimization that does not trade size for speed, and since GCC 12 vectorizes loops whose gain is
certain. `-O3` adds more aggressive inlining, function cloning, loop transformations and bolder
vectorization. `-march=<cpu>` allows every instruction of that CPU. Link-time optimization (LTO)
works across translation units. Profile-guided optimization (PGO) recompiles with a representative
run's branch and call frequencies.

### Measured: five builds of the same code

`measurements/ch05/flags/run_flags.sh` builds the benchmarks five ways with GCC 13.3 and runs each
build twice, interleaved, 5 repetitions per run. Cells are medians of the 10 runs: M items/s for
`-O2`, a ratio to `-O2` for the others.

| Benchmark | `-O2`, M items/s | `-O3` | `-march=native` | LTO | PGO |
|----------------------------|----------|------|--------------|------|------|
| Decode, 64 Ki words | 330 | 1.32x | 1.50x | 1.52x | 1.41x |
| Energy filter, branchy, 50% | 190 | 0.99x | 0.97x | 0.98x | 1.03x |
| Energy filter, branchless, 50% | 901 | 1.00x | 1.02x | 0.98x | 0.98x |
| Sort, function pointer, 4,096 | 38.8 | **3.28x** | 0.98x | **3.07x** | **3.19x** |
| Sort, lambda, 4,096 | 136 | 0.99x | 0.77x | 0.77x | 0.88x |
| Pipeline, batch 4,096 | 86.4 | 0.92x | 1.03x | 1.04x | 1.07x |

The two rounds agreed within 3% for most cells and within 10% for all
(`measurements/ch05/flags/summary.md`). What the table says:

- **There is no best setting.** `-O3` made the decoder 32% faster and the pipeline 8% slower.
  `-march=native` and LTO made the lambda sort 23% slower, in both rounds.
- **The function-pointer sort is the instructive row.** `-O3`, LTO and PGO all made it about 3.2
  times faster, each by inlining the comparator. They probably do it through constant propagation
  (`-O3`, LTO) and indirect-call promotion (PGO). `-fopt-info-ipa` and `-fopt-info-inline` show it.
  The source
  fix gets that at `-O2` without heuristics.
- **Unexplained gains are not gains yet.** Every option made the decoder 1.3 to 1.5 times faster,
  and nothing in its single translation unit explains it. Without hardware counters, the cause is a
  hypothesis.
- **PGO's training matters.** This build trained on the benchmarks it was measured on, the best
  case. Train the real program on a recorded acquisition.

MiniDAQ stays at `-O2` without `-march`; flags are an input to re-measure on the acquisition PC's
CPU. Figure [](#fig-ch05-flags) shows the ratios as a map.

```{.figure #fig-ch05-flags src="book/figures/plots/ch05/flags.py" caption="Five builds of the same code, as speed ratios to -O2 (medians of ten interleaved runs). Every option speeds something up and slows something else down." alt="A grid of speed ratios, rows decode, filter branchy, filter branchless, sort with a function pointer, sort with a lambda and the pipeline, columns -O3, -march=native, LTO and PGO. The function-pointer sort is 3.28, 0.98, 3.07 and 3.19 times faster. Decode is 1.32 to 1.52 times faster with every option. The lambda sort is slower with native, LTO and PGO, 0.77 to 0.88. The filters are all within 3 percent of 1, and the pipeline from 0.92 to 1.07." width="70%" inputs="measurements/ch05/flags/summary.md"}
```

### Reading the assembly

When a measurement surprises you, read the compiler's output:

- **Compiler Explorer** (<https://godbolt.org>) colors the assembly by source line for any compiler
  and flags: the fastest way to answer "does this inline?" in a review.
- **`objdump -d --no-show-raw-insn -C file.o`** shows what is in your build. The branchy filter
  compiles to two conditional jumps per single, one per half of `e >= lo && e <= hi`:

  ```text
  458:  movss  0xc(%rax),%xmm0      ; load the energy (offset 12 in Single)
  45d:  comiss %xmm2,%xmm0          ; compare with lo
  460:  jb     47b                  ; below lo: skip
  462:  comiss %xmm0,%xmm1          ; compare hi with the energy
  465:  jb     47b                  ; above hi: skip
  ...                               ; copy 16 bytes, ++k
  47b:  add    $0x10,%rax           ; next single
  ```

- **`perf annotate`** shows the same assembly with the profile's samples per instruction.

GCC's `-fopt-info-vec-optimized` and `-fopt-info-vec-missed` report which loops it vectorized and
why not; Clang's `-Rpass=loop-vectorize`, `-Rpass-missed=loop-vectorize` and `-Rpass=inline` do the
same.

::: box-mistakes
- **`-march=native` in a shipped build.** It may crash with an illegal instruction on a CPU without
  the build machine's extensions. Target the acquisition PC's CPU, or dispatch at run time.
- **A PGO profile that silently did not apply.** A missing profile is ignored, as in this chapter's
  first PGO measurement; check `-Wmissing-profile`.
:::

## Branches, branchless code and SIMD

### Branch prediction

A core guesses every branch from its history. A wrong guess throws away the work, roughly 15 to 20
cycles on recent x86 cores (Agner Fog gives each CPU's figure). On random data a branch is wrong
about as often as its less likely outcome, so the window sets the expected mispredictions per
single:

| Window (keV) | Pass | P(e ≥ lo) | Mispredictions per single (expected) | Branchy, M singles/s | ns per single |
|------------|------|------|--------------|------------|--------|
| 450 to 550 | 10% | 0.55 | about 0.55 | 161 | 6.2 |
| 250 to 750 | 50% | 0.75 | about 0.50 | 193 | 5.2 |
| 50 to 950 | 90% | 0.95 | about 0.10 | 535 | 1.9 |

(The first row is 0.45 + 0.55 × 0.18.) Between the 50% and 90% rows, 0.4 mispredictions per single
cost 3.3 ns: about 8 ns, or 19 cycles, each, as published. The 10% window is *slower* than the 50%
one though it copies less. Sorted by energy, the branchy loop is fastest (1,121 M singles/s at 10%),
but real data is not sorted. Figure [](#fig-ch05-filters) compares the four kernels on random input.

```{.figure #fig-ch05-filters src="book/figures/plots/ch05/filters.py" caption="The energy filter kernels against the share of singles that pass, on random input (medians, batches of 4,096). The branchy kernel is fast only when the predictor can guess; the branchless and SIMD kernels do not care. The cross is the repeated-batch trap." alt="Million singles per second against the share inside the window, 10, 50 and 90 percent. Branchy: 161, 193 and 535. Branchless: 891, 915 and 940. AVX2 and AVX-512: about 835 at every share. A cross at 50 percent marks the branchy kernel on the same batch every iteration, 1,028, faster than every honest measurement." width="62%" inputs="measurements/ch05/bm_energy_filter.json"}
```

### Branchless code

The branchless version always copies the single and advances the output index only if it passed:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="branchless"}
```

`&`, not `&&`, makes both comparisons run, so there is no branch to mispredict. It copies every
single, and in exchange its speed is the same for any input:

| Kernel, M singles/s (4,096 per batch, 64 fresh batches) | 10% | 50% | 90% |
|------------------------------------|-------|-------|-------|
| branchy | 161 | 193 | 535 |
| branchless | 891 | 915 | 940 |
| AVX2 (2 singles per register) | 835 | 835 | 838 |
| AVX-512 (4 singles per register) | 839 | 836 | 839 |

The branchless loop is 4.7 times faster at 50%, and data-independent: a stage whose cost depends on
the energy distribution has a latency that depends on the patient. Branchless wins when the branch
is unpredictable and both paths are cheap; compilers choose it themselves in simple cases (a
conditional move, `cmov`).

### SIMD for the energy window

SIMD applies one operation to a register: 8 floats in 256-bit AVX2, 16 in 512-bit AVX-512. A filter
is a *compaction*: each output position depends on how many before it passed. Neither GCC 13 nor
Clang 18 auto-vectorizes it ("couldn't vectorize loop" in `-fopt-info-vec-missed`), so it needs
intrinsics.

A 256-bit register holds two 16-byte singles, with their energies in float lanes 3 and 7. One
comparison per bound gives a mask, and `movemask` extracts the two energy bits. If only the second
single passed, swapping the halves moves it to the front. The output index advances by the number
kept:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="avx2"}
```

The AVX-512 version handles four singles and packs selected lanes with `vpcompressq`:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="avx512"}
```

Both use `__attribute__((target(...)))`, so the rest of the program stays at the baseline
instruction set, and the library picks the kernel at run time:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="dispatch"}
```

The unit test requires identical output from all four kernels: sizes 0 to 37, inclusive bounds, NaN
and infinities, in-place use, a short output. `std::experimental::simd` (libstdc++ since GCC 11)
has no compress operation. C++26's `std::simd` has one (`compress`, P2664), but GCC 13 and Clang 18
do not ship it.

### When SIMD does not help

The SIMD kernels are *not faster* than the branchless loop (835 against 915 M singles/s), for four
reasons:

1. **Memory traffic limits the loop.** A plain `memcpy` of the same batches costs 0.6 ns per single,
   the branchless filter 1.1 ns.
2. **The layout wastes lanes.** An array of structures (AoS) holds one energy per four floats. A
   count-only kernel runs at 0.90 ns per single as scalar code and 0.50 ns with AVX-512. A structure of
   arrays (Chapter 2) would compare 16 energies per instruction.
3. **The work per element is too small** to pay for compaction's shuffles and masks.
4. **Wide registers can cost frequency** on some Intel server CPUs. Measure on the acquisition
   PC's CPU.

On 1 Mi singles (16 MiB) every kernel slows down: branchless runs at 765 and AVX-512 at 733 M
singles/s at 50%. On 100 M singles (Exercise 5.1) both run at about 340 M singles/s, the memory
stream's speed. So `FilterKernel::best` is the branchless kernel on every CPU (`best_kernel()` says
why). `FilterKernel::simd` waits for a layout change.

### Histogramming

The live energy spectrum is `++h[code]` for each single's 11-bit energy code, with a trap that
Exercise 5.4 measures:

| Codes (1 Mi per call) | Simple, G codes/s | Four sub-histograms, G codes/s |
|---|---|---|
| Uniform over 2,048 bins | 2.10 | 2.26 |
| 511 keV photopeak, sigma 25 keV | 2.06 | 2.11 |
| One constant code | 0.41 | 1.24 |

When the next code hits the same bin, its load waits for the previous store. So identical codes form
one long dependency chain. Four sub-histograms used in turn make four independent chains:

```{.cpp include="exercises/ch05/e4_energy_spectrum/solution/spectrum.cpp" snippet="split"}
```

A real photopeak spreads over more than 100 codes of 0.5 keV, so both run near 2 G codes/s, two
hundred times the scanner's rate. The constant code matters anyway: a stuck channel or test pulser
produces it, exactly when monitoring must keep up.

::: box-mistakes
- **Compiling the whole program with `-mavx512f`** to use one kernel. Use the `target`
  attribute and a run-time check.
:::

## Performance budgets and regression gates

### A budget per stage

"Acquire at 10 M singles/s without loss" becomes testable when it is divided among the stages. Each
stage runs on its own core with 100 ns per single. One that needs 90 ns has no margin for a firmware
change that doubles the rate. `docs/performance-budget.md` lists each stage's cost, margin and
benchmark:

| Stage | Measured, ns per single | Margin at 10 M/s | Margin at 30 M/s | Benchmark |
|------------------------|------------------|----------|----------|------------------|
| Receive (source) | not yet measured | | | Chapters 9 and 23 |
| Decode | 3.0 | 33x | 11x | `bm_decode` |
| Energy window (branchless) | 1.1 | 90x | 30x | `bm_energy_filter` |
| Sort (batch of 4,096) | 7.4 to 8.5 | 12x | 4x | `bm_sort` |
| Pair | not measured separately | | | `bm_pipeline` only |
| Energy spectrum | 0.44 (0.81 for a constant code) | over 100x | over 40x | Exercise 5.4 |
| Whole pipeline (5 threads, 4 vCPUs) | 11.6 | 8.6x | 2.9x | `bm_pipeline` |

The 30 M singles/s column uses Chapter 2's high-activity estimate (ask your team).
The receive stage comes in Chapters 9 and 23, and the pair stage shows only in the whole-pipeline
row, which binds at under 3x margin at the high rate. The gate re-measures every row on every merge
request; a margin below two is a design discussion. Figure [](#fig-ch05-budget) shows the margins on
a log scale.

```{.figure #fig-ch05-budget src="book/figures/plots/ch05/budget.py" caption="The performance budget: measured nanoseconds per single for each stage, against the 100 ns that 10 M singles per second allow each stage and the 33 ns at 30 M. The whole pipeline is the binding row." alt="Horizontal bars on a log scale of nanoseconds per single: energy spectrum 0.44, energy window 1.1, decode 3, sort 7.4 to 8.5, whole pipeline 11.6. A dashed line at 100 ns marks the budget at 10 million singles per second, and a dotted line at 33 ns the budget at 30 million; the whole pipeline is the closest to it, under three times below." width="80%"}
```

### How do you prove a speedup is real?

"It got 8% faster" is a statement about two noisy distributions. The box makes it a fact.

::: {.box-steps #steps-ch05 title="On the job: prove a speedup is real"}
1. **Run both versions on the same machine, interleaved, with enough repetitions** (10 or more).
2. **Compare medians, and give the effect as an interval**: "1.06 to 1.11 times faster (95%
   confidence)". Exercise 5.5 bootstraps it: resample each side's runs, recompute the ratio of
   medians thousands of times, take the percentiles.
3. **Test whether the difference could be noise**, with a rank test such as Mann-Whitney U, which
   assumes nothing about the distributions' shape.
4. **Check that the speedup reaches the program**: re-run the pipeline benchmark and the profile.
5. **Explain it**, or it may be alignment or frequency.
:::

### The regression gate

Optimizations erode: a virtual call in the hot loop, a `std::function` for a template, a log line
per batch. A CI regression gate catches each at its merge request. `tools/perf_suite.sh` runs a
short, stable set of benchmarks, pinned, with 10 repetitions. `tools/perf_gate.py` fails if a
benchmark is more than 5% slower than a committed baseline *and* the difference is significant at
the 1% level:

```{.python include="tools/perf_gate.py" snippet="compare"}
```

The threshold alone fails at random on a noisy machine; the test alone flags real but irrelevant
differences of 0.5%. The exact test is cheap for 5 to 20 repetitions:

```{.python include="tools/perf_gate.py" from="def mann_whitney_p_less" to="u = sum("}
```

The rest of the function counts the exact distribution of U, in `tools/perf_gate.py`.

This chapter's CI job, `.github/workflows/perf.yml` at tag `ch05`, runs only on a dedicated runner
labelled `perf`, with its own baseline (`benchmarks/baseline/<runner>.json`), since shared cloud
runners vary. Chapter 20 replaces it with an A/B comparison on one runner. Re-record the baseline in
the merge request of an intentional slowdown.

A gate is a control only when it runs. MiniDAQ's had no `perf` runner for twelve chapters, so it
never ran while Chapter 10 cut throughput by more than half and the budget kept quoting 86 M
words/s. Run by hand in the release checks of 0.3.0, it failed at once. That led to a problem report
with a corrective action (MDQ-PR-014, Chapter 16). Since then `tools/release_checks.sh` runs the
gate before every release. Look for a check's last run, not its configuration.
Figure [](#fig-ch05-gate) shows the gate's two conditions.

```{.figure #fig-ch05-gate src="book/figures/tikz/ch05/gate.tex" caption="The performance regression gate. A benchmark fails only when its median is more than 5% slower than the baseline and the difference is significant." alt="A flow: perf_suite.sh, pinned with 10 repetitions, and the baseline from the same runner feed a first question, more than 5 percent slower in medians? No leads to ok. Yes leads to a second question, significant by an exact Mann-Whitney test with p below 0.01? Yes leads to REGRESSION; no, it is noise, leads to ok. A note says a threshold alone fails at random and a test alone flags 0.5 percent that do not matter." width="95%"}
```

A second run against the baseline gave ratios from 0.952 to 1.025 and passed (the sort's 4.8%
slowdown had p = 0.22). Then the sort stage got the function pointer back, as at tag `ch04`:

```text
benchmark                                     speed        p  verdict
BM_DecodePacked/65536                         1.015   0.9856  ok
BM_EnergyFilter/1/50/0/4096                   1.006   0.7106  ok
BM_EnergyFilter/3/50/0/4096                   0.985   0.0716  ok
BM_HistogramRecord                            1.033   0.9474  ok
BM_Pipeline/4096/64/real_time                 0.381   0.0000  REGRESSION
BM_SortFunctor/4096/0                         0.984   0.0952  ok
```

The pipeline fell to 38% and the gate failed. The sort benchmark did not notice, because it calls
`std::sort` with `TimeOrder{}` directly: a micro-benchmark protects the code it calls, not the code
the product calls.

::: box-mistakes
- **Too many gated benchmarks.** Gate the few that cover the budget table; run the rest by
  hand.
- **Silently updating the baseline.** It accepts a slowdown, so it belongs in the review, with
  a reason.
:::

::: box-regulated
- **Performance requirements are requirements.** Each throughput or latency needs a verification
  method with a pass criterion, an environment (the acquisition PC model and configuration) and a
  recorded result. Keep the budget table's and the gate's raw outputs with the release.
- **Optimizations are changes.** A faster algorithm, a SIMD kernel or a new flag goes through change
  control, review and regression testing like a feature. Keep a SIMD kernel's equivalence test
  against the scalar reference permanently.
- **Compiler and flags are configuration items.** Record the compiler version, flags (LTO and PGO
  included) and the PGO training data, and treat a flag change like a dependency upgrade.
- **Determinism versus speed.** `-ffast-math` reorders floating-point arithmetic, and a faster
  random generator changes a simulation's stream. Where processing affects image quantification,
  analyze the effect on the output (Chapter 11), not only the speed.
:::

::: box-askteam
1. What throughput and latency requirements exist, in which document, verified on which reference
   PC?
2. Is there a performance suite or benchmark machine today, who reads its results, and when did it
   last catch something?
3. Which compiler versions and flags build releases (`-march`, LTO, PGO), and who decides changes?
4. Which CPU does the acquisition PC have (AVX-512 or not), and can we run `perf` with hardware
   counters on a development unit?
5. Where has performance hurt in the past, and was the cause found by profiling?
:::

## Exercises {.unnumbered}

**Exercise 5.1 (M): Benchmark three energy-window filters on 100 M singles.** *Goal:* implement a
branchy, a branchless and a SIMD filter, and prove that they compute the same result. Measure them
on 100 million singles with random and with sorted energies at 10%, 50% and 90% acceptance, and
explain every number. *Time:* 3 hours. Files:
`exercises/ch05/e1_energy_filters/`.

**Exercise 5.2 (M): Produce a flame graph of MiniDAQ under load and fix the top hotspot.** *Goal:*
the flame graph above shows the synthetic event source as the widest box. A copy of it,
`ex::EventSource`, is correct and slow (about 53 ns per single). Profile it with
`tools/flamegraph.sh`, find the three widest frames, and make it at least three times faster without
changing its statistics. *Time:* 2 to 3 hours. Files: `exercises/ch05/e2_hotspot/`.

**Exercise 5.3 (H): Add a CI job that fails if throughput regresses more than 5%.** *Goal:* a
regression gate that fails on a real 5% slowdown and passes on noise. It needs the exact one-sided
Mann-Whitney test, the comparison of medians, and a CI job that runs it on a dedicated runner.
*Time:* 3 to 4 hours. Files:
`exercises/ch05/e3_perf_gate/`.

**Exercise 5.4 (M, extra): An energy spectrum, fast.** *Goal:* fill a 2,048-bin spectrum from energy
codes, simply and with four sub-histograms, and measure uniform codes, a photopeak and a constant
code. *Time:* 90 minutes. Files:
`exercises/ch05/e4_energy_spectrum/`.

**Exercise 5.5 (E, extra): Prove a speedup is real.** *Goal:* a percentile-bootstrap confidence
interval for the ratio of medians of two sets of benchmark runs. *Time:* 60 minutes. Files:
`exercises/ch05/e5_speedup_ci/`.

## MiniDAQ milestone: a benchmark suite and a performance budget {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ has an energy filter with scalar and SIMD kernels chosen at run time, and a sort
stage that inlines its comparison. It has benchmarks for every hot stage, a profiling preset and
flame-graph script, a performance budget, and a regression gate with a baseline. **Start:** tag
`ch04`. **End:**
tag `ch05`.
:::

1. Add `minidaq/include/minidaq/processing/energy_filter.hpp` and
   `minidaq/src/processing/energy_filter.cpp` (four kernels, `kernel_available`, `simd_kernel`,
   `best_kernel`, `filter_energy`), and the unit test `test_energy_filter.cpp`, which compares all
   kernels on edge cases and random data.
2. Add `TimeOrder` to `acquisition_pipeline.hpp` and use it in the sort stage; add the benchmarks
   `bm_energy_filter.cpp` and `bm_sort.cpp`.
3. Add the `profile` configure, build and test presets
   (`-O2 -g -fno-omit-frame-pointer -mno-omit-leaf-frame-pointer`) and `tools/flamegraph.sh`.
4. Add `tools/perf_suite.sh`, `tools/perf_gate.py`, `.github/workflows/perf.yml` and a baseline
   for your machine under `benchmarks/baseline/`.
5. Write `docs/performance-budget.md` from your own measurements, with the machine described.
6. Keep flame graphs before and after the sort fix with the raw benchmark JSON under
   `measurements/ch05/`.

**Definition of done.** `ci/run_all.sh` is green on all four presets. `bm_pipeline` at batch 4,096
is at least twice as fast as at tag `ch04` on your machine. `tools/perf_suite.sh` followed by
`tools/perf_gate.py` against your baseline passes, and fails when you put the function-pointer
comparator back. Every row of the budget table names a benchmark. Tag `ch05`.

## Summary {.unnumbered}

- A benchmark is an experiment. Keep results alive, feed fresh inputs with real statistics, pin,
  interleave, repeat, and report the median and the CV.
- Profile before you optimize. An uninlined comparator was 11.7% of the time, and a function object
  made the pipeline 2.5 times faster.
- Compiler flags are inputs to measure, not settings to copy. Fix the source when you can.
- Branchless code was 4.7 times faster than branchy at 50%, and data-independent. SIMD did not
  help a memory-bound filter on AoS data.
- A per-stage budget backed by benchmarks makes a throughput requirement testable. A gate with a
  5% threshold and a significance test keeps it, if it runs.

## Further reading {.unnumbered}

- Denis Bakhvalov, *Performance Analysis and Tuning on Modern CPUs*, second edition, 2024, free
  online at <https://github.com/dendibakh/perf-book>. The practical reference for this chapter:
  measurement, `perf`, top-down analysis, and CPU-specific tuning.
- Agner Fog, *Software optimization resources*, <https://www.agner.org/optimize/>, in particular
  *Optimizing software in C++* and *The microarchitecture of Intel, AMD and VIA CPUs* (branch
  prediction and misprediction penalties per core).
- Brendan Gregg, "Flame Graphs", <https://www.brendangregg.com/flamegraphs.html>, and the
  FlameGraph scripts, <https://github.com/brendangregg/FlameGraph>; and *Systems Performance*,
  second edition, Addison-Wesley, 2020.
- Google Benchmark user guide, <https://github.com/google/benchmark/blob/main/docs/user_guide.md>.
