# Profiling and performance engineering {#ch05}

::: box-why
In a product team, *optimize* means a change that improves a measured number, by an amount you
can state with confidence, on the product's machine, without breaking anything else. "Speed up
the sorter" with no numbers is an opinion. "The sort stage went from 37 to 130 M singles/s on the
reference PC (10 repetitions each, 95% interval for the speedup 3.4x to 3.6x), flame graphs
attached, regression gate green" is engineering. This chapter teaches the second kind.
:::

**A day in the life.** Two prototypes of an energy window arrive. One colleague's AVX-512
intrinsics benchmark four times faster than the plain loop with an `if`; another's benchmark shows
the plain loop just as fast. The difference is one line: the second benchmark filters the same
4,096 singles a million times, so the branch predictor has learned which pass. With fresh data, a
three-line branchless loop matches the intrinsics, and all are limited by memory. You ship the
branchless loop, and the review takes ten minutes because every claim has a number.

**Before you start.** Chapters 2 to 4: caches and data layout, the five-stage pipeline, and
real-time measurement. You need `perf` (package `linux-tools` on Ubuntu; on a kernel without a
matching package, the binary from any recent `linux-tools-<version>` directory works) and permission
to use it (root, or `kernel.perf_event_paranoid` at 1 or lower). Reading: about 3 hours. Exercises:
10 to 13 hours. Milestone: 2 hours.

All numbers come from the book's machine of Chapter 4: a 4-vCPU Intel Xeon at 2.30 GHz in a
Firecracker VM, with AVX2 and AVX-512 (F, BW, VL), Linux 6.18, GCC 13.3 at `-O2` unless stated,
Google Benchmark 1.9.1, single-threaded benchmarks pinned to CPU 2 with `taskset`, 5
repetitions, median reported. The hypervisor hides the hardware performance counters, so the
chapter also shows what you can learn without them. Repeat every number on the acquisition PC.

## Benchmark hygiene

### The intuition

A benchmark is an experiment, with a hypothesis, a control, noise and ways to be wrong. Most
wrong results measure something other than what you meant: code the compiler deleted, data always
in cache, a branch predictor that memorized the input, a CPU that changed frequency, a single
quiet run. Ask every time: "what would the hardware have to be doing for this number to be
true?"

### Anatomy of a Google Benchmark

Google Benchmark runs your loop body until the time per iteration is stable and reports time
and any counters you set. The energy filter benchmark used throughout this chapter:

```{.cpp include="benchmarks/bm_energy_filter.cpp" snippet="loop"}
```

Four details each prevent a specific mistake:

- **`benchmark::DoNotOptimize(kept)`** forces the compiler to compute `kept`. Without `DoNotOptimize`, it
  may delete the call; the symptom is "0.3 ns per iteration" whatever the input size.
- **`benchmark::ClobberMemory()`** is a compiler barrier that makes the writes to `out` happen.
- **A different batch in every iteration**, from a pool of 64 batches of 4,096 singles (4 MiB).
  The next section shows why this is the most important line.
- **`SetItemsProcessed`** reports items per second, the unit of the pipeline's requirements.

Run benchmarks from a release build, pinned, with repetitions:

```text
taskset -c 2 build/release/benchmarks/bm_energy_filter \
    --benchmark_filter='BM_EnergyFilter/./50/0/4096' --benchmark_repetitions=5
```

With repetitions, Google Benchmark also prints the coefficient of variation (CV). Read it first.
Below 2% is a quiet benchmark on this machine. Above 5%, a 5% difference between versions means
nothing.

### The trap of the repeated input

The energy filter keeps the singles whose energy lies in a window, such as 400 to 650 keV around
the 511 keV photopeak. The obvious implementation has a branch:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="branchy"}
```

The benchmark with the same batch every iteration and with a different one, for energies
uniform over 0 to 1,000 keV and a window that passes 50%:

| Input, 4,096 singles per iteration | M singles/s, branchy |
|---|---|
| The same batch every iteration | 1,028 |
| A different batch every iteration (64 in turn) | 193 |

A factor of 5.3, from one line of benchmark code. The predictor learns the same 4,096 singles
repeated a million times, so the branchy loop almost never mispredicts. The fast number measures
the predictor's memory, not the filter. The same trap exists for caches, the allocator and lookup
tables. The rule: **the benchmark's input must have the statistics and the cache state of the
real input**. Pool many batches and cycle through them, or generate inputs outside the timed
region.

### Frequency, pinning and other noise

A core's frequency is not constant: turbo speeds it up when few cores are busy, heat and idle
slow it down. Google Benchmark warns ("CPU scaling is enabled") unless the governor is
`performance`. On a dedicated benchmark machine:

- **Fix the frequency**: `cpupower frequency-set -g performance`, and disable turbo (on Intel with `intel_pstate`,
  write 1 to `/sys/devices/system/cpu/intel_pstate/no_turbo`). For comparisons you want
  reproducible, not fast.
- **Pin** with `taskset -c 2`, on a core that takes no interrupts and whose SMT sibling is idle
  (Chapter 4).
- **Repeat**: 5 repetitions for a quick look, 10 or more for a decision. Report the median:
  interruptions only ever add time.
- **Interleave** two builds' runs (A, B, A, B), so slow drift affects both alike. Within one
  binary, `--benchmark_enable_random_interleaving=true` does the same.

In a VM, the hypervisor controls frequency and shares the core. Compensate with more repetitions
and relative measurements: compare two versions in one session, never today's number with last
week's.

### Other ways to measure the wrong thing

- **`PauseTiming` around small bodies.** Pausing reads clocks and costs far more than a few
  nanoseconds. It is fine around sorts of tens of microseconds; for a body of a few nanoseconds,
  move the preparation out of the loop.
- **Measuring the debug build.** "Library was built as DEBUG" refers to the benchmark library,
  and your code may be the same.
- **Benchmarking a different machine.** An AVX-512 kernel measured on a laptop without AVX-512
  measures the fallback.
- **Ignoring the share.** Make 2% of the workload 10 times faster and you save 1.8%. Profile the
  real program first.

::: box-mistakes
- **Comparing numbers from different sessions or machines.** Interleave A and B on one
  machine, in one session.
- **Reporting a number without the CV.** A difference smaller than the noise is not a result.
:::

## Finding where the time goes: perf and flame graphs

### The intuition

A benchmark answers "how fast is this piece?" A profiler answers "which piece matters?" A
sampling profiler interrupts the program, say 999 times per second, and records each thread's
call stack. A function in 12% of the samples used about 12% of the CPU time. Sampling is cheap
and statistical: with 10,000 samples, 12% is known to about one point, and 0.1% is noise.

### perf stat: counting

`perf stat` counts events. On bare metal the interesting ones come from the CPU's performance
monitoring unit (PMU): cycles, instructions (their ratio, IPC, is the first number to read),
branch misses and cache misses. The book's VM does not expose the PMU:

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

Software events still answer questions. One CPU fully used, three context switches in 1.2
seconds and one migration (`taskset` itself) say the benchmark ran undisturbed. Thousands of
context switches per second mean a stage is blocking rather than computing; migrations mean a
thread was not pinned. On the acquisition PC, ask for the hardware events:

```text
perf stat -e cycles,instructions,branches,branch-misses,cache-references,cache-misses -- cmd
perf stat --topdown -- cmd      # Intel: top-down breakdown, where supported
```

**Top-down analysis** (Yasin's method) sorts every pipeline slot into four buckets: *retiring*
(useful work), *bad speculation* (work thrown away after a branch misprediction), *front-end bound*
(waiting for instructions) and *back-end bound* (waiting for data or execution units). It tells
you which fix to try: removing branches will not help a back-end-bound loop. Bakhvalov's book
(Further reading) is the practical reference.

### perf record and perf report: sampling

```text
perf record -e cpu-clock -F 999 -g -- build/profile/minidaq/apps/minidaq_latency --rate 10e6 --seconds 8
perf report --no-children --sort symbol
```

- **`-e cpu-clock`** samples on a software timer, which works in a VM. On bare metal the default
  `cycles` event is better: it also sees time with interrupts disabled.
- **`-F 999`**: an odd rate avoids lockstep with the 1,000 Hz or 250 Hz timer tick.
- **`-g`** records call stacks. The `profile` preset compiles at `-O2 -g
  -fno-omit-frame-pointer -mno-omit-leaf-frame-pointer`, so `perf` follows frame pointers, cheap
  and reliable. The alternatives are `--call-graph dwarf` (no frame pointers needed, large files)
  and `--call-graph lbr` (Intel, bare metal only).
- **`perf report`** lists *self* time with `--no-children`, its inclusive time (with callees)
  without. `perf
  annotate <function>` shows samples per instruction.

Stacks through a library built without frame pointers may be cut short. Ubuntu 24.04 and Fedora
38 and later build their packages with frame pointers.

### A flame graph of MiniDAQ

A flame graph pictures all the stacks at once. Each box is a function, its width the fraction of
samples with it on the stack, and the boxes above it its callees. Look for wide *plateaus*: a box
with nothing on top spends time in its own code. In this book's figures the sort stage's path is
highlighted, and frames under 0.3% are left out. `tools/flamegraph.sh` records with `perf` and
renders with Brendan Gregg's FlameGraph scripts:

```text
tools/flamegraph.sh before.svg build/profile/minidaq/apps/minidaq_latency --rate 10e6 --seconds 8
```

```{.figure #fig-ch05-flame-before src="book/figures/plots/ch05/flame_before.py" caption="MiniDAQ at 10 M singles/s with the default profile, before the fix (cpu-clock, 999 Hz, 8 seconds, all threads). The source thread and its synthetic generator take about half of all samples; the widest box in the product's own code is `time_order` under the sort stage. The interactive SVG is in `measurements/ch05/flame/`." alt="A flame graph, the share of samples from 0 to 100 percent across, stacks growing upward. The bottom row splits by thread: decode, pair, sort, the source with about half of all samples, and write. Inside the source, the synthetic generator's random number functions are wide. Under the sort thread, a highlighted tower of std::sort and introsort frames ends in time_order, the widest box in the product's own code." width="100%" inputs="measurements/ch05/flame book/figures/plots/ch05/flamelib.py"}
```

Reading Figure [](#fig-ch05-flame-before) from the bottom, the samples divide by thread:

- **The source thread, 52%.** Most of it is the *synthetic* data generator (27%): random
  distributions and the Mersenne Twister. It is test infrastructure, but it competes for the same
  cores. Exercise 5.2 fixes it.
- **The sort stage, 18% inclusive**, of which **`time_order` alone is 11.7% self time**: more
  than the sorting algorithm around it. Comparing two 64-bit integers should be a few inlined
  instructions; this one was a call, millions of times.
- **Kernel entries and `[vdso]`.** `[vdso]` (12.8% self) is the source reading the clock to pace
  its output: a simulator cost again. `finish_task_switch` (14.5% self) is the kernel switching
  threads as the stages block and wake on their channels. That belongs to the synchronization
  design (Chapter 3), not to a hotspot.

### The fix: let the compiler inline the comparison

The sort stage called `std::sort(v.begin(), v.end(), time_order)`. A function passed by name is
a function pointer, `bool (*)(const Single&, const Single&)`, so the comparison is an indirect
call unless the optimizer propagates the constant pointer. GCC 13 at `-O2` does not. A lambda or
a function object has its *own type*, so the call is direct and inlinable:

```{.cpp include="minidaq/include/minidaq/pipeline/acquisition_pipeline.hpp" snippet="order"}
```

`bm_sort` sorts batches as the decoder produces them, almost in time order, three ways:

| Comparator (4,096 singles, decoded order) | M singles/s |
|---|---|
| `time_order` (function pointer) | 37.9 |
| Lambda calling `time_order` | 136.5 |
| `TimeOrder{}` (function object) | 117.3 |

Inlined, the comparator is 3.1 to 3.6 times faster. The lambda and the function object trade
places across builds. On shuffled input the gap almost closes (14.3, 18.7 and 19.1 M singles/s),
because mispredictions and data movement dominate; the benchmark uses almost-sorted input because
that is what the decoder delivers.

The pipeline benchmark, before and after one changed line:

| Batch size | Before (median M words/s) | After (min / median / max) |
|---|---|---|
| 64 | (not limited by sort) | 45.7 / 46.7 / 48.5 |
| 512 | (not limited by sort) | 98.0 / 100.0 / 102.3 |
| 4,096 | 33.1 | 79.5 / 84.2 / 87.5 |

Batches of 4,096 are now 2.5 times faster, and the bottleneck moved: the flame graph after
(Figure [](#fig-ch05-flame-after)) shows the sort stage at 11.4% inclusive, and batches of 512 are
now fastest. Fix the top item, profile again, and the picture changes.

```{.figure #fig-ch05-flame-after src="book/figures/plots/ch05/flame_after.py" caption="The same run after the fix. `time_order` is gone as a separate frame (inlined); the sort stage shrank from 18% to 11% of samples." alt="The same flame graph after the fix. The highlighted sort path under the sort thread is narrower, about 11 percent of the samples instead of 18, and time_order no longer appears as a frame of its own because the comparison is inlined. The source thread is now the widest part." width="100%" inputs="measurements/ch05/flame book/figures/plots/ch05/flamelib.py"}
```

### VTune and uProf

`perf` is scriptable, so it is the tool for CI and remote machines. Intel VTune and AMD uProf,
free graphical profilers, add a guided top-down analysis, memory-access analysis by source line
and data structure, and a timeline of lock waits. Both need hardware counters, so in a VM they
show no more than `perf`. Use the one that matches the acquisition PC's CPU.

::: box-mistakes
- **Profiling a debug build.** Profile the optimized build, with frame pointers and debug
  information added.
- **Too few samples.** 0.5% between two profiles of 2,000 samples is noise.
- **Fixing the test harness and calling it the product.** Know which boxes are yours.
:::

## The compiler as a tool

### The intuition

The compiler's options are measurable inputs. `-O2`, this book's release default, does nearly
every optimization that does not trade size for speed; since GCC 12 it also vectorizes loops whose
gain is certain. `-O3` adds aggressive inlining, loop unrolling and vectorization. `-march=<cpu>`
allows every instruction that CPU has. Link-time optimization (LTO) optimizes across translation
units. Profile-guided optimization (PGO) compiles twice: instrumented, then with the branch and
call frequencies of a representative run. Each can slow a given loop; only measurement tells.

### Measured: five builds of the same code

`measurements/ch05/flags/run_flags.sh` builds the benchmarks five ways with GCC 13.3 and runs
each build twice, interleaved, 5 repetitions per run. Each cell is the median of the 10 runs: M
items/s for `-O2`, a ratio to `-O2` for the others.

| Benchmark | `-O2`, M items/s | `-O3` | `-march=native` | LTO | PGO |
|----------------------------|----------|------|--------------|------|------|
| Decode, 64 Ki words | 330 | 1.32x | 1.50x | 1.52x | 1.41x |
| Energy filter, branchy, 50% | 190 | 0.99x | 0.97x | 0.98x | 1.03x |
| Energy filter, branchless, 50% | 901 | 1.00x | 1.02x | 0.98x | 0.98x |
| Sort, function pointer, 4,096 | 38.8 | **3.28x** | 0.98x | **3.07x** | **3.19x** |
| Sort, lambda, 4,096 | 136 | 0.99x | 0.77x | 0.77x | 0.88x |
| Pipeline, batch 4,096 | 86.4 | 0.92x | 1.03x | 1.04x | 1.07x |

The two rounds agreed within 3% for most cells and within 10% for all; the full table with both
rounds is `measurements/ch05/flags/summary.md`.

What the table says:

- **There is no best setting.** `-O3` made the decoder 32% faster and the pipeline 8% slower.
  `-march=native` and LTO made the lambda sort 23% slower, in both rounds.
- **The function-pointer sort is the instructive row.** `-O3`, LTO and PGO all made it about 3.2
  times faster: each found a way to inline the comparator, probably by constant propagation (`-O3`,
  LTO) and indirect-call promotion (PGO). `-fopt-info-ipa` and `-fopt-info-inline` show what GCC
  did. The source fix gets the same result at `-O2` without depending on heuristics.
- **Unexplained gains are not gains yet.** Every option made the decoder 1.3 to 1.5 times faster,
  and nothing in its single translation unit explains it. Without hardware counters, alignment
  or unrolling is a hypothesis. A gain you cannot explain may vanish with the next change.
- **PGO's training matters.** This build trained on the benchmarks it was measured on, the best
  case. On the real program, train on a recorded acquisition.

MiniDAQ stays at `-O2` without `-march`. Flags are an input to measure again on the acquisition
PC's CPU, not a conclusion to copy. Figure [](#fig-ch05-flags) shows the ratios as a map.

```{.figure #fig-ch05-flags src="book/figures/plots/ch05/flags.py" caption="Five builds of the same code, as speed ratios to -O2 (medians of ten interleaved runs). Every option speeds something up and slows something else down." alt="A grid of speed ratios, rows decode, filter branchy, filter branchless, sort with a function pointer, sort with a lambda and the pipeline, columns -O3, -march=native, LTO and PGO. The function-pointer sort is 3.28, 0.98, 3.07 and 3.19 times faster. Decode is 1.32 to 1.52 times faster with every option. The lambda sort is slower with native, LTO and PGO, 0.77 to 0.88. The filters are all within 3 percent of 1, and the pipeline from 0.92 to 1.07." width="70%" inputs="measurements/ch05/flags/summary.md"}
```

### Reading the assembly

When a measurement surprises you, read what the compiler produced:

- **Compiler Explorer** (<https://godbolt.org>) colors the assembly by source line for any
  compiler and flags. It is the fastest way to answer "does this inline?" and to share the answer
  in a review.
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

GCC's `-fopt-info-vec-optimized` and `-fopt-info-vec-missed` report which loops it vectorized
and why not; Clang's `-Rpass=loop-vectorize`, `-Rpass-missed=loop-vectorize` and `-Rpass=inline`
do the same.

::: box-mistakes
- **`-march=native` in a shipped build.** It may crash with an illegal instruction on a CPU
  without the build machine's extensions. Target the acquisition PC's CPU, or build for a
  baseline and dispatch at run time.
- **A PGO profile that silently did not apply.** A missing profile is ignored; this chapter's
  first PGO measurement had that bug. Check `-Wmissing-profile`.
- **Changing flags without re-verifying.** Different flags are a different binary.
:::

## Branches, branchless code and SIMD

### Branch prediction

A core runs far ahead, so it guesses every branch from its history. A right guess costs almost
nothing; a wrong one throws away the work and costs roughly 15 to 20 cycles on recent x86 cores
(Agner Fog gives each CPU's figure). On random data, a branch is wrong about as often as its less
likely outcome. With uniform energies, the window sets the expected mispredictions per single:

| Window (keV) | Pass | P(e ≥ lo) | Mispredictions per single (expected) | Branchy, M singles/s | ns per single |
|------------|------|------|--------------|------------|--------|
| 450 to 550 | 10% | 0.55 | about 0.55 | 161 | 6.2 |
| 250 to 750 | 50% | 0.75 | about 0.50 | 193 | 5.2 |
| 50 to 950 | 90% | 0.95 | about 0.10 | 535 | 1.9 |

(The first row is 0.45 + 0.55 × 0.18.) Between the 50% and 90% rows, 0.4 mispredictions per
single cost 3.3 ns: about 8 ns, or 19 cycles, per misprediction, as published. The 10% window is *slower*
than the 50% one although it copies fewer singles: time goes to the predictor's uncertainty. On
input sorted by energy, the branchy loop is fastest of all (1,121 M singles/s at 10%), but real
data is not sorted. Figure [](#fig-ch05-filters) compares all four kernels on random input.

```{.figure #fig-ch05-filters src="book/figures/plots/ch05/filters.py" caption="The energy filter kernels against the share of singles that pass, on random input (medians, batches of 4,096). The branchy kernel is fast only when the predictor can guess; the branchless and SIMD kernels do not care. The cross is the repeated-batch trap." alt="Million singles per second against the share inside the window, 10, 50 and 90 percent. Branchy: 161, 193 and 535. Branchless: 891, 915 and 940. AVX2 and AVX-512: about 835 at every share. A cross at 50 percent marks the branchy kernel on the same batch every iteration, 1,028, faster than every honest measurement." width="62%" inputs="measurements/ch05/bm_energy_filter.json"}
```

### Branchless code

The branchless version always copies the single and advances the output index only if it passed:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="branchless"}
```

`&`, not `&&`, makes both comparisons always run, so there is no branch to mispredict. It does
more work (every single is copied), and in exchange its speed is the same for any input:

| Kernel, M singles/s (4,096 per batch, 64 fresh batches) | 10% | 50% | 90% |
|------------------------------------|-------|-------|-------|
| branchy | 161 | 193 | 535 |
| branchless | 891 | 915 | 940 |
| AVX2 (2 singles per register) | 835 | 835 | 838 |
| AVX-512 (4 singles per register) | 839 | 836 | 839 |

The branchless loop is 4.7 times faster at 50%, and its speed does not depend on the data. For a
DAQ that is worth as much: a stage whose cost depends on the energy distribution has a latency
that depends on the patient. Branchless wins only when the branch is unpredictable and both paths
are cheap. Compilers choose it themselves in simple cases (a conditional move, `cmov`). Without counters, the dependence of speed on input statistics is the evidence.

### SIMD for the energy window

SIMD applies one operation to a whole register: 8 floats in a 256-bit AVX2 register, 16 in a
512-bit AVX-512 one. A filter is a *compaction*: each single's output position depends on how
many before it passed. Neither GCC 13 nor Clang 18 auto-vectorizes it ("couldn't vectorize loop"
in `-fopt-info-vec-missed`), so compaction is a case for intrinsics.

A 256-bit register holds two 16-byte singles, with energies in float lanes 3 and 7. One
comparison per bound gives a mask, `movemask` extracts the two energy bits, and if only the
second single passed, swapping the halves moves it to the front. The output index advances by the
number kept:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="avx2"}
```

The AVX-512 version handles four singles and packs selected lanes with `vpcompressq`:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="avx512"}
```

Both are compiled with `__attribute__((target(...)))`, so the rest of the program stays at the
baseline instruction set, and the library picks the kernel at run time:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="dispatch"}
```

The unit test requires identical output from all four kernels: every size from 0 to 37,
inclusive bounds, NaN and infinities, in-place use, a short output. `std::experimental::simd`
(libstdc++ since GCC 11) and C++26's `std::simd` (P1928) give portable SIMD types, excellent for
float arithmetic, but no portable compress operation.

### When SIMD does not help

The SIMD kernels are *not faster* than the branchless loop: 835 against 915 M singles/s. Four
reasons:

1. **The loop is limited by memory traffic.** A plain `memcpy` of the same batches costs 0.6 ns
   per single; the branchless filter takes 1.1 ns. Little arithmetic is left to speed up.
2. **The layout wastes lanes.** An array of structures (AoS) holds one energy per four floats.
   A count-only kernel runs at 0.90 ns per single scalar and 0.50 ns with AVX-512, and a structure
   of arrays (Chapter 2) would compare 16 energies per instruction.
3. **The work per element is too small** to pay for compaction's shuffles and masks.
4. **Wide registers can cost frequency.** On some Intel server CPUs, sustained AVX-512 lowers the
   core's clock; measure it on the acquisition PC's CPU.

On 1 Mi singles (16 MiB) every kernel slows down (branchless 765, AVX-512 733 M singles/s at
50%). On 100 M singles (Exercise 5.1), branchless and SIMD both run at about 340 M singles/s: the
memory stream sets the speed. So MiniDAQ's default, `FilterKernel::best`, is the branchless kernel
on every CPU, and the comment in `best_kernel()` says why. `FilterKernel::simd` stays for the day
the layout changes.

### Histogramming

The live energy spectrum is `++h[code]` for each single's 11-bit energy code. It has a trap that
Exercise 5.4 measures:

| Codes (1 Mi per call) | Simple, G codes/s | Four sub-histograms, G codes/s |
|---|---|---|
| Uniform over 2,048 bins | 2.10 | 2.26 |
| 511 keV photopeak, sigma 25 keV | 2.06 | 2.11 |
| One constant code | 0.41 | 1.24 |

When the next code hits the same bin, its load waits for the previous store, so a run of
identical codes becomes one long dependency chain. Four sub-histograms used in turn make four
independent chains:

```{.cpp include="exercises/ch05/e4_energy_spectrum/solution/spectrum.cpp" snippet="split"}
```

A real photopeak spreads over about 50 codes, so both run near 2 G codes/s, two hundred times the scanner's rate. The constant code
matters anyway: a stuck channel or a test pulser produces it, exactly when monitoring must not
fall behind.

::: box-mistakes
- **Compiling the whole program with `-mavx512f`** to use one kernel. Use the `target`
  attribute and a run-time check.
:::

## Performance budgets and regression gates

### A budget per stage

"Acquire at 10 M singles/s without loss" becomes testable when you divide it among the stages.
Each stage runs on its own core, so each has 100 ns per single. One needing 90 ns has no margin
for a firmware change that doubles the rate. `docs/performance-budget.md` lists each stage's
measured cost, its margin and the benchmark that proves it:

| Stage | Measured, ns per single | Margin at 10 M/s | Margin at 30 M/s | Benchmark |
|------------------------|------------------|----------|----------|------------------|
| Receive (source) | not yet measured | | | Chapters 9 and 23 |
| Decode | 3.0 | 33x | 11x | `bm_decode` |
| Energy window (branchless) | 1.1 | 90x | 30x | `bm_energy_filter` |
| Sort (batch of 4,096) | 7.4 to 8.5 | 12x | 4x | `bm_sort` |
| Pair | not measured separately | | | `bm_pipeline` only |
| Energy spectrum | 0.44 (0.81 for a constant code) | over 100x | over 40x | Exercise 5.4 |
| Whole pipeline (5 threads, 4 vCPUs) | 11.6 | 8.6x | 2.9x | `bm_pipeline` |

The 30 M singles/s column uses Chapter 2's high-activity estimate (assumption: confirm with
team). Two rows are honest gaps: the receive stage comes in Chapters 9 and 23, and the pair stage
shows only in the whole-pipeline row. That row binds, under 3x margin at the high rate. The
regression gate re-measures every row on every merge request, and a margin below two is a design
discussion. Figure [](#fig-ch05-budget) shows the margins on a log scale.

```{.figure #fig-ch05-budget src="book/figures/plots/ch05/budget.py" caption="The performance budget: measured nanoseconds per single for each stage, against the 100 ns that 10 M singles per second allow each stage and the 33 ns at 30 M. The whole pipeline is the binding row." alt="Horizontal bars on a log scale of nanoseconds per single: energy spectrum 0.44, energy window 1.1, decode 3, sort 7.4 to 8.5, whole pipeline 11.6. A dashed line at 100 ns marks the budget at 10 million singles per second, and a dotted line at 33 ns the budget at 30 million; the whole pipeline is the closest to it, under three times below." width="80%"}
```

### How do you prove a speedup is real?

"It got 8% faster" is a statement about two noisy distributions. To make it a fact:

1. **Run both versions on the same machine, interleaved, with enough repetitions** (10 or more).
2. **Compare medians, and give the effect as an interval**: "1.06 to 1.11 times faster (95%
   confidence)". Exercise 5.5 computes one with a bootstrap: resample each side's runs with
   replacement, recompute the ratio of medians thousands of times, and take the percentiles.
3. **Test whether the difference could be noise.** A rank test such as the Mann-Whitney U test
   assumes nothing about the distributions' shape, which suits benchmark times.
4. **Check that the speedup reaches the program.** Re-run the pipeline benchmark and the profile.
5. **Explain it**, or it may be an accident of alignment or frequency.

### The regression gate

Optimizations erode: a virtual call in the hot loop, a `std::function` for a template, a log
line per batch. Each costs a few percent. A CI regression gate catches the erosion at the merge
request that causes it. `tools/perf_suite.sh` runs a short, stable set of benchmarks, pinned, with
10 repetitions. `tools/perf_gate.py` compares the result with a committed baseline and fails if a
benchmark is more than 5% slower *and* the difference is significant at the 1% level:

```{.python include="tools/perf_gate.py" snippet="compare"}
```

The threshold alone fails at random on a noisy machine; the test alone flags real but irrelevant
differences of 0.5%. The test is exact, which is cheap for 5 to 20 repetitions:

```{.python include="tools/perf_gate.py" snippet="mannwhitney"}
```

The CI job, `.github/workflows/perf.yml`, runs only on a dedicated runner labelled `perf`, with
its own baseline (`benchmarks/baseline/<runner>.json`); shared cloud runners vary between jobs.
When an intentional change slows something, re-record the baseline in the same merge request.

A gate is a control only when it runs. MiniDAQ's did not, for twelve chapters: the repository has
no `perf` runner, so the workflow never started, and showed neither red nor green. Chapter 10 cut
throughput by more than half while the budget kept quoting 86 M words/s. The release checks of
0.3.0 ran the gate by hand, and it failed at once. That became a problem report with a corrective
action (MDQ-PR-014, Chapter 16), and `tools/release_checks.sh` has run the gate before every
release since. For a check that depends on infrastructure, look for its last run, not its
configuration. Figure [](#fig-ch05-gate) shows the gate's two conditions.

```{.figure #fig-ch05-gate src="book/figures/tikz/ch05/gate.tex" caption="The performance regression gate. A benchmark fails only when its median is more than 5% slower than the baseline and the difference is significant." alt="A flow: perf_suite.sh, pinned with 10 repetitions, and the baseline from the same runner feed a first question, more than 5 percent slower in medians? No leads to ok. Yes leads to a second question, significant by an exact Mann-Whitney test with p below 0.01? Yes leads to REGRESSION; no, it is noise, leads to ok. A note says a threshold alone fails at random and a test alone flags 0.5 percent that do not matter." width="95%"}
```

On the book's VM, a second run against the baseline gave ratios from 0.952 to 1.025 and passed;
the sort's 4.8% slowdown had p = 0.22, clearly noise. Then the sort stage got the function pointer
back, as at tag `ch04`:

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
`std::sort` with `TimeOrder{}` directly: a micro-benchmark protects the code it calls, not the
code the product calls.

::: box-mistakes
- **Too many gated benchmarks.** Gate the few that cover the budget table; run the rest by
  hand.
- **Silently updating the baseline.** It accepts a slowdown, so it belongs in the review, with
  a reason.
:::

::: box-regulated
- **Performance requirements are requirements.** Each stated throughput or latency needs a
  verification method with a pass criterion, an environment (the acquisition PC model and
  configuration) and a recorded result. The budget table and the gate are the evidence; keep
  their raw outputs with the release.
- **Optimizations are changes.** A faster algorithm, a SIMD kernel or a new flag changes the
  binary, so it goes through change control, code review and regression testing like a
  feature. Keep a SIMD kernel's equivalence test against the scalar reference in the suite
  permanently.
- **Compiler and flags are configuration items.** Record the compiler version, flags (LTO and
  PGO included) and the PGO training data. Treat a flag change like a dependency upgrade:
  justify it and re-run the verification.
- **Determinism versus speed.** `-ffast-math` reorders floating-point arithmetic, and a faster
  random generator changes a simulation's stream. Where processing affects image
  quantification, such a change needs an analysis of its effect on the output (Chapter 11), not
  only a benchmark.
:::

::: box-askteam
1. What throughput and latency requirements does the acquisition software have, in which
   document, and on which reference PC are they verified?
2. Is there a performance test suite or a dedicated benchmark machine today? Who looks at its
   results, and when did it last catch something?
3. Which compiler versions and flags are used for release builds? Is `-march` set, LTO or PGO
   used, and who decides changes to them?
4. Which CPU does the acquisition PC have (vendor, generation, AVX-512 or not), and can we run
   `perf` with hardware counters on a development unit?
5. Where has performance hurt in the past (dropped data, slow start-up, a slow viewer), and was
   the cause found by profiling?
:::

## Exercises {.unnumbered}

**Exercise 5.1 (M): Benchmark three energy-window filters on 100 M singles.** *Goal:* implement a
branchy, a branchless and a SIMD filter, prove that they compute the same result, measure them on
100 million singles with random and with sorted energies at 10%, 50% and 90% acceptance, and explain
every number. *Time:* 3 hours. The starter, the acceptance tests and the hints are in
`exercises/ch05/e1_energy_filters/`.

**Exercise 5.2 (M): Produce a flame graph of MiniDAQ under load and fix the top hotspot.** *Goal:*
the flame graph above shows the synthetic event source as the widest box. A copy of it,
`ex::EventSource`, is correct and slow (about 53 ns per single). Profile it with
`tools/flamegraph.sh`, find the three widest frames, and make it at least three times faster without
changing its statistics. *Time:* 2 to 3 hours. The starter, the acceptance tests and the hints are
in `exercises/ch05/e2_hotspot/`.

**Exercise 5.3 (H): Add a CI job that fails if throughput regresses more than 5%.** *Goal:* a
regression gate that fails on a real 5% slowdown and passes on noise: the exact one-sided
Mann-Whitney test, the comparison of medians, and a CI job that runs it on a dedicated runner.
*Time:* 3 to 4 hours. The starter, the acceptance tests and the hints are in
`exercises/ch05/e3_perf_gate/`.

**Exercise 5.4 (M, extra): An energy spectrum, fast.** *Goal:* fill a 2,048-bin spectrum from energy
codes, simply and with four sub-histograms, and measure uniform codes, a photopeak and a constant
code. *Time:* 90 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch05/e4_energy_spectrum/`.

**Exercise 5.5 (E, extra): Prove a speedup is real.** *Goal:* a percentile-bootstrap confidence
interval for the ratio of medians of two sets of benchmark runs. *Time:* 60 minutes. The starter,
the acceptance tests and the hints are in `exercises/ch05/e5_speedup_ci/`.

## MiniDAQ milestone: a benchmark suite and a performance budget {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ has an energy filter with scalar and SIMD kernels chosen at run time, a sort
stage that inlines its comparison, benchmarks for every hot stage, a profiling preset and a
flame-graph script, a performance budget table in the documentation, and a regression gate with
a baseline. **Start:** tag `ch04`. **End:** tag `ch05`.
:::

1. Add `minidaq/include/minidaq/processing/energy_filter.hpp` and
   `minidaq/src/processing/energy_filter.cpp` (four kernels, `kernel_available`, `simd_kernel`, `best_kernel`,
   `filter_energy`), and the unit test `test_energy_filter.cpp`, which compares all kernels on
   edge cases and random data.
2. Add `TimeOrder` to `acquisition_pipeline.hpp` and use it in the sort stage.
3. Add the benchmarks `bm_energy_filter.cpp` and `bm_sort.cpp`.
4. Add the `profile` configure, build and test presets (`-O2 -g -fno-omit-frame-pointer
   -mno-omit-leaf-frame-pointer`) and `tools/flamegraph.sh`.
5. Add `tools/perf_suite.sh`, `tools/perf_gate.py`, `.github/workflows/perf.yml` and a baseline
   for your machine under `benchmarks/baseline/`.
6. Write `docs/performance-budget.md` from your own measurements, with the machine described.
7. Record flame graphs before and after the sort fix and keep them with the raw benchmark JSON
   under `measurements/ch05/`.

**Definition of done.** `ci/run_all.sh` is green on all four presets. `bm_pipeline` at batch 4,096
is at least twice as fast as at tag `ch04` on your machine. `tools/perf_suite.sh` followed by
`tools/perf_gate.py` against your baseline passes, and fails when you put the function-pointer
comparator back. Every row of the budget table names a benchmark. Tag `ch05`.

## Summary {.unnumbered}

- A benchmark is an experiment: keep results alive, feed fresh inputs with real statistics, pin,
  interleave, repeat, and report the median and the CV.
- Profile before you optimize. An uninlined comparator was 11.7% of the time; a function object
  made the pipeline 2.5 times faster.
- Compiler flags are inputs to measure, not settings to copy. Fix the source when you can.
- Branchless code was 4.7 times faster than branchy at 50%, and data-independent. SIMD did not
  help a memory-bound filter on AoS data.
- A per-stage budget backed by benchmarks makes a throughput requirement testable; a gate with a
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
