# Parallel computing on the CPU {#ch46}

::: box-why
A reconstruction is arithmetic on large arrays, repeated: every OSEM iteration projects the image
along every line of the sinogram and back. Chapter 29 made the projector fast on one core and gave
it threads. This chapter asks the questions that come before any GPU: how much faster can it get,
what limits it, and what does parallel code change in the result? The last one matters more than the
speed. A tool whose image changes with the number of cores it ran on cannot be verified once and
trusted after, and a race that changes the image by a few percent looks, to a test with a loose
tolerance, exactly like a correct program.
:::

**A day in the life.** A colleague's change makes the reconstruction three times faster on the
department's new workstation, and the review is quick: the diff is twenty lines, the tests pass, the
images look the same. A month later, a physicist compares two reconstructions of one phantom scan,
made on two machines, for a report on the scanner's uniformity. They differ by up to 4% in some
pixels, which the uniformity test reports as a fault in the detector. Two days of searching find no
detector fault. Reconstructing the same data twice on the same machine gives two different images as
well. The colleague's change had all threads add into one image; the test compared the result with a
tolerance of 5% "for rounding", and had run on the build server's single core.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Estimate the speed-up of a program from its serial fraction with Amdahl's law, explain what
   Gustafson's law changes, and measure both strong and weak scaling.
2. Place a kernel on the roofline of a machine from its arithmetic intensity, and say why a kernel
   can sit far below both roofs.
3. Parallelize a loop with OpenMP: `parallel`, `parallel for`, schedules, reductions and `simd`, and
   say what each leaves to the implementation.
4. Explain why a parallel sum of floating-point numbers changes with the thread count, and make a
   parallel reduction reproducible to the bit.
5. Find false sharing and a data race, by measurement and with a tool, and correct them.
6. Write a requirement for a parallel tool's results that a test can check, and choose between "the
   same to a tolerance" and "the same bits".

## Prerequisites and estimated time {.unnumbered}

Chapter 3 (threads, atomics and the memory model), Chapter 5 (measuring performance), Chapters 28
and 29 (OSEM and the C++ projector). Threads, data races and ThreadSanitizer from zero are in
Chapter F5, and cost models and cache behavior of the containers in Chapter F7. Reading: about 3
hours. Exercises: 7 hours. Milestone: 2 hours.
If time is short, do Exercise 46.2 and read the answers of 46.4.

## How much faster can it get

Chapter 29 measured the C++ projector on one to four threads. On this book's machine, a virtual
machine with four cores, the forward projection of MiniDAQ's sinogram (192 views of 227 lines
through an image of 128 × 128 pixels) took 25.9 ms on one thread and 7.5 ms on four
(`measurements/part12/ch46/scaling.txt`): a speed-up of 3.46, not 4. A whole OSEM reconstruction of
four iterations and eight subsets went from 0.275 s to 0.112 s, a speed-up of only 2.45. Where do
the missing factors go?

### Amdahl's law

Split the run time on one core into a part that can be shared among cores, a fraction 1 − f of it,
and a part that cannot, f. On p cores, the shared part takes (1 − f) / p of the time at best, and
the rest still takes f:

S(p) = 1 / (f + (1 − f) / p).

This is Amdahl's law (G. Amdahl, 1967). Its consequence is severe: however many cores, the speed-up
never exceeds 1 / f. A program with 5% of serial work never runs more than 20 times faster. Run the
other way, the law measures the serial fraction from a speed-up: f = (p / S − 1) / (p − 1). The
projector's numbers give:

| Work, 4 threads | Speed-up | Serial fraction f | Highest speed-up on any number of cores |
|---|---:|---:|---:|
| forward projection | 3.46 | 0.052 | 19 |
| backprojection | 3.53 | 0.044 | 23 |
| OSEM, 4 iterations of 8 subsets | 2.45 | 0.211 | 4.7 |

The whole measurement, for the `std::jthread` build:

| Threads | Forward | Speed-up | Back | Speed-up | OSEM, 4 × 8 | Speed-up |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 25.9 ms | 1.00 | 30.0 ms | 1.00 | 0.275 s | 1.00 |
| 2 | 14.3 ms | 1.81 | 20.5 ms | 1.46 | 0.208 s | 1.32 |
| 3 | 12.6 ms | 2.05 | 14.5 ms | 2.07 | 0.137 s | 2.00 |
| 4 | 7.5 ms | 3.46 | 8.5 ms | 3.53 | 0.112 s | 2.45 |

The rows are not a smooth curve: two threads gained less on the backprojection than four did per
thread, and three threads gained less than two would predict. A law gives a curve; a virtual machine
whose cores other guests share gives points scattered around it. Read a scaling table as a whole,
fit the law to it, and distrust any single row.

The serial fraction of the projections is the start and end of the threads, and for the
backprojection the sum of the four partial images that Chapter 29 adds in thread order. OSEM's
serial fraction is four times larger: between two projections, numpy divides the measured counts by
the expected ones and multiplies the image by the backprojected ratio, on one core, in Python. The
projector is no longer what limits the reconstruction; the code around it is. That is the usual
outcome of making one part fast, and the reason to measure the whole before optimizing a part again.

::: box-mistakes
- **Reading Amdahl's f as a property of the code.** It is a property of the code on this machine at
  this size. Threads that compete for memory bandwidth or for a cache look like serial work, and the
  f you measure includes them.
- **Measuring on a busy machine.** The book's virtual machine shares its cores with other guests;
  its runs vary by tens of percent (Chapter 5). The tables here are one run each, as recorded;
  repeat them before you draw a conclusion from a difference of 10%.
- **Timing the parallel part only.** A speed-up of the kernel is not a speed-up of the program. Time
  what the user waits for.
:::

### Gustafson's law

Amdahl's law fixes the problem and adds cores. In practice a larger machine is used for a larger
problem: a finer image, more views, three dimensions. J. Gustafson (1988) turned the question
around: keep the time fixed and let the problem grow with the cores. If the serial part does not
grow with the problem, the scaled speed-up is

S(p) = f + (1 − f) p,

which grows without bound. The two laws do not contradict each other; they answer different
questions. Strong scaling (Amdahl) asks how much faster one problem gets; weak scaling (Gustafson)
asks how large a problem fits in the same time. For a reconstruction both matter: a clinic wants
today's image sooner, and a research group wants a finer one in the same time.

Weak scaling is measured by giving each thread the same work: here, 48 views per thread, so 48 views
on one thread and 192 views on four. Ideally the time stays the same. It did not: 13.6 ms on one
thread, 20.5 ms on four, an efficiency of 0.66. Four threads, each with its own image of 128 KiB and
its own lines, still share the memory system and, in this virtual machine, cores that other guests
use. Weak scaling is often worse than its law promises for that reason: the law counts the work and
ignores the shared resources.

### The roofline

Amdahl's law says how the work divides. It does not say how fast the work can go on one core. For
that, the roofline model (S. Williams, A. Waterman and D. Patterson, 2009) compares two limits. A
kernel does some number of floating-point operations and moves some number of bytes between the
cores and memory; their ratio is its arithmetic intensity I, in flops per byte. The machine can do
at most P flops per second, and move at most B bytes per second. So the kernel runs at most at

attainable = min(P, I × B).

On a plot of attainable speed against intensity, with both axes logarithmic, this is a slanted roof
(the bandwidth) that meets a flat roof (the peak) at the ridge point I = P / B. A kernel left of the
ridge is memory-bound: more arithmetic would be free, and only fewer bytes help. A kernel right of
it is compute-bound.

The two roofs of the book's machine were measured with two small loops
(`measurements/part12/ch46/parallel.cpp`). The memory roof is the STREAM triad, `a[i] = b[i] + s *
c[i]` over three arrays of 256 MiB each, far beyond the caches: 12.6 GB/s on one thread, 44.7 GB/s
on four. The arithmetic roof is sixteen independent chains of a multiply and an add, compiled as the
projector is, with `-O2` and no `-march`: the compiler uses SSE2, two doubles per instruction and no
fused multiply-add. It reached 11.0 GFLOP/s on one thread and 34.7 on four. The vector units of this
processor can do more, with AVX and fused multiply-adds, but the projector is not compiled for them,
and its roof is the one its code can reach. The ridge on four threads is at 34.7 / 44.7, about 0.8
flops per byte.

The backprojector's counts are Exercise 46.3's model. Each step of a line computes the position
across the line (2 flops) and, for each of its two pixels, a weight, a product and a sum (3 flops
each): 8 flops per step. If every pixel it touches were read and written in memory, each step would
move two pixels in and out, 32 bytes in double: an intensity of 0.25, left of the ridge, with a roof
of 0.25 × 44.7 = 11 GFLOP/s on four threads. But the image of 128 × 128 doubles is 128 KiB, and each
core of this processor has 2 MiB of L2 cache: the image stays there while a thread works. Memory
then sees only the sinogram read once and each thread's image written and read once, about 1.5 MB,
for an intensity near 29, far right of the ridge.

The backprojection did 44.6 million flops in 30.0 ms on one thread and 8.5 ms on four: 1.5 and 5.2
GFLOP/s. That is below both roofs, by a factor of seven on one thread. Neither memory nor arithmetic
limits it. What does is the shape of each step: a floor, a conversion of the result to an index, a
test that the pixel is inside the image, and two read-modify-writes of the image whose addresses
depend on that index. Each step waits for the one before it, and the processor's many arithmetic
units sit idle. The roofline says where the ceiling is; it does not say why a kernel sits under it.
When a kernel is far below both roofs, the remedy is fewer instructions per step or more independent
work in flight (two lines at once, so that one line's latency hides behind the other's work), not
more threads and not a faster memory.

::: box-regulated
A performance claim in a tool's documentation ("reconstructs a whole-body scan in 30 s") is a
statement a verification must support, as any requirement is (Chapter 14). Write it with the
machine, the thread count and the problem size, and keep the measurement and the script that made
it, as `measurements/part12/ch46/` does. Speed-ups without the machine they were measured on cannot
be checked, and they rarely transfer.
:::

## Data and task parallelism

There are two ways to share work. In data parallelism, the same operation applies to many elements,
and each thread takes some of them: the lines of a sinogram, the pixels of an image. In task
parallelism, different operations run at once: one thread reads the next file while another
reconstructs the current one, as MiniDAQ's pipeline (Chapter 10) runs its stages on their own
threads. A reconstruction is mostly data-parallel; a reconstruction service is task-parallel around
it.

Data parallelism has to decide which thread takes which elements: the schedule. The projector's is
the simplest. Chapter 29 gave thread t of T the contiguous chunk of lines [L t / T, L (t + 1) / T):
no communication, good locality (a thread walks consecutive lines of one view, which touch
neighboring pixels), and a fixed assignment that depends only on L and T. It works because every
line costs about the same: each is walked in n steps. When the cost varies, a static split leaves
some threads idle while one finishes. A loop whose iteration i costs i (a triangular loop, like the
pairs of a coincidence window or the views of a projection that skips empty lines) shows it. On four
threads, a static split took 1.21 s against 2.59 s on one thread, a speed-up of only 2.1: the last
thread had seven times the work of the first. Dynamic scheduling, where each thread takes the next
chunk of 8 iterations when it finishes one, took 0.72 s, and guided scheduling, whose chunks start
large and shrink, 0.70 s.

Dynamic schedules pay for their balance with a shared counter that every thread updates, and with
locality: a thread no longer walks consecutive iterations. Work stealing, used by Intel's oneTBB and
many task runtimes, starts with a static split and lets an idle thread take half of a busy thread's
remaining work, which keeps locality until the end and balances only when it must. For the projector
the static split is right; for an unbalanced loop, measure before choosing.

## OpenMP

Writing threads by hand, as Chapter 29 did with `std::jthread`, makes everything explicit: the
chunks, the join, the order of the sum. OpenMP (the OpenMP Architecture Review Board's
specification, implemented by GCC, Clang and the other major compilers) writes the same with
directives: pragmas that a compiler without OpenMP ignores, so the code stays serial C++. GCC
implements it with its own runtime, libgomp, enabled by `-fopenmp`; GCC 15 reports `_OPENMP` as
201511, version 4.5 of the specification (Clang 21 reports 202011, version 5.1), with parts of later versions.

The core is the parallel region: `#pragma omp parallel` starts a team of threads that each run the
block that follows, and ends with a barrier. Inside it, `omp_get_thread_num()` and
`omp_get_num_threads()` say which thread this is and how many there are. A work-sharing loop splits
a `for` loop over the team:

```cpp
#pragma omp parallel for schedule(dynamic, 16) num_threads(t)
for (std::ptrdiff_t l = 0; l < lines; ++l) {
  double sum = 0.0;
  walk(g, l, [&](std::size_t p, double w) { sum += image[p] * w; });
  out[l] = sum;
}
```

The schedule clause chooses the split: `static` (contiguous blocks, chosen by the implementation
unless a chunk size is given), `dynamic, k` (chunks of k taken in turn), `guided` (shrinking
chunks), or `runtime` (from the `OMP_SCHEDULE` environment variable). Variables declared inside the
loop are private to each iteration; those declared outside are shared unless a clause says
otherwise. That default is where most OpenMP bugs come from: a temporary declared before the loop
and written inside it is shared by every thread, and the compiler does not warn.

A reduction clause gives each thread a private copy of a variable, initialized to the operation's
identity, and combines the copies at the end:

```cpp
double total = 0.0;
#pragma omp parallel for reduction(+ : total)
for (std::size_t i = 0; i < n; ++i) total += values[i];
```

Since OpenMP 4.5 it works on array sections too, `reduction(+ : image[:n])`, which is a
backprojection with one image per thread in one line. What the specification does not fix is the
order in which the private copies are combined, nor which iterations each thread summed with
`schedule(static)` and no chunk size. The `simd` directive asks the compiler to vectorize a loop,
and `parallel for simd` does both; with a reduction it reorders the additions further, into vector
lanes.

This is the right trade for most code: OpenMP is short, portable, and the compiler and runtime
choose well. It is the wrong trade when the order of the operations is part of the result, which is
the next section's subject.

### The projector with OpenMP

CR-0040 adds an option to MiniDAQ's build, `MINIDAQ_BUILD_OPENMP`, off by default, so that the
default build and CI need no OpenMP. With it, the projector runs its chunks on an OpenMP team
instead of `std::jthread`s:

```{.cpp include="recon/src/joseph.cpp" snippet="chunks"}
```

It is not a `parallel for`. The region starts a team, and each thread takes the chunks t, t + team,
t + 2 team, and so on: with a full team, exactly one chunk each, the same chunk the `std::jthread`
version gives thread t. A team smaller than asked for (when `OMP_THREAD_LIMIT` caps it, or in a
nested region) runs several chunks per thread instead of changing them. So the backprojection's
partial images are the same, they are added in the same order, and the result is the same bits as
without OpenMP. The test makes the claim exact. With 24 views and a thread count that divides 24, a
chunk is a whole number of views, so the expected image can be computed from single-thread
backprojections of those views, added in order:

```{.cpp include="recon/tests/test_joseph.cpp" snippet="chunks-test"}
```

The same test runs in the default build and in a build with OpenMP, which a job of the workflow
`cuda.yml` makes and tests on every push. The measurement goes one step further: it hashed the
backprojection of one random sinogram on 1 to 4 threads in both builds, and the hashes are identical
row by row (`measurements/part12/ch46/scaling.txt`). The CMake side is short:

```{.cmake include="recon/CMakeLists.txt" snippet="openmp"}
```

The OpenMP build ran the projections at the same speed as the `std::jthread` build, within the
machine's noise: 7.5 ms forward and 8.1 ms back on four threads, against 7.5 and 8.5. Its OSEM run
on four threads was slower than on three (0.146 s against 0.099 s), and the `std::jthread` build's
three-thread projections were slower than its four-thread ones would suggest. Neither is a property
of the code: the two builds run the same chunks. Both are the virtual machine, whose fourth core
competes with the Python thread that drives OSEM and with other guests. A team that sees such a
number does not publish it; it reruns, and if the number stays, it looks for the cause.

::: box-mistakes
- **`schedule(static)` as "my chunks".** Without a chunk size the specification lets the
  implementation choose the blocks; libgomp gives the first L mod T threads one iteration more. A
  result that depends on which thread did what then depends on the runtime.
- **A shared temporary.** `double sum;` before a `parallel for` and `sum = 0; ... out[l] = sum;`
  inside it: one variable, every thread. Declare temporaries inside the loop, or name them in
  `private`.
- **OpenMP and ThreadSanitizer.** libgomp is not built with TSan, so TSan reports false races inside
  OpenMP's own synchronization. MiniDAQ's `tsan` preset builds without OpenMP; to check OpenMP code
  with TSan, use a runtime built for it, or test the same chunks with `std::jthread`, as MiniDAQ
  does.
- **`num_threads(0)`.** The clause needs a positive number; the projector's "0 means every core" is
  translated to `omp_get_max_threads()` before it reaches the pragma.
:::

## Reductions and reproducibility

Floating-point addition is not associative. In double precision, (1e16 + 1) − 1e16 is 0 and 1e16 −
1e16 + 1 is 1: the first sum rounds 1e16 + 1 to 1e16 before the subtraction. Every parallel
reduction reorders a sum, so its result depends on the order, and the order depends on the number of
threads. The measurement summed ten million uniform random floats in float precision, each thread
summing a contiguous share, the shares then added in order:

| Threads | Sum | Relative error |
|---:|---:|---:|
| 1 | 4,998,868.0 | 7.6e-05 |
| 2 | 4,999,337.0 | 1.8e-05 |
| 3 | 4,999,266.0 | 3.7e-06 |
| 4 | 4,999,187.0 | 1.2e-05 |
| 8 | 4,999,257.5 | 2.0e-06 |

The sum in double is 4,999,247.4. Five thread counts give five answers, and the single thread is the
least accurate: a running sum of ten million values grows to five million, and each value added to
it loses its low-order bits. Adding shorter shares first, then the shares, is a little like pairwise
summation, which bounds the error better. Parallel code is not less accurate; it is differently
accurate, and the difference shows.

For a regulated tool the question is not which answer is right but which property the requirement
promises. MiniDAQ's projector has promised since Chapter 29 (SRS-REC-006) that the forward
projection is the same for every thread count (each line is computed by one thread, so no sum is
reordered), and that the backprojection is the same in every run with the same number of threads and
within 1e-12 relative between numbers of threads. The second part is the reduction: each thread's
image, added in thread order. There are three ways to make a reduction reproducible, and they differ
in what they cost:

- **A fixed order for a fixed thread count.** Partial results per thread, combined in thread order
  on one thread. Cheap, and enough when the thread count is part of the configuration that a release
  record keeps. It is what the projector does.
- **A fixed order for any thread count.** Cut the data into blocks of a fixed size, independent of
  the threads, reduce each block, and combine the blocks in block order. Threads decide only who
  computes which block. The bits then depend on the block size, which becomes part of the result.
  Exercise 46.2 does it.
- **A more accurate sum.** Compensated summation, W. Kahan's (1965) and A. Neumaier's (1974) variant
  of it, carries the low-order bits each addition loses in a second variable. It does not make the
  sum order-independent by itself, but it shrinks the differences to the last bit or two, and with a
  fixed order it gives the same bits and an accurate value. It costs about four operations per
  addition. Reproducible summation libraries (ReproBLAS, from J. Demmel and H. D. Nguyen's work) go
  further and give the same bits in any order, at a higher cost.

Exercise 46.2 combines the last two: blocks of 4096 values, Neumaier's sum inside each and across
them.

```{.cpp include="exercises/ch46/e2_reproducible_sum/solution/sum.cpp" snippet="neumaier"}
```

Its result for a million values of both signs, between 10^−3^ and 10^3^ in magnitude, has the same
bits on 1 to 16 threads, and 10^16^ followed by a thousand ones and −10^16^ sums to exactly 1000,
where a plain sum gives 0.

::: box-regulated
"The same result" needs a definition before it is a requirement. Write which: the same bits for the
same configuration (thread count included), the same bits for any configuration, or the same to a
stated tolerance, relative to what. Each is testable, and each costs something different. A
tolerance must come from an analysis of the rounding (an order of additions changes a double by
about 10^−16^ relative per addition, so 10^−12^ is generous for a sum of thousands), not from a
number that made a test pass: a tolerance of 1% hides a lost addition, as the next section shows.
:::

### Atomic additions

A third way to backproject in parallel is to keep one image and have every thread add into it with
an atomic operation. C++20 allows `std::atomic_ref<double>(image[p]).fetch_add(v)`, and OpenMP has
`#pragma omp atomic`. It needs no partial images, which saves memory when the image is large and the
threads many, and on GPUs it is often the natural choice (Chapter 48). But the order of the
additions into a pixel is then the order in which the threads arrive, which changes from run to run:
the result is correct to rounding and different in its last bits every time. On a CPU it is also
slow when threads collide on the same cache lines, which the projector's threads do, since every
view crosses the center of the image. Atomics remove the race; they do not restore the order.

## False sharing

Chapter 2 introduced false sharing with two counters on two cores; here it is measured with four
threads. Two threads that write different variables in the same cache line slow each other down as if they
shared a variable. The processor keeps caches coherent per line of 64 bytes: a write by one core
invalidates the line in the others, and the next write on another core must fetch it back. The
measurement had four threads each increment its own counter 10^8^ times. With the four counters
adjacent in one array, in one cache line, it took 0.278 s; with each counter alone in its line
(`alignas(64)`), 0.033 s: eight times faster, for the same work and no shared data.

The projector avoids it by construction: each thread's partial image is its own allocation of 128
KiB, and each thread writes only its own lines of the output. The pattern to watch for is a small
per-thread array, `std::vector<double> partial(threads)`, written in a hot loop. Pad each element to
a cache line, or accumulate in a local variable and write once at the end.
`std::hardware_destructive_interference_size` gives the line size the compiler assumes; GCC warns
that its value can differ between compilations, so the project uses 64 explicitly, as the
measurement does.

A word on NUMA. A machine with two processor sockets has two memories, each closer to one socket. A
page is placed in the memory of the core that first writes it ("first touch"), so an image that one
thread allocates and zeroes, and four threads on the other socket then use, lives in the far memory.
The remedy is to have each thread touch its own data first, or to pin threads with `OMP_PROC_BIND`
and `OMP_PLACES`. The book's machine has one socket, so it cannot show the effect; on a two-socket
workstation, measure it before buying more cores.

## Finding a race

A data race is two accesses to the same memory location, at least one a write, from two threads,
with no order between them. In C++ it is undefined behavior: the compiler may assume it does not
happen. In practice, for `image[p] += v`, the two threads each read the pixel, each add their value,
and each write back, and one of the two additions is lost.

Exercise 46.4 is a recorded change of this kind. A coding agent was asked to parallelize a
backprojection with the project's `parallel_chunks`. It split the lines into chunks, one per thread,
and let every thread add into the caller's image. Its test compared the result with the serial
backprojection, to 1% of the largest pixel, and passed fifty times out of fifty. The patch is twenty
lines and reads well. It has two defects. The first is the race. The second is why the test passed:
it called the function with `threads = 0`, meaning "every core" as `recon::JosephProjector` takes
it; the project's `parallel_chunks` takes 0 as one thread. The test ran the serial code fifty times.

How much does such a race change an image? The measurement ran the agent's code, in plain C++ with
`std::vector<double>`, at MiniDAQ's size on four threads, 200 times. Every run lost additions; one
run changed 6,650 of the 16,384 pixels; 195 of the 200 runs differed from the serial image by more
than 1% of its largest pixel somewhere, and the worst by 28%. With the exercise's audited image,
which widens the window between the read and the write, every one of 1000 runs lost additions. A
race in a backprojection is not subtle when it runs. It is invisible when the test does not run it,
or when its tolerance is wide and the data are kind.

The agent's code in plain C++, built with `-fsanitize=thread`, shows what such a report looks like.
ThreadSanitizer prints "WARNING: ThreadSanitizer: data race", then the two accesses, each with its
thread and call stack: a read of 8 bytes by one worker and a previous write of the same 8 bytes by
another, both on the line that adds into the image, inside the walk; then the heap block they fall
in, the image, with the stack of the main thread that allocated it. It does not say which pixel, or
how much the image changed. It says that two threads touched one location with no order between
them, which is all a reviewer needs: an unordered write is a defect whether or not this run lost
anything. In the exercise the harness's atomics make each access well defined, so TSan stays quiet
there, and the ownership check takes its place.

Three tools find a race without luck. ThreadSanitizer (the `tsan` preset, Chapter 7) instruments
every access and reports two unordered accesses with both stacks: it finds the agent's race on the
first run in which both threads touch one pixel, which is the first run. Determinism tests run the
same input many times and compare bits: a fixed-order reduction must give the same bits every time,
so a single difference is a defect. And ownership checks, like the exercise's `AuditedImage`, record
which thread writes each element and fail when two do: they find the race even when no addition was
lost.

::: box-askteam
1. Which of our tools' results must be the same bits on any machine, and which only to a tolerance?
   Where is that written?
2. Is the thread count of a reconstruction part of its recorded configuration?
3. Which of our tests run the parallel code with more than one thread, on a machine with more than
   one core?
4. Do our CI runners have the cores our users have? Which tests would behave differently on more?
5. Do we run ThreadSanitizer on the tools as well as on the product?
6. Which tolerances in our tests come from an analysis, and which from the first value that passed?
7. Who reviews an agent's or a colleague's change for concurrency, and with which checklist?
:::

## What this leaves out

Vectorization by hand (intrinsics, `std::experimental::simd`) belongs with the GPU's model of the
next chapter, which is vector programming on a large scale. The C++17 parallel algorithms
(`std::reduce` with `std::execution::par`) are portable to write, but libstdc++ runs them in
parallel only with Intel's TBB, which MiniDAQ does not depend on (CR-0040), and `std::reduce` leaves
the order of its additions unspecified, which a reproducible tool must then work around. Distributed
memory (MPI, several machines) is the step after one machine, and its ideas belong with an
acquisition spread over several computers. Each is in the further reading.

## Exercises {.unnumbered}

**Exercise 46.1 (M): The projector with OpenMP, and its scaling curve.** *Goal:* run a Joseph
projector on an OpenMP team, with the forward projection under `parallel for` and the backprojection
on chunks of your own, so that the result has the bits of the C++ projector's chunks for any thread
count, with or without OpenMP; then measure its scaling curve. *Starter:*
`exercises/ch46/e1_openmp_projector/starter/projector.cpp`, whose backprojection uses `parallel for
schedule(static)` and adds into the image of `omp_get_thread_num()`. *Acceptance:*
`tests/test_projector.cpp` passes: the forward projection has the same bits on 0 to 8 threads; the
backprojection is, bit for bit, the sum in chunk order of its chunks on 1 to 8 threads; it is the
adjoint to 10^−12^; the team has 3 threads with OpenMP and 1 without. *Time:* 2 hours.

**Exercise 46.2 (M): A parallel sum with the same bits on any number of threads.** *Goal:* a sum of
a million doubles on several threads whose result does not depend on the thread count and stays
accurate when large values cancel. *Starter:* `exercises/ch46/e2_reproducible_sum/starter/sum.cpp`,
which sums a contiguous share per thread and adds the shares. *Acceptance:* `tests/test_sum.cpp`
passes: the same bits on 0 to 16 threads; 10^16^, a thousand ones and −10^16^ sum to 1000; exact
values sum exactly. *Time:* 90 minutes.

**Exercise 46.3 (M): A roofline of the backprojector.** *Goal:* count what the backprojector
computes and moves, place it on your machine's roofline, and say what limits it. *Starter:*
`exercises/ch46/e3_roofline/starter/roofline.py`, which takes the higher of the two roofs, counts
only the reads of a pixel, and forgets the threads' images. *Acceptance:* `tests/test_roofline.py`
passes: 44,630,016 flops and 178,520,064 bytes for MiniDAQ's size, an intensity of 0.25 from memory
and 29.2 from cache with 4 threads. Then answer in `NOTES.md` where the measured backprojector sits,
and why. *Time:* 90 minutes.

**Exercise 46.4 (A): Review an agent's parallel backprojection.** *Goal:* review a change that a
coding agent proposed, find what is wrong with it and with the test that let it through, and correct
it. *Starter:* `exercises/ch46/e4_audit_race/starter/`, the change as the agent left it, with its
task and session in `AGENT_CHANGE.md`. *Acceptance:* `tests/test_backproject.cpp` passes: the
agent's own test still passes; no pixel has two writers on 2 to 8 threads; the image is the serial
one to 10^−12^ on 1 to 8 threads in 20 runs each; 20 runs give the same bits. Write the review in
`NOTES.md`. *Time:* 2 hours.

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

## Check yourself {.unnumbered}

1. A program spends 10% of its time in serial code. What is its speed-up on 8 cores, and on any
   number?
2. Why did OSEM scale worse than the projector it calls, and what would you parallelize next?
3. What does Gustafson's law assume about the serial part, and when does that fail?
4. Define arithmetic intensity, and say why the backprojector's is 0.25 in one model and 29 in the
   other.
5. The backprojector sits below both roofs. What limits it, and what would raise it?
6. Why does `schedule(static)` not give the projector's chunks?
7. Why is the sum of ten million floats different on 1 and 4 threads, and which is more accurate?
8. Give three ways to make a parallel reduction reproducible, and what each costs.
9. Why does an atomic addition remove a race but not make the result reproducible?
10. What is false sharing, and how large was its effect on the book's machine?
11. The agent's test passed fifty times. Give the two reasons.
12. When should a requirement ask for the same bits rather than a tolerance?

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
- T. Mattson, Y. He and A. Koniges, *The OpenMP Common Core: Making OpenMP Simple Again*, MIT Press,
  2019.
- N. J. Higham, *Accuracy and Stability of Numerical Algorithms*, 2nd edition, SIAM, 2002: chapter
  4, on summation.
- J. Demmel and H. D. Nguyen, "Parallel reproducible summation", *IEEE Transactions on Computers*
  64(7), 2015.
- J. D. McCalpin, "Memory bandwidth and machine balance in current high performance computers",
  *IEEE TCCA Newsletter*, 1995: the STREAM benchmark.
- U. Drepper, "What every programmer should know about memory", 2007: caches, false sharing and
  NUMA.
- CR-0040 and `measurements/part12/ch46/` in the repository.
