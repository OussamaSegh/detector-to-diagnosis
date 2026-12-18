# Profiling and performance engineering {#ch05}

::: box-why
In a product team, *optimize* has a precise meaning: a change that improves a measured number, by
an amount you can state with confidence, on the product's machine, without breaking anything
else. A pull request titled "speed up the sorter" with no numbers is an opinion. One that says
"the sort stage went from 37 to 130 M singles/s on the reference PC (10 repetitions each, 95%
interval for the speedup 3.4x to 3.6x), flame graphs attached, regression gate green" is
engineering. This chapter teaches the second kind.
:::

**A day in the life.** It is your fourth month. Reconstruction wants an energy window applied on
the acquisition PC. Two prototypes arrive. One colleague's AVX-512 intrinsics benchmark four times
faster than the plain loop with an `if`; another colleague's benchmark shows the plain loop just
as fast. Both are right, and the difference is one line: the second benchmark filters the same
4,096 singles a million times, so the branch predictor has learned which pass. With fresh data,
the plain loop is four times slower, but a three-line branchless loop matches the intrinsics, and
all are limited by memory. You ship the branchless loop and gate both. The review takes ten
minutes, because every claim has a number.

**Before you start.** Chapters 2 to 4: caches and data layout, the five-stage pipeline, and
real-time measurement. You need `perf` (package `linux-tools` on Ubuntu; on a kernel without a
matching package, the binary from any recent `linux-tools-<version>` directory works) and permission
to use it (root, or `kernel.perf_event_paranoid` at 1 or lower). Reading: about 3 hours. Exercises:
10 to 13 hours. Milestone: 2 hours.

All numbers come from the book's machine of Chapter 4: a 4-vCPU Intel Xeon at 2.30 GHz in a
Firecracker VM, with AVX2 and AVX-512 (F, BW, VL), Linux 6.18, GCC 13.3 at `-O2` unless stated,
Google Benchmark 1.9.1, single-threaded benchmarks pinned to CPU 2 with `taskset`, 5
repetitions, median reported. The hypervisor hides the hardware performance counters, which this
chapter turns into a lesson: what you can and cannot learn without them. Repeat every number on
the acquisition PC.

## Benchmark hygiene

### The intuition

A benchmark is an experiment, with a hypothesis ("the branchless filter is faster"), a treatment,
a control, noise and ways to be wrong. Most wrong results are not bad luck. They measure something
other than what you meant: code the compiler deleted, data always in cache, a branch predictor
that memorized the input, a CPU that changed frequency mid-run, a single quiet run. The cure is a
short checklist applied every time, and the habit of asking "what would the hardware have to be
doing for this number to be true?"

### Anatomy of a Google Benchmark

Google Benchmark runs your loop body until the time per iteration is stable, repeats the whole
measurement on request, and reports time and any counters you set. Here is the loop of the energy
filter benchmark used throughout this chapter:

```{.cpp include="benchmarks/bm_energy_filter.cpp" snippet="loop"}
```

Four details each prevent a specific mistake:

- **`benchmark::DoNotOptimize(kept)`** tells the compiler `kept` is used in a way it cannot see,
  so it must compute it. Otherwise an optimizer may delete the whole call; the symptom is "0.3 ns
  per iteration" whatever the input size.
- **`benchmark::ClobberMemory()`** is a compiler barrier: it forces pending writes, so the writes
  to `out` really happen. It costs no instructions.
- **A different batch in every iteration.** The pool holds 64 batches of 4,096 singles (4 MiB),
  and the loop walks through them. The next section shows why this is the most important line.
- **`SetItemsProcessed`** (after the loop) reports items per second, the unit of the pipeline's
  requirements. Prefer the requirement's unit to a time the reader must convert.

Run benchmarks from a release build, pinned, with repetitions:

```text
taskset -c 2 build/release/benchmarks/bm_energy_filter \
    --benchmark_filter='BM_EnergyFilter/./50/0/4096' --benchmark_repetitions=5
```

With repetitions, Google Benchmark prints each run, then the mean, median, standard deviation and
coefficient of variation (CV). Read the CV first. Below 2% is a quiet benchmark on this machine.
Above 5%, the benchmark or the machine is noisy, and a 5% difference between versions means
nothing until you know which.

### The trap of the repeated input

The energy filter keeps the singles whose energy lies in a window, such as 400 to 650 keV around
the 511 keV photopeak. The obvious implementation has a branch:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="branchy"}
```

Here is what the benchmark reports with the same batch every iteration and with a different one,
for energies uniform over 0 to 1,000 keV and a window that passes 50%:

| Input, 4,096 singles per iteration | M singles/s, branchy |
|---|---|
| The same batch every iteration | 1,028 |
| A different batch every iteration (64 in turn) | 193 |

A factor of 5.3, from one line of benchmark code. A modern branch predictor learns patterns over
thousands of branches, and the same 4,096 singles a million times is such a pattern, so the
branchy loop almost never mispredicts. Real data never repeats. The fast number measures the
predictor's memory, not the filter.

The same trap exists for caches (a 64 KiB input that stays in L1, while in the pipeline each
batch comes from another core's cache or from memory), for the allocator, and for anything with a
lookup table. The rule: **the benchmark's input must have the statistics and the cache state of
the real input**. For a stream, that means fresh data at the real arrival rate: pool many batches
and cycle through them, or generate inputs outside the timed region.

### Frequency, pinning and other noise

A core's frequency is not constant. On bare metal the CPU speeds up when few cores are busy
(turbo) and slows down when hot or idle, and the OS governor decides how fast it reacts. A
benchmark starting on an idle core may spend its first milliseconds slow. Google Benchmark warns
("CPU scaling is enabled, the benchmark real time measurements may be noisy") unless the governor
is `performance`. On a dedicated benchmark machine:

- **Fix the frequency**: set the governor to `performance` (`cpupower frequency-set -g
  performance`) and disable turbo (on Intel with `intel_pstate`, write 1 to
  `/sys/devices/system/cpu/intel_pstate/no_turbo`). Turbo is faster and less reproducible; for
  comparisons, you want reproducible.
- **Pin**: `taskset -c 2` keeps the benchmark on one core, with its cache contents. Choose a core
  that takes no interrupts (Chapter 4).
- **Disable SMT** or keep the sibling hyperthread idle: it shares the core's units and caches.
- **Repeat**: at least 5 repetitions for a quick look, 10 or more for a decision, and report the
  median. Interruptions only ever add time, so the median is more robust than the mean.
- **Interleave**: alternate two builds' runs (A, B, A, B), so slow drift (temperature, a
  background job) affects both alike. Within one binary,
  `--benchmark_enable_random_interleaving=true` does the same.

In a VM, the hypervisor controls frequency, may share the physical core with other tenants, and
pauses the VM now and then. You cannot fix that, so compensate: more repetitions, and relative
measurements. Compare two versions on the same VM in one session, never today's number with last
week's.

### Other ways to measure the wrong thing

- **`PauseTiming` around small bodies.** Pausing and resuming reads clocks and costs far more than
  a few nanoseconds; Google Benchmark's documentation calls the pair heavyweight. This chapter's
  sort benchmark uses it to exclude copying a batch, which is fine for sorts of tens of
  microseconds. For a body of a few nanoseconds, move the preparation out of the loop.
- **Measuring the debug build**, or a release build with assertions. Check the configuration line
  Google Benchmark prints: "Library was built as DEBUG" means the benchmark library, and your code
  may be the same.
- **Benchmarking a different machine from the target.** An AVX-512 kernel measured on a laptop
  without AVX-512 measures the fallback.
- **Ignoring the setup.** Make a benchmark that is 2% of the workload 10 times faster and you save
  1.8%. Profile the real program first (next section) to see which benchmarks are worth writing.

::: box-mistakes
- **No `DoNotOptimize` on the result.** The time then does not depend on the input size.
- **The same input every iteration.** Use many inputs with the real statistics.
- **One run.** Five repetitions with the CV is the minimum.
- **Comparing numbers from different sessions or machines.** Interleave A and B on one
  machine, in one session.
:::

## Finding where the time goes: perf and flame graphs

### The intuition

A benchmark answers "how fast is this piece?" A profiler answers the prior question: "which piece
matters?" A sampling profiler interrupts the program at a fixed rate, say 999 times per second, and
records where each thread was, with its chain of calls. A function in 12% of the samples used
about 12% of the CPU time. Sampling is cheap, works on the unmodified optimized program, and is
statistical: with 10,000 samples, a function at 12% is known to about one percentage point, and
one at 0.1% is noise.

### perf stat: counting

`perf stat` runs a command and counts events. On bare metal the interesting ones come from the
CPU's performance monitoring unit (PMU): cycles, instructions (their ratio, instructions per
cycle or IPC, is the first number to read), branch misses, cache misses per level, and many
model-specific events. The book's VM does not expose the PMU:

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

Software events (task clock, context switches, CPU migrations, page faults) still work and already
answer questions. Here, one CPU fully used, three context switches in 1.2 seconds and one
migration (`taskset` moving itself to CPU 2 before starting) say the benchmark ran undisturbed.
Thousands of context switches per second mean a stage is blocking rather than computing (Chapter
3's channels); migrations mean a thread was not pinned. On the acquisition PC, which is not a VM,
ask for the hardware events explicitly:

```text
perf stat -e cycles,instructions,branches,branch-misses,cache-references,cache-misses -- cmd
perf stat --topdown -- cmd      # Intel: top-down breakdown, where supported
```

**Top-down analysis** (Yasin's method, used by Intel VTune and `perf stat --topdown`) sorts every
pipeline slot into four buckets. *Retiring* is useful work; *bad speculation* is work thrown away
after a branch misprediction; *front-end bound* means waiting for instructions; *back-end bound* means
waiting for data or execution units. It tells you which kind of fix to try: removing branches
will not help a back-end-bound loop, and better data layout will not help one that is 40% bad
speculation. Bakhvalov's book (Further reading) is the practical reference.

### perf record and perf report: sampling

```text
perf record -e cpu-clock -F 999 -g -- build/profile/minidaq/apps/minidaq_latency --rate 10e6 --seconds 8
perf report --no-children --sort symbol
```

- **`-e cpu-clock`** samples on a software timer. On bare metal the default `cycles` event is
  better: it comes from the PMU and also sees time with interrupts disabled. In a VM without a
  PMU, `cpu-clock` is what works.
- **`-F 999`** samples 999 times per second per CPU. An odd rate avoids lockstep with the 1,000
  Hz or 250 Hz timer tick.
- **`-g`** records call stacks, which needs a way to walk the stack. The `profile` preset in
  `CMakePresets.json` compiles at `-O2 -g -fno-omit-frame-pointer -mno-omit-leaf-frame-pointer`,
  so `perf` follows frame pointers: cheap and reliable, for about one register. The alternatives
  are `--call-graph dwarf`, which copies a piece of stack per sample and unwinds it later from
  debug information (no frame pointers needed, but large files and higher overhead), and
  `--call-graph lbr`, Intel's last branch record (accurate, bare metal only).
- **`perf report`** lists functions by sample count: each function's *self* time with
  `--no-children`, its *inclusive* time (itself plus callees) without. `perf annotate <function>`
  shows samples per instruction, which finds the one load or branch that costs the time.

Standard libraries are usually built without frame pointers, so stacks through `libstdc++` may be
cut short; the flame graphs below show such frames with the library as parent. Ubuntu 24.04 and
Fedora 38 and later build their packages with frame pointers; on another distribution, check its
compiler flags.

### A flame graph of MiniDAQ

A report is a list; a flame graph pictures all the stacks at once. Each box is a function, its
width the fraction of samples with it on the stack, and the boxes above it its callees. Colors
usually mean nothing; in this book's figures the sort stage's path is highlighted, and frames
under 0.3% of the samples are left out. Look for wide boxes, and for wide *plateaus*: a box with
nothing on top spends time in its own code. The script `tools/flamegraph.sh` records with `perf`
and renders with Brendan Gregg's FlameGraph scripts (pinned to a commit):

```text
tools/flamegraph.sh before.svg build/profile/minidaq/apps/minidaq_latency --rate 10e6 --seconds 8
```

```{.figure #fig-ch05-flame-before src="book/figures/plots/ch05/flame_before.py" caption="MiniDAQ at 10 M singles/s with the default profile, before the fix (cpu-clock, 999 Hz, 8 seconds, all threads). The source thread and its synthetic generator take about half of all samples; the widest box in the product's own code is `time_order` under the sort stage. The interactive SVG is in `measurements/ch05/flame/`." alt="A flame graph, the share of samples from 0 to 100 percent across, stacks growing upward. The bottom row splits by thread: decode, pair, sort, the source with about half of all samples, and write. Inside the source, the synthetic generator's random number functions are wide. Under the sort thread, a highlighted tower of std::sort and introsort frames ends in time_order, the widest box in the product's own code." width="100%" inputs="measurements/ch05/flame book/figures/plots/ch05/flamelib.py"}
```

Reading Figure [](#fig-ch05-flame-before) from the bottom, the samples divide by thread:

- **The source thread, 52%.** Most of it is the *synthetic* data generator (27%): the standard
  library's normal and exponential distributions and the Mersenne Twister. The generator is test
  infrastructure, not product code, but it competes for the same cores. Exercise 5.2 profiles and
  fixes it.
- **The sort stage, 18% inclusive**, of which **`time_order` alone is 11.7% self time**: more
  than the sorting algorithm around it. Comparing two 64-bit integers should be a few inlined
  instructions. A *function* wide in its own right was called, not inlined, millions of times.
- **Kernel entries and `[vdso]`.** `[vdso]` (12.8% self) is almost all the source thread reading
  the clock (`clock_gettime`, in user space through the vDSO) to pace its output at 10 M
  singles/s: a simulator cost again. `finish_task_switch` (14.5% self) is the kernel switching
  threads, spread over decode, sort, pair and write as they block and wake on their channels. On
  four vCPUs that overhead is real, but it belongs to the pipeline's synchronization design
  (Chapter 3), not to a hotspot fixed by a code change.

### The fix: let the compiler inline the comparison

The sort stage called `std::sort(v.begin(), v.end(), time_order)`. Passing a function *by name*
passes a function pointer, so the comparator type is `bool (*)(const Single&, const Single&)`.
That instantiation is shared by every function with that signature, so the comparison is an
indirect call, unless the optimizer propagates the constant pointer into the sort and inlines it.
GCC 13 at `-O2` does not. A lambda or a function object has its *own type*, so the algorithm is
instantiated for it and the call is direct and inlinable:

```{.cpp include="minidaq/include/minidaq/pipeline/acquisition_pipeline.hpp" snippet="order"}
```

The benchmark `bm_sort` sorts the same batches three ways (batches as the decoder produces them,
almost in time order, 4,096 singles):

| Comparator (4,096 singles, decoded order) | M singles/s |
|---|---|
| `time_order` (function pointer) | 37.9 |
| Lambda calling `time_order` | 136.5 |
| `TimeOrder{}` (function object) | 117.3 |

Inlined, the comparator is 3.1 to 3.6 times faster. The lambda and the function object do not
really differ: both are inlined, and across builds they trade places (the flag experiment below
shows the lambda varying by more than 20% between builds). On shuffled input the gap almost
closes (14.3, 18.7 and 19.1 M singles/s), because mispredicted branches and data movement
dominate. The benchmark uses almost-sorted input because that is what the decoder delivers: the
benchmark's input has the statistics of the real input.

The pipeline benchmark, before and after one changed line:

| Batch size | Before (median M words/s) | After (min / median / max) |
|---|---|---|
| 64 | (not limited by sort) | 45.7 / 46.7 / 48.5 |
| 512 | (not limited by sort) | 98.0 / 100.0 / 102.3 |
| 4,096 | 33.1 | 79.5 / 84.2 / 87.5 |

In Chapter 3, batches of 4,096 were slowest because the sort was the bottleneck. With the
comparison inlined they are 2.5 times faster, and the bottleneck moved: the flame graph after
(Figure [](#fig-ch05-flame-after)) shows the sort stage at 11.4% inclusive, and batches of 512 are
now fastest. This is the normal course of optimization: fix the top item, profile again, and the
picture changes.

```{.figure #fig-ch05-flame-after src="book/figures/plots/ch05/flame_after.py" caption="The same run after the fix. `time_order` is gone as a separate frame (inlined); the sort stage shrank from 18% to 11% of samples." alt="The same flame graph after the fix. The highlighted sort path under the sort thread is narrower, about 11 percent of the samples instead of 18, and time_order no longer appears as a frame of its own because the comparison is inlined. The source thread is now the widest part." width="100%" inputs="measurements/ch05/flame book/figures/plots/ch05/flamelib.py"}
```

### VTune and uProf

`perf` is always there and scriptable, so it is the tool for CI and remote machines. Intel VTune
Profiler and AMD uProf are free graphical profilers from the CPU vendors. They add three things:
a guided top-down analysis with the vendor's own event definitions; memory-access analysis that
attributes cache misses and bandwidth to source lines and data structures; and threading analysis
that shows waits on locks and condition variables on a timeline. Both need hardware counters, so
on a VM like the book's they show no more than `perf`. Use VTune on Intel and uProf on AMD; ask
which CPU the acquisition PC has before you install either.

::: box-mistakes
- **Profiling a debug build.** Profile the optimized build, with frame pointers and debug
  information added.
- **Optimizing without profiling.** The function you suspect is rarely the wide one.
- **Reading self time as inclusive time, or the reverse.** A plateau on top means busy itself;
  a tower on top means busy calling others.
- **Too few samples.** 0.5% between two profiles of 2,000 samples is noise.
- **Fixing the test harness and calling it the product.** Know which boxes are yours.
:::

## The compiler as a tool

### The intuition

The compiler is your largest performance tool, and its options are measurable inputs. `-O2` is
this book's release default: nearly every optimization that does not trade size for speed. `-O3`
adds aggressive inlining, loop unrolling and vectorization with a more generous cost model (since GCC
12, `-O2` already vectorizes loops whose gain is certain, the "very cheap" cost model of the GCC
12 release notes). `-march=<cpu>` allows every instruction that CPU has, AVX-512 included.
Link-time optimization (LTO) optimizes across translation units, for example inlining a function
from `decoder.cpp` into a loop in `pipeline.cpp`. Profile-guided optimization (PGO) compiles
twice: instrumented, then, after a representative run, with the recorded branch and call
frequencies, so the compiler knows the hot paths.

None is guaranteed to help. Each can slow a given loop, and only measurement tells.

### Measured: five builds of the same code

The script `measurements/ch05/flags/run_flags.sh` builds the benchmarks five ways with GCC 13.3 and
runs each build twice, interleaved (all five, then all five again), 5 repetitions per run. Each
cell is the median of the 10 runs: M items/s for `-O2`, a ratio to `-O2` for the others.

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

What the table says, and what it does not:

- **There is no best setting.** Every option sped something up and slowed something else. `-O3`
  made the decoder 32% faster and the pipeline 8% slower. `-march=native` and LTO made the lambda
  sort 23% slower, in both rounds.
- **The function-pointer sort is the instructive row.** `-O3`, LTO and PGO all made it about 3.2
  times faster, near the lambda: each found a way to inline the comparator. The likely
  mechanisms: constant propagation of the pointer into a clone of the sort, at `-O3` and with LTO;
  and with PGO, indirect-call promotion, since the profile shows the call always goes to
  `time_order`. That is GCC's documented mechanism, not something the book confirmed in this
  build; `-fopt-info-ipa` and `-fopt-info-inline` show what GCC did. The source fix of the
  previous section gets the same result at `-O2`, without depending on heuristics.
- **Unexplained gains are not gains yet.** Every option made the decoder 1.3 to 1.5 times faster.
  Its loop sits in one translation unit with everything inlined from headers, so LTO's usual
  benefit does not explain it. Loop alignment and unrolling are plausible, but without hardware
  counters that is a hypothesis for `perf annotate` and `perf stat` on bare metal. A gain you
  cannot explain may vanish with the next unrelated change.
- **PGO's training matters.** This PGO build trained on exactly the benchmarks it was measured on,
  the best case. On the real program, train on a recorded acquisition.

MiniDAQ stays at `-O2` without `-march`. Flags are an input to measure again on the acquisition
PC's CPU, not a conclusion to copy. Figure [](#fig-ch05-flags) shows the ratios as a map.

```{.figure #fig-ch05-flags src="book/figures/plots/ch05/flags.py" caption="Five builds of the same code, as speed ratios to -O2 (medians of ten interleaved runs). Every option speeds something up and slows something else down." alt="A grid of speed ratios, rows decode, filter branchy, filter branchless, sort with a function pointer, sort with a lambda and the pipeline, columns -O3, -march=native, LTO and PGO. The function-pointer sort is 3.28, 0.98, 3.07 and 3.19 times faster. Decode is 1.32 to 1.52 times faster with every option. The lambda sort is slower with native, LTO and PGO, 0.77 to 0.88. The filters are all within 3 percent of 1, and the pipeline from 0.92 to 1.07." width="70%" inputs="measurements/ch05/flags/summary.md"}
```

### Reading the assembly

When a measurement surprises you, read what the compiler produced. Three ways, from quickest to
most precise:

- **Compiler Explorer** (<https://godbolt.org>) compiles a snippet with any compiler and flags and
  colors the assembly by source line. Paste the function, pick GCC 13 at `-O2`, and compare `-O3`
  side by side. It is the fastest way to answer "does this inline?" or "does this vectorize?" and
  to share the answer in a review.
- **`objdump -d --no-show-raw-insn -C file.o`** shows what is actually in your build, with your
  headers and flags. The branchy filter compiles to two conditional jumps per single, one per half
  of `e >= lo && e <= hi`:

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

Ask the compiler to explain itself too. GCC's `-fopt-info-vec-optimized` and
`-fopt-info-vec-missed` report which loops it vectorized and why not; Clang's
`-Rpass=loop-vectorize` and `-Rpass-missed=loop-vectorize` do the same, and `-Rpass=inline`
reports inlining decisions.

::: box-mistakes
- **`-march=native` in a shipped build.** It may crash with an illegal instruction on a CPU
  without the build machine's extensions. Target the acquisition PC's CPU, or build for a
  baseline and dispatch at run time.
- **Assuming `-O3` is faster.** It is a different trade-off, not a higher setting.
- **PGO with an unrepresentative training run.** Train on realistic data and rates, and keep
  the training run in the repository.
- **A PGO profile that silently did not apply.** A missing profile is ignored; this chapter's
  first PGO measurement had that bug. Check `-Wmissing-profile`.
- **Changing flags without re-verifying.** Different flags are a different binary.
:::

## Branches, branchless code and SIMD

### Branch prediction

A modern core executes far ahead of the instruction that is finishing, so it must guess every
conditional branch long before the condition is known. The predictor guesses from the branch's
history and that of recent branches. A right guess costs almost nothing. A wrong one throws away
the work on the wrong path and restarts at the branch: roughly 15 to 20 cycles on recent x86
cores (Agner Fog's *The microarchitecture of Intel, AMD and VIA CPUs* gives each CPU's figure).

On random data, a branch is wrong about as often as its less likely outcome occurs. The branchy
filter has two branches, `e < lo` and `e > hi`. With uniform energies, the window sets the
expected mispredictions per single:

| Window (keV) | Pass | P(e ≥ lo) | Mispredictions per single (expected) | Branchy, M singles/s | ns per single |
|------------|------|------|--------------|------------|--------|
| 450 to 550 | 10% | 0.55 | about 0.55 | 161 | 6.2 |
| 250 to 750 | 50% | 0.75 | about 0.50 | 193 | 5.2 |
| 50 to 950 | 90% | 0.95 | about 0.10 | 535 | 1.9 |

(Each branch mispredicts with about the smaller of its two outcome probabilities: 0.45 + 0.55 ×
0.18 for the first row.) Between the 50% and 90% rows, 0.4 mispredictions per single cost 3.3 ns:
about 8 ns, or 19 cycles at 2.3 GHz, per misprediction, consistent with the published penalty.
The 10% window is *slower* than the 50% one although it copies fewer singles. Time goes not to the
passing singles but to the predictor's uncertainty about which ones pass.

With input sorted by energy, outcomes come in long runs, the predictor is almost always right,
and the branchy loop is fastest of all (1,121 M singles/s at 10%), doing the least work. Real data
is not sorted by energy. Figure [](#fig-ch05-filters) compares all four kernels on random input.

```{.figure #fig-ch05-filters src="book/figures/plots/ch05/filters.py" caption="The energy filter kernels against the share of singles that pass, on random input (medians, batches of 4,096). The branchy kernel is fast only when the predictor can guess; the branchless and SIMD kernels do not care. The cross is the repeated-batch trap." alt="Million singles per second against the share inside the window, 10, 50 and 90 percent. Branchy: 161, 193 and 535. Branchless: 891, 915 and 940. AVX2 and AVX-512: about 835 at every share. A cross at 50 percent marks the branchy kernel on the same batch every iteration, 1,028, faster than every honest measurement." width="62%" inputs="measurements/ch05/bm_energy_filter.json"}
```

### Branchless code

The branchless version always copies the single and advances the output index only if it passed:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="branchless"}
```

`(e >= lo) & (e <= hi)` uses `&`, not `&&`, so both comparisons always run and there is no branch
to mispredict: the compiler sets flags and adds the result to `k`. It does more work (every single
is copied, and the next copy overwrites a rejected one), and in exchange its speed is the same
for any input:

| Kernel, M singles/s (4,096 per batch, 64 fresh batches) | 10% | 50% | 90% |
|------------------------------------|-------|-------|-------|
| branchy | 161 | 193 | 535 |
| branchless | 891 | 915 | 940 |
| AVX2 (2 singles per register) | 835 | 835 | 838 |
| AVX-512 (4 singles per register) | 839 | 836 | 839 |

The branchless loop is 4.7 times faster at 50%, and its speed does not depend on the data. For a
DAQ the second property is worth as much as the first: a stage whose cost depends on the energy
distribution has a latency that depends on the patient.

Branchless is not always better. It does both paths' work, so it wins only when the branch is
unpredictable and both paths are cheap. Compilers choose it themselves in simple cases (a
conditional move, `cmov`), and hardware counters show directly whether a branch mispredicts.
Without counters, as here, the dependence of speed on input statistics is the evidence.

### SIMD for the energy window

SIMD (single instruction, multiple data) applies one operation to a whole register: 8 floats in a
256-bit AVX2 register, 16 in a 512-bit AVX-512 one. A filter is a *compaction*: each single's
output position depends on how many before it passed. Neither GCC 13 nor Clang 18
auto-vectorizes it at `-O2` or `-O3` ("couldn't vectorize loop" in GCC's
`-fopt-info-vec-missed` report, described below). Both vectorize the same loop when it only
*counts* the passing singles, GCC only at `-O3`. Compaction is a case for intrinsics.

A `Single` is 16 bytes (time, crystal, energy), so a 256-bit register holds two, with energies in
float lanes 3 and 7. One comparison per bound gives a mask, and `movemask` extracts the two energy
bits. If only the second single passed, swapping the register's halves moves it to the front.
Then the whole register is stored, and the output index advances by the number kept:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="avx2"}
```

The AVX-512 version handles four singles per register and has an instruction made for compaction,
`vpcompressq`, which packs selected 64-bit lanes to the front:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="avx512"}
```

Both are compiled with `__attribute__((target(...)))`, so the rest of the program stays at the
baseline instruction set, and the library decides once, at run time, which kernel the CPU can
run:

```{.cpp include="minidaq/src/processing/energy_filter.cpp" snippet="dispatch"}
```

The unit test runs all four kernels on the same inputs and requires identical output: every size
from 0 to 37, inclusive bounds, NaN and infinities, in-place use, an output shorter than the
input. A SIMD kernel without such a test is a bug waiting for an unusual input.

Intrinsics are not the only option. `std::experimental::simd` (Parallelism TS 2, in libstdc++
since GCC 11) gives portable types such as `native_simd<float>` with masks and `where`
expressions, and C++26 adds a `std::simd` based on it (proposal P1928; your compiler's status page
says when). It is excellent for arithmetic on float arrays, but has no portable compress
operation, which this filter needs.

### When SIMD does not help

The SIMD kernels are *not faster* than the branchless loop: 835 against 915 M singles/s. Four
reasons, which together answer one of this chapter's check-yourself questions:

1. **The loop is limited by memory traffic, not by arithmetic.** Each single is 16 bytes read and
   up to 16 bytes written. A plain `memcpy` of the same batches (4 MiB, in cache) costs 0.6 ns
   per single here; the branchless filter takes 1.1 ns. Little arithmetic is left to speed up.
2. **The layout wastes lanes.** An array of structures (AoS) holds one energy per four floats, so
   three quarters of each comparison is spent on timestamps and crystal numbers. When the data
   suits SIMD, it helps: a count-only kernel runs at 0.90 ns per single scalar and 0.50 ns with
   AVX-512, and a separate array of energies (structure of arrays, Chapter 2) would compare 16
   energies per instruction.
3. **The work per element is too small** to pay for the shuffles and mask manipulation that
   compaction needs.
4. **Wide registers can cost frequency.** On some Intel server CPUs, sustained AVX-512 lowers the
   core's clock for all code on it for a while. Recent generations reduce or remove the effect;
   measure it on the acquisition PC's CPU.

SIMD helps for contiguous data of one type, several operations per element, and long loops. It
does not help for short loops, gathers and scatters, compaction-heavy code on AoS data, or
anything bound by memory bandwidth. On 1 Mi singles (16 MiB, beyond the private caches) every
kernel slows down (branchless 765, AVX-512 733 M singles/s at 50%). On 100 M singles (1.6 GB,
Exercise 5.1), branchless and SIMD both run at about 340 M singles/s, within 3%: the memory
stream, not the instruction set, sets the speed.

So MiniDAQ's default, `FilterKernel::best`, is the branchless kernel on every CPU.
`FilterKernel::simd` selects the widest SIMD kernel the CPU has, through the dispatch above, for
the day the layout changes and SIMD earns its place. The default is a measured decision, and the
comment in `best_kernel()` says so, so that nobody "fixes" it back without measuring.

### Histogramming

The live energy spectrum is a histogram: `++h[code]` for each single's 11-bit energy code. It
looks too simple to optimize, and it has a trap that Exercise 5.4 measures:

| Codes (1 Mi per call) | Simple, G codes/s | Four sub-histograms, G codes/s |
|---|---|---|
| Uniform over 2,048 bins | 2.10 | 2.26 |
| 511 keV photopeak, sigma 25 keV | 2.06 | 2.11 |
| One constant code | 0.41 | 1.24 |

`++h[c]` is a load, an add and a store. When the next code hits the same bin, its load waits for
the previous store (store-to-load forwarding takes several cycles), so a run of identical codes
becomes one long dependency chain. Four sub-histograms used in turn split it into four
independent chains, which the core overlaps:

```{.cpp include="exercises/ch05/e4_energy_spectrum/solution/spectrum.cpp" snippet="split"}
```

A real photopeak spreads over about 50 codes, so both versions run near 2 G codes/s, two hundred
times the scanner's rate. The constant code matters anyway: a stuck channel or a test pulser
produces it, exactly when the monitoring must not fall behind.

::: box-mistakes
- **Removing a branch that predicts well.** Branchless code wins only on unpredictable
  branches.
- **Intrinsics without a scalar reference test.** Test every kernel on the edge cases: empty
  input, sizes not a multiple of the register width, NaN, bounds.
- **SIMD on a memory-bound loop.** Compare with `memcpy` of the same bytes first.
- **Compiling the whole program with `-mavx512f`** to use one kernel. Use the `target`
  attribute and a run-time check.
:::

## Performance budgets and regression gates

### A budget per stage

"Acquire at 10 M singles/s without loss" becomes testable when you divide it among the stages.
Each stage runs on its own core, so each has 100 ns per single at 10 M singles/s. A stage needing
more falls behind; one needing 90 ns has no margin for the hypervisor, the reconstruction service
or a firmware change that doubles the rate. MiniDAQ's budget, in `docs/performance-budget.md`,
lists each stage's measured cost, its budget and the benchmark that proves it (the document names
the exact cases):

| Stage | Measured, ns per single | Margin at 10 M/s | Margin at 30 M/s | Benchmark |
|------------------------|------------------|----------|----------|------------------|
| Receive (source) | not yet measured | | | Chapters 9 and 23 |
| Decode | 3.0 | 33x | 11x | `bm_decode` |
| Energy window (branchless) | 1.1 | 90x | 30x | `bm_energy_filter` |
| Sort (batch of 4,096) | 7.4 to 8.5 | 12x | 4x | `bm_sort` |
| Pair | not measured separately | | | `bm_pipeline` only |
| Energy spectrum | 0.44 (0.81 for a constant code) | over 100x | over 40x | Exercise 5.4 |
| Whole pipeline (5 threads, 4 vCPUs) | 11.6 | 8.6x | 2.9x | `bm_pipeline` |

The 30 M singles/s column uses Chapter 2's high-activity estimate (assumption: confirm with team).
Two rows are honest gaps. The receive stage is built in Chapter 9 and tuned in Chapter 23. The
pair stage has no benchmark of its own, so a regression there would show only in the
whole-pipeline row. That row binds: under 3x margin at the high rate on this VM.

The budget is a living document. Each row has an owner benchmark, and the regression gate
re-measures it on every merge request. A margin below a factor of two is a design discussion, not
a surprise during a clinical acquisition. Figure [](#fig-ch05-budget) shows the margins on a log scale.

```{.figure #fig-ch05-budget src="book/figures/plots/ch05/budget.py" caption="The performance budget: measured nanoseconds per single for each stage, against the 100 ns that 10 M singles per second allow each stage and the 33 ns at 30 M. The whole pipeline is the binding row." alt="Horizontal bars on a log scale of nanoseconds per single: energy spectrum 0.44, energy window 1.1, decode 3, sort 7.4 to 8.5, whole pipeline 11.6. A dashed line at 100 ns marks the budget at 10 million singles per second, and a dotted line at 33 ns the budget at 30 million; the whole pipeline is the closest to it, under three times below." width="80%"}
```

### How do you prove a speedup is real?

"It got 8% faster" is a statement about two distributions of noisy measurements. To make it a
fact:

1. **Run both versions on the same machine, interleaved, with enough repetitions** (10 or more).
2. **Compare medians, and give the effect as an interval**: "1.06 to 1.11 times faster (95%
   confidence)". Exercise 5.5 computes one with a bootstrap: resample each side's runs with
   replacement, recompute the ratio of medians thousands of times, and take the percentiles.
3. **Test whether the difference could be noise.** A rank test such as the Mann-Whitney U test
   asks how likely the observed ordering of runs would be if both came from one distribution. It
   assumes nothing about the distributions' shape, which suits benchmark times.
4. **Check that the speedup reaches the program.** A kernel 2x faster in a micro-benchmark is
   worth its share of the profile. Re-run the pipeline benchmark and the profile.
5. **Explain it.** If you cannot say why it got faster (fewer mispredictions, fewer cache misses,
   an inlined call), you may have measured an accident of code alignment or frequency, and the
   gain may vanish with the next unrelated change.

### The regression gate

Optimizations erode. A refactoring adds a virtual call in the hot loop, a `std::function` replaces
a template, a new log line formats a string per batch. Each costs a few percent, and nobody
notices until the margin is gone. A CI regression gate catches the erosion at the merge request
that causes it.

The gate has two parts. `tools/perf_suite.sh` runs a short, stable set of benchmarks (decode, the
energy filters, the sort, the histogram and the pipeline), pinned, with 10 repetitions, and
writes one JSON file. `tools/perf_gate.py` compares it with a committed baseline and fails if any
benchmark is more than 5% slower *and* the difference is significant at the 1% level
(`--alpha 0.01`):

```{.python include="tools/perf_gate.py" snippet="compare"}
```

Both conditions are needed. The threshold alone fails at random on a noisy machine; the test alone
flags real but irrelevant differences of 0.5%. The test is exact, counting all orderings of the
runs instead of using a normal approximation, which is cheap for 5 to 20 repetitions:

```{.python include="tools/perf_gate.py" snippet="mannwhitney"}
```

The CI job, `.github/workflows/perf.yml`, runs only on a dedicated self-hosted runner labelled
`perf`, with its baseline recorded on that runner (`benchmarks/baseline/<runner>.json`). Shared
cloud runners are unsuitable: their hardware varies between jobs, and other tenants share the
cores. When an intentional change slows something, or the runner's hardware changes, re-record
the baseline in the same merge request, so the review sees it.

A gate is a control only when it runs. MiniDAQ's own gate did not, for twelve chapters. The book's
repository has no `perf` runner and its changes reach `main` without merge requests, so the
workflow never started a job, and a workflow that never starts shows neither red nor green.
Chapter 10 then deliberately cut throughput by more than half, when the pair stage became the real
coincidence sorter, and the budget kept quoting 86 M words/s. The release checks of 0.3.0 ran the
gate by hand, and it failed at once. That became a problem report with a corrective action, in
the form Chapter 16 describes (MDQ-PR-014, CAPA-0004), and `tools/release_checks.sh` has run the
gate before every release since. For any check that depends on infrastructure, look for its last
run, not its configuration. Figure [](#fig-ch05-gate) shows the gate's two conditions.

```{.figure #fig-ch05-gate src="book/figures/tikz/ch05/gate.tex" caption="The performance regression gate. A benchmark fails only when its median is more than 5% slower than the baseline and the difference is significant." alt="A flow: perf_suite.sh, pinned with 10 repetitions, and the baseline from the same runner feed a first question, more than 5 percent slower in medians? No leads to ok. Yes leads to a second question, significant by an exact Mann-Whitney test with p below 0.01? Yes leads to REGRESSION; no, it is noise, leads to ok. A note says a threshold alone fails at random and a test alone flags 0.5 percent that do not matter." width="95%"}
```

On the book's VM, a second run of the suite against the baseline gave speed ratios from 0.952 to
1.025, and the gate passed. The sort came out 4.8% slower: just inside the threshold, and with p =
0.22 clearly noise. A threshold alone at 4% would have failed that run. Then the sort stage got
the function pointer back, as at tag `ch04`:

```text
benchmark                                     speed        p  verdict
BM_DecodePacked/65536                         1.015   0.9856  ok
BM_EnergyFilter/1/50/0/4096                   1.006   0.7106  ok
BM_EnergyFilter/3/50/0/4096                   0.985   0.0716  ok
BM_HistogramRecord                            1.033   0.9474  ok
BM_Pipeline/4096/64/real_time                 0.381   0.0000  REGRESSION
BM_SortFunctor/4096/0                         0.984   0.0952  ok
```

The pipeline fell to 38% of its baseline speed and the gate failed with exit status 1. The sort
benchmark itself did not notice, because it calls `std::sort` with `TimeOrder{}` directly: a
micro-benchmark protects the code it calls, not the code the product calls. That is why the
pipeline benchmark is in the suite.

::: box-mistakes
- **A gate on shared cloud runners**, or **a baseline from another machine.** Compare only
  with the same runner's own baseline.
- **Gating on a single run, or on the mean.** Use repetitions, medians and a test.
- **Too many gated benchmarks.** Gate the few that cover the budget table; run the rest by
  hand.
- **Silently updating the baseline.** It accepts a slowdown, so it belongs in the review, with
  a reason.
:::

::: box-regulated
Performance is a property the product must keep, with the same discipline as any requirement.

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

- A benchmark is an experiment: keep results alive, feed fresh inputs with real statistics,
  pin, repeat, report the median and the CV, name the machine.
- Profile before you optimize. An uninlined comparator was 11.7% of the time; a function
  object made the pipeline 2.5 times faster.
- Without hardware counters, `perf` still samples with `cpu-clock`. On bare metal, use the PMU
  events and top-down analysis.
- Compiler flags are inputs to measure, not settings to copy. Fix the source when you can.
- Branchless code was 4.7 times faster than branchy at 50%, and data-independent. SIMD did not
  help a memory-bound filter on AoS data.
- Put intrinsics behind `target` attributes with run-time dispatch, tested against the scalar
  kernel.
- A per-stage budget backed by benchmarks makes a throughput requirement testable; a gate with
  a 5% threshold and a significance test keeps it.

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
