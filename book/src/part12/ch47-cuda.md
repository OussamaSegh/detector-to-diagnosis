# CUDA from zero {#ch47}

::: box-why
A graphics processor runs tens of thousands of threads at once, and a reconstruction has millions of
independent pieces of arithmetic: one line integral per line of the sinogram, one sum per pixel. The
match is good enough that most reconstruction software outside the scanner's acquisition now has a
GPU path. The cost is a second processor with its own memory, its own compiler and its own ways to
be wrong, and a test machine that usually has no such processor. This chapter teaches the
programming model from zero, and the habit that makes GPU code fit a regulated project: every kernel
is tested on the CPU first, with the same checks the GPU's own tools make.
:::

**A day in the life.** A colleague's kernel sums the counts of each block of a sinogram row for the
normalization. It passed its test twenty times on the GPU in their workstation, and the review was
quick: the pattern is the textbook tree reduction, with the last 32 steps written without barriers
"because a warp runs in lockstep". Three weeks later the same code runs on a cloud GPU of a newer
generation for a batch of phantom reconstructions, and the normalization of a few sinograms is wrong
by a fraction of a percent, never in the same rows twice. Nobody connects it with the kernel until a
physicist reruns one reconstruction and gets a different image. The code had a race from the start;
the older card happened to hide it, and the test compared one total, where a wrong block can be
compensated by nothing but luck.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Describe what a GPU is built for and how it differs from a CPU: multiprocessors, warps, latency
   hidden by many threads, and a memory of its own.
2. Write and launch a CUDA kernel, move data between the host and the device, and check every error
   the runtime can report.
3. Choose between global, shared, constant and register memory for a kernel's data, and reduce its
   traffic with a tile in shared memory.
4. Use atomics and privatization correctly, and synchronize the threads of a block without relying
   on how a warp is scheduled.
5. Overlap copies and kernels with streams, and predict what that saves.
6. Test a kernel on a machine without a GPU, with an emulator of the programming model and the
   checks of `compute-sanitizer`, and build the CUDA code in CI without a device.

## Prerequisites and estimated time {.unnumbered}

Chapter 3 (threads, atomics and the memory model), Chapter 32 (CMake), Chapter 46 (parallel
computing on the CPU). No GPU is needed: every exercise runs on the CPU, and the CUDA versions of
the kernels are for a reader who has one. Reading: about 3.5 hours. Exercises: 5 hours. Milestone: 1
hour. If time is short, do Exercises 47.1 and 47.4.

## What a GPU is

A CPU core is built to finish one stream of instructions as soon as possible. It spends most of its
transistors on that: caches large enough to hold a program's working set, prediction of branches,
execution out of order, so that a load that misses the cache does not stop the instructions behind
it. Chapter 46 measured what four such cores do on the projector: 34.7 GFLOP/s of arithmetic and
44.7 GB/s from memory on the book's machine.

A GPU is built the other way round. It is a few dozen to a hundred or more *streaming
multiprocessors* (SMs), each with many simple arithmetic units, little cache per thread, no
prediction and no execution out of order. It finishes one thread slowly. What it does well is to
keep thousands of threads in flight, and to switch between them on every cycle at no cost: when one
group of threads waits for memory, another group is ready to compute. The latency of each memory
access is not avoided, as a CPU's cache avoids it, but hidden behind other work. This is why a GPU
needs far more threads than it has arithmetic units, and why a kernel that launches only a few
hundred threads runs slowly on a device built for a hundred thousand.

The unit of execution is the *warp*: 32 threads of one block that the SM schedules together. On
every GPU NVIDIA has made, a warp is 32 threads wide. When the 32 threads take the same branch, one
instruction serves all of them; when they diverge, the SM runs each side of the branch in turn, with
the threads of the other side masked off. This is the *single instruction, multiple threads* model
(SIMT): you write the code of one thread, and the hardware runs it 32 at a time. A divergent branch
is correct, only slower; a warp in which half the threads do nothing runs at half speed.

The GPU has its own memory, separate from the host's, on the same card. It is fast for a whole warp
reading neighboring addresses and slow for scattered reads, and it is reached from the host over the
PCI Express bus, which is much slower than either memory. A GPU program therefore has a shape that a
CPU program does not: copy the data to the device, compute there for as long as possible, copy the
results back. The copies are often the larger cost. Chapter 48 keeps the reconstruction's image on
the device for all its iterations for that reason.

What each generation of GPU can do is given by its *compute capability*, a version number such as
7.5 or 8.6: which instructions exist, how much shared memory a block may have, how warps are
scheduled. You compile for a list of them (CMake's `CMAKE_CUDA_ARCHITECTURES`), and a binary runs on
a device it was compiled for, or on a newer one through the compiler's intermediate code (PTX),
which the driver compiles when the program starts.

::: box-mistakes
- **Too few threads.** A kernel with one thread per row of a 128 × 128 image has 128 threads; the
  device has room for tens of thousands. One thread per pixel, or per line of the sinogram, is the
  right grain.
- **Expecting a CPU's speed per thread.** A GPU thread is slow; a loop that does not parallelize
  does not get faster on a GPU, it gets slower.
- **Forgetting the bus.** A kernel that is ten times faster than the CPU and needs its input copied
  in and its output copied out on every call can be slower overall. Measure the copies with the
  kernel.
- **Assuming one device.** The compute capability, the memory and the driver differ between the
  developer's workstation, the cloud and the customer's machine. Write down which ones a result was
  obtained on.
:::

## The programming model

A *kernel* is a function that runs on the device, once for each thread of a *grid*. The grid is
divided into *blocks* of up to 1,024 threads each. Inside a kernel, four built-in variables say
where a thread is: `blockIdx.x` (which block), `blockDim.x` (how many threads a block has),
`threadIdx.x` (which thread of its block) and `gridDim.x` (how many blocks). Each has `.y` and `.z`
too, for problems that are two- or three-dimensional, but one dimension is enough for this chapter
and the next. The threads of one block run on one SM, can share memory and can wait for each other
at a barrier. The threads of different blocks can do neither, and CUDA promises no order between
blocks: they may run one after another, or all at once, on any SM.

This is the histogram of Exercise 47.1 in CUDA, the energies of a list of single events counted into
64 channels:

```{.cpp include="exercises/ch47/cuda/histogram.cu" snippet="kernel"}
```

`__global__` marks a kernel: it runs on the device and is launched from the host. `__shared__`
declares an array that each block has once, shared by its threads. `__syncthreads()` is the barrier:
no thread of the block goes on until every thread of the block has reached it. `atomicAdd` reads,
adds and writes as one indivisible step. The loop is a *grid-stride loop*: thread *i* of the grid
takes energies *i*, *i* + *G*, *i* + 2*G* and so on, where *G* is the number of threads in the grid.
Any grid then covers any number of energies, and the grid can be sized for the device rather than
for the data.

The host's side allocates the device's memory, copies the input, launches the kernel and copies the
result back:

```{.cpp include="exercises/ch47/cuda/histogram.cu" snippet="host"}
```

The launch `histogram<<<256, 256>>>(...)` asks for 256 blocks of 256 threads. It returns at once:
the kernel is queued and runs while the host goes on. A launch returns no error code. If it could
not start, for a block of more than 1,024 threads for example, the error is reported by the next
`cudaGetLastError()`; if the kernel fails while it runs, for an access outside its memory for
example, the error is reported by the next call that waits for it, such as `cudaDeviceSynchronize()`
or a copy back. A program that does not check them computes with garbage and reports success. Every
call goes through one macro:

```{.cpp include="exercises/ch47/cuda/check.cuh" snippet="check"}
```

The book's kernels follow four rules that come from this model. One thread computes one output, and
no two threads write one element, unless they use an atomic. A thread checks that its index is
inside the data before it touches it, because the grid is rounded up to whole blocks. A kernel waits
at a barrier only where every thread of its block reaches it. And the host checks every call and the
launch.

## Testing a kernel without a GPU

The machine that runs MiniDAQ's tests has no GPU, and neither has the book's machine nor a reader's
laptop with Apple silicon. Part XII's answer is the one Chapter 29 gave for C++ called from Python:
test the logic where it can be tested, and confine what needs the device to a small part that is
tested where a device is.

Two tools make that possible. The first is a CPU path for every kernel: in Chapter 48 the kernels
are written once, in a header compiled both by the host's compiler and by `nvcc`, and the CPU runs
them in a loop. That tests the arithmetic. It does not test the parts that make GPU code different:
the barrier, shared memory, atomics, and threads that interleave in an order no one controls. For
those, the exercises of this chapter run on an emulator of the programming model,
`exercises/ch47/simt/simt.hpp`, about 350 lines of standard C++.

```{.cpp include="exercises/ch47/simt/simt.hpp" snippet="launch"}
```

A block is a team of real `std::thread`s with a `std::barrier`, so its threads interleave as a GPU's
warps may, and nothing orders two of them but the barrier. The blocks run one after another, which
CUDA allows. A kernel is a lambda that receives the thread's view of itself:

```{.cpp include="exercises/ch47/simt/simt.hpp" snippet="thread"}
```

and reaches memory only through two classes, `Global<T>` for the device's memory and `Shared<T>` for
a block's:

```{.cpp include="exercises/ch47/simt/simt.hpp" snippet="global"}
```

The emulator's kernel of Exercise 47.1 reads like the CUDA one, with method calls where CUDA has
built-in variables and operators:

```{.cpp include="exercises/ch47/e1_histogram/solution/histogram.cpp" snippet="kernel"}
```

Because every access goes through these classes, the emulator can check what NVIDIA's
`compute-sanitizer` checks on a real device. Its *memcheck* records an index outside an array, and
turns the access into nothing, so that a defect is reported rather than crashing the test. Its
*racecheck* records two threads of one block that touch one element of shared memory between the
same two barriers, one of them with a plain write: the order of the two is the scheduler's, so the
result is too. Its *synccheck* records threads of one block that passed the barrier different
numbers of times, which on a GPU is undefined; in the emulator a thread that returns leaves the
barrier, so such a kernel ends with a report instead of hanging the test. And it counts what a
profiler would show, the loads, stores and atomics on each array, which is how the exercises' tests
can ask for an algorithm and not only for a result.

What the emulator cannot show is speed. It runs a thousand threads on a few cores, and its locks
make every access of shared memory slower than a GPU's. Its counts are exact, its times are
meaningless. Chapter 48 measures time on the CPU path and says what a GPU would add.

::: box-regulated
A test that runs on a machine without the target hardware verifies the logic it exercises and
nothing else. The verification record says so: which tests ran on the CPU path or the emulator,
which need a device, and on which device and driver they last ran. In MiniDAQ the device tests carry
the CTest label `gpu` and report themselves skipped without a device; a skip is visible in the test
record, not hidden as a pass. The CUDA toolkit, its runtime and the device's driver are software of
unknown provenance in the sense of IEC 62304 (Chapter 16): their versions are part of the
configuration of a result, and change request CR-0040 records them as optional, outside the product.
:::

## Memory

A kernel's speed is usually set by its memory, not its arithmetic, as Chapter 46's roofline said of
the CPU. A GPU has five kinds, and choosing among them is most of the work of writing a fast kernel.

| Memory | Seen by | Lives | Typical use |
|---|---|---|---|
| registers | one thread | the thread | its local variables |
| shared | one block | the block | a tile of data the block's threads reuse |
| global | every thread, and the host through copies | until freed | the input and output arrays |
| constant | every thread, read only | the program | a few coefficients that every thread reads |
| host | the host; the device through the bus | until freed | the data before and after the device |

*Global* memory is the large one: `cudaMalloc` allocates in it. It is fast when the 32 threads of a
warp read 32 neighboring words, because the hardware *coalesces* them into a few wide transactions,
and much slower when they read 32 scattered words, which cost one transaction each. Thread *i*
reading element *i* is the coalesced pattern; thread *i* reading element 128 × *i*, a column of a
row-major image, is the scattered one. In Chapter 48 the forward projector reads the image along
lines that cross it at every angle, and the reads of a warp are coalesced only for some views, which
is one reason the backprojection is written the other way round.

*Shared* memory is on the SM, small (a few tens of kilobytes per block) and nearly as fast as
registers. Its use is to load data from global memory once and let the threads of a block read it
many times. The convolution of Exercise 47.2 is the example: each output is a weighted sum of its 9
neighbors, so a direct kernel reads every input 9 times from global memory. A tiled kernel loads the
block's inputs, and 4 more on each side (the *halo*), into shared memory once:

```{.cpp include="exercises/ch47/e2_tiled_convolution/solution/convolve.cpp" snippet="kernel"}
```

The emulator counted the global reads of x for 4,096 outputs in blocks of 128
(`measurements/part12/ch47/counts.txt`): 36,844 for the direct kernel, 9.00 per output, and 4,344
for the tiled one, 1.06 per output. On a GPU with a large cache the gain in time is smaller than the
gain in reads, because the direct kernel's repeated reads of one neighbor often hit the cache;
tiling gains most when the data reused do not fit the cache, as in a two-dimensional convolution.

The barrier between the loading and the computing is what makes the tile correct. Without it, a
thread reads a neighbor's value before the thread that loads it has stored it. On the emulator that
version failed both tests of the exercise, and its racecheck reported a read after another thread's
write between the same two barriers.

*Registers* hold a thread's local variables, and each SM has a fixed number to share among the
threads it keeps in flight. A kernel that uses many registers per thread leaves room for fewer
threads, and so hides less latency: this ratio of threads in flight to the most the SM can hold is
the *occupancy*. It is a means, not a goal: a kernel that keeps more work per thread in registers
can be faster at lower occupancy. *Constant* memory holds a few kilobytes that every thread reads,
such as the convolution's weights in `exercises/ch47/cuda/convolve.cu`, and is fastest when all
threads of a warp read the same address.

## Atomics and privatization

Two threads that add into one element of memory lose one of the additions unless the addition is
atomic, as Chapter 46 showed for the CPU's threads. `atomicAdd` on the GPU is correct for any number
of threads. It is also a queue: when thousands of threads add into the same few addresses, they wait
for each other at each one.

A histogram is the extreme case: every event adds one to one of 64 channels. The starter of Exercise
47.1 does exactly that in global memory, and the emulator counted 50,000 global atomics for 50,000
energies. The solution *privatizes* the histogram: each block counts into a histogram of its own in
shared memory, where the contention is among the block's threads only, and adds it to the global one
once at the end. Global atomics fell to 512, eight blocks times 64 channels. The two barriers in it
are not optional: the first separates the zeroing of the private histogram from the counting into
it, the second separates the counting from the reading of the totals.

An atomic addition of integers gives the same result in any order. An atomic addition of
floating-point numbers does not: the order of the additions is the order in which the threads
reached the address, which changes from run to run, and with it the bits of the sum. Chapter 46 made
this point for the CPU, and on a GPU it matters more, because the order is decided by thousands of
threads. A kernel that must give the same bits in every run, as MiniDAQ's backprojector must
(SRS-REC-013), does not add floating-point numbers with atomics. Chapter 48 writes its
backprojection as a gather, one thread per pixel summing in a fixed order, for that reason.

## Synchronization

`__syncthreads()` synchronizes the threads of one block, and only those. There is no barrier between
the blocks of one kernel: a kernel that needs every block to finish a step before any begins the
next is two kernels, and the end of a kernel is the barrier between them. A kernel also must not
call `__syncthreads()` in a branch that some threads of the block do not take; on a GPU the result
is undefined, and the kernel may hang.

The defect of this chapter's opening comes from an older belief: that the 32 threads of a warp
execute every instruction together, so that they need no barrier among themselves. Many published
reductions were written that way, with the last 32 steps "unrolled, without barriers". It was never
promised, and since the Volta generation (compute capability 7.0), each thread of a warp has its own
program counter and the scheduler may run the threads of a warp in any interleaving; the CUDA
programming guide says that code must not assume a warp executes in lockstep. The emulator makes the
point without a GPU: its threads are never in lockstep, and the agent's reduction of Exercise 47.4,
run 20 times on 16,384 counts, gave a wrong total in all 20 runs, with racecheck reporting hazards
in each (`measurements/part12/ch47/counts.txt`). The corrected kernel waits after every step:

```{.cpp include="exercises/ch47/e4_audit_reduction/solution/reduce.cpp" snippet="fix"}
```

The fast way to reduce within a warp is the warp-shuffle instructions, such as `__shfl_down_sync`,
which exchange registers between the threads of a warp and are synchronized by the mask of threads
they name. They are the right tool once the simple kernel is correct and measured; they are left out
here because the emulator does not model them.

::: box-mistakes
- **A barrier in a branch.** `if (i < n) { ...; __syncthreads(); }` leaves the threads past the end
  out of the barrier. Put the barrier outside the branch and the bounds check inside the work.
- **Warp-synchronous code.** No barrier "because a warp is in lockstep". Use `__syncthreads()`, or
  the `_sync` intrinsics with their mask.
- **A barrier between blocks.** There is none in a kernel; end the kernel.
- **Reading shared memory before it is written.** Shared memory starts as garbage on a GPU (the
  emulator zeroes it, so the defect shows as a race, not a wrong value).
- **A floating-point atomic in a result that must be reproducible.** The bits follow the order in
  which threads arrive.
:::

## Streams and overlap

Every CUDA call so far went to the *default stream*, a queue in which each operation waits for the
previous one. A program can create more streams. Operations in one stream run in order; operations
in different streams may run at the same time, if the device has an engine free for them. A GPU has
one or more engines for computing and, depending on the model, one or two for copying: with two, one
copies to the device while the other copies back. The copies must be from *pinned* host memory
(`cudaMallocHost`), which the device can reach directly; a copy from ordinary memory is staged by
the driver and does not overlap with anything.

With streams, a large job cut into chunks becomes a pipeline: the copy in of chunk 2, the kernel of
chunk 1 and the copy back of chunk 0 run together. Exercise 47.3 models it: each engine runs its
operations in the order the host issued them, and an operation starts when its engine is free and
the previous operation of its stream has ended. For a job of 4 ms of copying in, 8 ms of kernels and
4 ms of copying back, the model gives (`measurements/part12/ch47/counts.txt`):

| Chunks | Streams | Copy engines | Issue order | Time (ms) |
|---:|---:|---:|---|---:|
| 4 | 1 | 2 | chunk by chunk | 16.000 |
| 4 | 4 | 2 | chunk by chunk | 10.000 |
| 4 | 2 | 2 | chunk by chunk | 10.000 |
| 4 | 4 | 1 | chunk by chunk | 16.000 |
| 4 | 4 | 1 | stage by stage | 10.000 |
| 16 | 8 | 2 | chunk by chunk | 8.500 |
| 64 | 8 | 2 | chunk by chunk | 8.125 |

The lower bound is the busiest engine, 8 ms of kernels; more chunks shrink the first copy in and the
last copy out, which nothing overlaps. The fourth row is the surprise: with one copy engine, the
copy back of chunk 0, issued before the copy in of chunk 1, holds the engine's queue until kernel 0
has finished, and nothing overlaps at all. Issuing every copy in first restores the overlap. The
model is simple on purpose and leaves out the time to launch, kernels of two streams running at
once, and the variation of every duration: its use is to know what to expect before measuring with a
profiler's timeline.

For the reconstruction of Chapter 48 the better answer is not to copy at all: the sinogram is copied
once, the image stays on the device for every iteration, and only the result comes back.

## Floating point on a GPU

A GPU computes IEEE 754 single and double precision, like a CPU. Three things make its results
differ from the CPU's in the last bits. The compiler contracts a multiplication and an addition into
one *fused multiply-add*, which rounds once instead of twice; `nvcc` does it by default
(`-fmad=true`). Whether the host's compiler does depends on the target. GCC contracts by default
(`-ffp-contract=fast`, in C++ even with `-std=c++23`) and Clang within an expression
(`-ffp-contract=on`), but only where the target has the instruction: MiniDAQ's x86-64 baseline
(`-march=x86-64`) has none, while every aarch64 processor has one, so there both compilers fuse.
Where the host does not, the same expression gives different bits. Options such as
`--use_fast_math` replace division, square roots and transcendental functions with faster, less
accurate versions. And the order of a parallel reduction is the
kernel's, not the CPU loop's. None is a defect, and each must be decided, not discovered: a
requirement says how close the GPU's results must be to the CPU's, and the tests check it. Chapter
48 takes it from the count of a line's additions, 2n × 2^−24^ of the largest value in single
precision for an image n pixels wide (1.5 × 10^−5^ at 128 pixels), and 10^−12^ in double, and
shows why that count is a test's tolerance and not a worst case.

Consumer GPUs compute double precision many times more slowly than single, while data-center GPUs
narrow the gap; the data sheet of the device says which. This is why GPU reconstruction is usually
in single precision, and why MiniDAQ's GPU projector computes in single precision by default, with
double as an option for its tests.

::: box-regulated
A result computed on a GPU is a result of the GPU, its driver and its compiler options. If such a
result is part of a device's output, these are part of the configuration the team controls and
records: the CUDA version and the driver are SOUP items with their own anomaly lists, the compiler
options that change the arithmetic (`-fmad`, `--use_fast_math`) are fixed in the build and reviewed
when they change, and the verification states the device it ran on. MiniDAQ keeps the GPU outside
the product for these reasons (Part XII's opening); a team that brings one in records the decision
in an architecture decision, with its risks.
:::

## Building CUDA with CMake

CMake treats CUDA as a language. `check_language(CUDA)` looks for `nvcc` without failing;
`enable_language(CUDA)` makes `.cu` files compile with it; `find_package(CUDAToolkit)` gives the
imported target `CUDA::cudart` for the runtime library. `CMAKE_CUDA_ARCHITECTURES` lists the compute
capabilities to compile for. MiniDAQ's GPU projector does it behind an option that is off by
default:

```{.cmake include="recon/CMakeLists.txt" snippet="gpu"}
```

Two details matter. The `.cu` file is compiled in an object library of its own, so that the C++
warning options of `minidaq::warnings`, which `nvcc` does not accept, stay on the C++ files. And the
option refuses to combine with the sanitizer and hardening presets, whose options are set for the
whole directory and would reach `nvcc` too.

Compiling needs the toolkit, not a GPU. The workflow `.github/workflows/cuda.yml` installs the CUDA
compiler from NVIDIA's package repository on a runner without a GPU, configures with
`MINIDAQ_BUILD_CUDA=ON`, builds the projector, its device tests and its Python module, runs the
tests (the device tests report themselves skipped), and compiles the kernels in
`exercises/ch47/cuda/`. That one job runs on Ubuntu 24.04, not on the reference 26.04: the
toolkit it installs, CUDA 12.8, accepts host compilers up to GCC 14, and 26.04's GCC is 15
(CR-0043). It builds only the reconstruction targets, which need nothing newer. On your own
26.04 machine with a GPU, give `nvcc` a host compiler its release notes list
(`-DCMAKE_CUDA_HOST_COMPILER=...`), or use a toolkit that supports GCC 15. CUDA code that is never
compiled rots: an interface changes on the C++ side,
and nobody notices until a reader with a GPU tries it. The compile-only job is the cheapest
protection, and the CPU path's tests are the rest.

## Reviewing a kernel

A kernel is short, and its defects are rarely visible in its result on one machine. A review reads
it with questions that come from this chapter, in order, and asks for evidence for each answer
rather than an opinion.

*Indexes.* Which element does each thread compute, and is there a check that the index is inside the
data, for a size that is not a multiple of the block? Are the indexes computed in a type wide enough
for the largest input? `blockIdx.x * blockDim.x` in `unsigned` overflows past four billion elements,
and in `int` past two billion.

*Writers.* Can two threads write one element? If so, is the write an atomic, and is the result then
allowed to depend on the order of the threads, which for floating-point numbers it does?

*Barriers.* Does every read of shared memory that another thread wrote have a barrier between the
write and the read? Does every thread of the block reach every barrier? Is there code that relies on
a warp being in lockstep?

*Memory.* Are the reads of a warp coalesced where it matters? Is shared memory written before it is
read? Does the kernel stay within the shared memory its launch gives it?

*The host.* Is every call checked, the launch with `cudaGetLastError()` and the execution at the
next synchronization? Are the copies the ones the algorithm needs, and no more?

*The tests.* Do they compare with a CPU path, element by element, with a tolerance that comes from
an analysis? Do they cover sizes that are not multiples of the block, block sizes that are not
powers of two, an empty input and a single element? Do they run the checks of `compute-sanitizer`,
on a device or on an emulator? On which device and driver did they last run?

Exercise 47.4 applies these questions to a change a coding agent proposed. The agent's summary is
confident and its test is real; both are evidence of less than they claim, and the review's work is
to say exactly what each shows. A test that passed twenty times on one GPU shows that the kernel can
give the right total on that GPU. It does not show that the kernel is free of races, which is a
property of the code on every device, and which only an analysis or a check like racecheck can show.

::: box-askteam
1. Which of our tools use a GPU, and which devices, drivers and CUDA versions were their results
   obtained with? Where is that recorded?
2. Do the GPU paths have a CPU path that the tests compare them with, and to which tolerance?
3. Does CI compile the CUDA code, and does anything run it on a device? How often?
4. Which compiler options that change floating-point results (`-fmad`, `--use_fast_math`) does our
   build use, and who decided?
5. Do we run `compute-sanitizer` on our kernels, and are its reports part of a review?
6. Is there warp-synchronous code in what we have, written before 2017?
7. Who on the team can review a kernel, and with which checklist?
:::

## What this leaves out

AMD's HIP, which follows CUDA's model closely, and the portable models SYCL, OpenCL and OpenMP's
`target` offloading; NVIDIA's libraries Thrust and CUB, which provide reductions, scans and sorts
already tuned; unified memory (`cudaMallocManaged`), which moves pages between host and device on
demand; CUDA graphs, which launch a fixed sequence of kernels at a lower cost; two- and
three-dimensional grids; tensor cores; and several GPUs. Each is in the further reading. The model
taught here underlies all of them.

## Exercises {.unnumbered}

Every exercise runs on the emulator, `exercises/ch47/simt/simt.hpp`, and needs no GPU. A reader with
one runs the same kernels in CUDA from `exercises/ch47/cuda/` (Exercises 47.1, 47.2 and 47.4), and
runs `reduce.cu` under `compute-sanitizer --tool racecheck` to see the device's own report.

**Exercise 47.1 (E): An energy histogram with shared memory.** *Goal:* histogram the 12-bit energies
of single events into 64 channels with one global atomic per channel per block. *Starter:*
`exercises/ch47/e1_histogram/starter/histogram.cpp`, which adds every energy to the global histogram
with an atomic. *Acceptance:* `tests/test_histogram.cpp` passes: the histogram is exact on four
grids, including one of a single energy, and the checks find nothing; 50,000 energies on 8 × 128
threads make at most 512 global atomics; an empty input adds nothing. *Time:* 60 minutes.

**Exercise 47.2 (M): A convolution with a tile in shared memory.** *Goal:* smooth a signal with a
9-tap kernel, reading each input from global memory about once, with the bits of the CPU's
convolution. *Starter:* `exercises/ch47/e2_tiled_convolution/starter/convolve.cpp`, which reads its
9 inputs from global memory in every thread. *Acceptance:* `tests/test_convolve.cpp` passes: the
bits of the CPU's result for five sizes and block sizes, with clean checks; at most 4,352 reads of x
for 4,096 outputs in blocks of 128. *Time:* 90 minutes.

**Exercise 47.3 (M): Overlap copies and kernels with streams.** *Goal:* model a GPU's engines and
streams, predict what overlap saves, and see why the issue order matters with one copy engine.
*Starter:* `exercises/ch47/e3_overlap/starter/overlap.py`, which runs every operation after the
previous one. *Acceptance:* `tests/test_overlap.py` passes, with the times of the table in this
chapter; then draw the timeline of four chunks in `NOTES.md` and list what the model leaves out.
*Time:* 60 minutes.

**Exercise 47.4 (A): Review an agent's block reduction.** *Goal:* review a reduction kernel that a
coding agent wrote and tested twenty times on a GPU, find what is wrong with it and with its test,
and correct it. *Starter:* `exercises/ch47/e4_audit_reduction/starter/`, the change with the agent's
task and summary in `AGENT_CHANGE.md`. *Acceptance:* `tests/test_reduce.cpp` passes: the agent's
test of the total; no hazard and no access out of bounds for blocks of 32, 64, 96, 256 and 1,000
threads; every block's sum exact. Write the review in `NOTES.md`. *Time:* 90 minutes.

## MiniDAQ milestone: the GPU build in CI, without a GPU {.unnumbered}

::: box-milestone
**Goal.** The reconstruction tool has a GPU projector whose CUDA path is compiled in CI on every
change, on a runner without a GPU, behind an option that is off by default. **Start:** tag `ch46`.
**End:** tag `ch47`.
:::

1. Under CR-0040, add the option `MINIDAQ_BUILD_CUDA` to `recon/CMakeLists.txt`:
   `check_language(CUDA)`, a clear error when it is on and no compiler is found, the architectures
   in `MINIDAQ_CUDA_ARCHITECTURES`, and the `.cu` file in an object library of its own.
2. Add `recon::GpuProjector::cuda_available()` and `cuda_status()`, which say why CUDA is
   unavailable: not built, or no device.
3. Add the workflow `cuda.yml`: install the CUDA compiler, configure with the option on, build, run
   the tests, and compile the kernels of `exercises/ch47/cuda/`.
4. Add the emulator and Exercises 47.1 to 47.4, and run `measurements/part12/ch47/run.sh`.

**Definition of done.** The default build needs no CUDA toolkit and its tests pass; the `cuda`
workflow is green; a configuration with `MINIDAQ_BUILD_CUDA=ON` and no compiler stops with the
message that names the option; the solutions of the exercises pass and every starter fails. Tag
`ch47`.

## Check yourself {.unnumbered}

1. How does a GPU hide the latency of its memory, and why does that need many more threads than it
   has arithmetic units?
2. What is a warp, and what happens when its threads take different branches?
3. A kernel is launched and the program prints a result. Which two calls must have been checked for
   the result to be trusted?
4. What can the threads of one block do that threads of different blocks cannot?
5. Why does a grid-stride loop let the grid be sized for the device?
6. What does coalescing need from a warp's addresses?
7. How many global reads did the tile save in the convolution, and why is the saving in time smaller
   on a GPU with a large cache?
8. What does privatization do to a histogram's atomics, and why are both barriers needed?
9. Why is a reduction without barriers in its last 32 steps wrong, even if it passes on one GPU?
10. Why did four streams save nothing with one copy engine, until the order of issue changed?
11. Give three reasons why a GPU's result differs from the CPU's in the last bits.
12. What does a test on the emulator verify, and what does it not?

## Summary {.unnumbered}

- A GPU keeps thousands of threads in flight and hides memory latency by switching among them; it
  needs work for tens of thousands of threads to be fast.
- A kernel runs once per thread of a grid of blocks; threads of a block share memory and a barrier,
  blocks are independent and unordered.
- A launch is asynchronous and returns no error: check `cudaGetLastError()` and the next
  synchronization, always.
- Shared memory turns repeated global reads into one: the tiled convolution read 1.06 inputs per
  output instead of 9.00.
- Privatizing a histogram in shared memory cut global atomics from 50,000 to 512.
- A warp is not in lockstep: the agent's warp-synchronous reduction gave a wrong total in 20 of 20
  runs on the emulator; a barrier after every step corrects it.
- Streams overlap copies with kernels up to the busiest engine; with one copy engine the issue order
  decides whether anything overlaps.
- A GPU's results differ from the CPU's in the last bits (contraction, fast math, order); a
  requirement gives the tolerance.
- Kernels are tested without a GPU on a CPU path and on an emulator that checks races, bounds and
  barriers; the CUDA code is compiled in CI without a device.

## Further reading {.unnumbered}

- NVIDIA, *CUDA C++ Programming Guide*, at docs.nvidia.com: the programming model, the memory, and
  independent thread scheduling.
- NVIDIA, *CUDA C++ Best Practices Guide*, at docs.nvidia.com: coalescing, occupancy, streams.
- NVIDIA, *Compute Sanitizer User Manual*, at docs.nvidia.com: memcheck, racecheck, synccheck and
  initcheck.
- W. W. Hwu, D. B. Kirk and I. El Hajj, *Programming Massively Parallel Processors: A Hands-on
  Approach*, 4th edition, Morgan Kaufmann, 2022.
- J. Nickolls, I. Buck, M. Garland and K. Skadron, "Scalable parallel programming with CUDA", *ACM
  Queue* 6(2), 2008.
- E. Lindholm, J. Nickolls, S. Oberman and J. Montrym, "NVIDIA Tesla: a unified graphics and
  computing architecture", *IEEE Micro* 28(2), 2008.
- M. Harris, "Optimizing parallel reduction in CUDA", NVIDIA, 2007: the reduction of Exercise 47.4,
  from before independent thread scheduling.
- V. Volkov, "Better performance at lower occupancy", GPU Technology Conference, 2010.
- CR-0040 and `measurements/part12/ch47/` in the repository.
