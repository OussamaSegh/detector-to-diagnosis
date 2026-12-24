# CUDA from zero {#ch47}

::: box-why
A GPU runs tens of thousands of threads at once, as a second processor with its own memory, compiler
and failure modes. A colleague's tree reduction kernel passed twenty times on their GPU. Its last 32
steps had no barriers, "because a warp runs in lockstep". On a newer GPU, a few sinograms came out
wrong, never in the same rows twice. This chapter teaches the model from zero, and the habit that
fits GPU code into a regulated project: test every kernel on the CPU first.
:::

**Before you start.** Chapters 3, 32 and 46. No GPU is needed. Reading: about 1.5 hours. Exercises:
5 hours. Milestone: 1 hour. If time is short, do Exercises 47.1 and 47.4.

## What a GPU is

A CPU core runs one stream of instructions fast, with large caches, branch prediction and
out-of-order execution. A GPU has dozens of *streaming multiprocessors* (SMs) of simple arithmetic
units, each keeping thousands of slow threads in flight and switching every cycle: while one group
waits for memory, another computes. It hides latency instead of avoiding it, so it needs far more
threads than units.

The unit of execution is the *warp*: 32 threads of one block scheduled together. When they take the
same branch, one instruction serves all 32; when they diverge, each side runs in turn. This is SIMT:
you write one thread's code, and the hardware runs it 32 at a time.

The GPU's memory is separate from the host's and reached over the PCI Express bus, much slower than
either memory. A GPU program copies data in, computes there as long as it can, and copies results
back; the copies are often the larger cost.

Each generation's features are its *compute capability* (7.5, 8.6...). You compile for a list
(`CMAKE_CUDA_ARCHITECTURES`); newer devices run the intermediate code (PTX) through the driver.

::: box-mistakes
- **Too few threads.** One thread per row of a 128 × 128 image is 128 threads; use one per pixel or
  per sinogram line. And record the device, driver and compute capability of every result.
:::

## The programming model

A *kernel* runs once for each thread of a *grid*, divided into *blocks* of up to 1,024 threads. Each
thread knows `blockIdx.x`, `blockDim.x`, `threadIdx.x` and `gridDim.x`. The threads of one block run
on one SM, share memory and can wait at a barrier; blocks can do neither, and they run in no promised order.

The histogram of Exercise 47.1 counts event energies into 64 channels:

```{.cpp include="exercises/ch47/cuda/histogram.cu" snippet="kernel"}
```

`__global__` marks a kernel, `__shared__` an array each block has once, `__syncthreads()` the
block's barrier, and `atomicAdd` an indivisible read-add-write. The *grid-stride loop* lets any grid
cover any number of energies. The host allocates device memory with `cudaMalloc`, copies, launches
and copies back:

```{.cpp include="exercises/ch47/cuda/histogram.cu" snippet="host"}
```

A kernel launch, `histogram<<<256, 256>>>(...)`, returns at once, with no error code. A launch error
appears at the next `cudaGetLastError()`, a fault during the run at the next call that waits, such
as `cudaDeviceSynchronize()`. A program that checks neither computes with garbage and reports
success. Every call goes through one macro:

```{.cpp include="exercises/ch47/cuda/check.cuh" snippet="check"}
```

The book's kernels follow four rules:

1. One thread computes one output; no two threads write one element without an atomic.
2. A thread checks that its index is inside the data, because the grid is rounded up to whole
   blocks.
3. A barrier stands only where every thread of the block reaches it.
4. The host checks every call and every launch.

## Testing a kernel without a GPU

MiniDAQ's test machines have no GPU. The answer is Chapter 29's: test the logic where it can be
tested, and confine what needs the device to a small part tested where a device is.

Each kernel has a CPU path: Chapter 48 writes the kernels once, in a header both the host compiler
and `nvcc` compile. That tests the arithmetic, not barriers, shared memory or atomics. For those,
the exercises run on `exercises/ch47/simt/simt.hpp`, about 350 lines of standard C++ that emulate
the model, with each block a team of real `std::thread`s and a `std::barrier`, interleaving freely:

```{.cpp include="exercises/ch47/simt/simt.hpp" from="std::barrier<> barrier(" to="barrier.arrive_and_drop();"}
```

A kernel is a lambda that receives the thread's view of itself and reaches memory only through
`Global<T>` and `Shared<T>`:

```{.cpp include="exercises/ch47/simt/simt.hpp" from="class Thread {" to="++epoch_;"}
```

`Global<T>` checks every index and counts every access. `Shared<T>` also records which thread
touched what, so a race shows. Here is `Global<T>`:

```{.cpp include="exercises/ch47/simt/simt.hpp" from="class Global {" to="return std::atomic_ref<T>(data_[i]).load"}
```

Exercise 47.1's kernel on the emulator reads like the CUDA one:

```{.cpp include="exercises/ch47/e1_histogram/solution/histogram.cpp" from="auto local = t.shared<std::uint32_t>(kBins);" to="local.atomic_add("}
```

Because every access goes through these classes, the emulator makes `compute-sanitizer`'s checks:

- *memcheck*: an index outside an array;
- *racecheck*: two threads touching one shared element between the same two barriers, one with a
  plain write;
- *synccheck*: threads that passed a barrier different numbers of times.

It also counts loads, stores and atomics, exactly; its times mean
nothing.
The whole file is `exercises/ch47/e1_histogram/solution/histogram.cpp`.

::: box-regulated
A test without the target hardware verifies only the logic it exercises, and the record says so:
MiniDAQ's device tests carry the CTest label `gpu` and report themselves skipped without a device.
The CUDA toolkit, runtime and driver are SOUP (Chapter 16) whose versions belong to a result's
configuration; CR-0040 records them as optional, outside the product.
:::

## Memory

A kernel's speed is usually set by its memory, as Chapter 46's roofline said of the CPU.

| Memory | Seen by | Lives | Typical use |
|---|---|---|---|
| registers | one thread | the thread | its local variables |
| shared | one block | the block | a tile the block's threads reuse |
| global | every thread, the host through copies | until freed | input and output arrays |
| constant | every thread, read only | the program | a few coefficients all threads read |
| host | the host; the device through the bus | until freed | data before and after the device |

*Global* memory is fast when a warp's 32 threads read 32 neighboring words, which the hardware
*coalesces* into a few transactions. Thread *i* reading element *i* is coalesced; thread *i* reading
a column of a row-major image is not.

*Shared* memory is small and nearly as fast as registers: load once from global memory and let the
block's threads read many times. In the convolution of Exercise 47.2, each output sums 9 neighbors,
and a tiled kernel loads the block's inputs plus a *halo* of 4 on each side once:

```{.cpp include="exercises/ch47/e2_tiled_convolution/solution/convolve.cpp" from="// The tile starts kRadius" to="y.store(i, sum);"}
```

The emulator counted 9.00 global reads per output for the direct kernel and 1.06 for the tiled one
(`measurements/part12/ch47/counts.txt`). The barrier between loading and computing makes the tile
correct: without it, racecheck reported a read after another thread's write, and both tests failed.
The whole file is `exercises/ch47/e2_tiled_convolution/solution/convolve.cpp`.

*Registers* are shared among the threads an SM keeps in flight: more registers per thread means
fewer threads, a lower *occupancy* and less latency hidden. Occupancy is a means, not a goal.

## Atomics and privatization

`atomicAdd` is correct for any number of threads, and it is also a queue. The starter of Exercise
47.1 makes 50,000 global atomics for 50,000 energies. The solution *privatizes*: each block counts
into its own shared histogram and adds it to the global one once. Global atomics fell to 512.

Integer atomics give the same result in any order; floating-point atomics give bits that follow the
threads' order of arrival. So MiniDAQ's backprojector, which must give the same bits in every run
(SRS-REC-013), is a gather in Chapter 48: one thread per pixel, summing in a fixed order.

## Synchronization

`__syncthreads()` synchronizes one block only: a step every block must finish ends a kernel. A
barrier inside a branch that some threads skip is undefined, and may hang.

The opening's defect is the belief that a warp runs in lockstep: never promised, and since Volta
(compute capability 7.0) each thread has its own program counter. On the emulator, whose threads are
never in lockstep, the agent's reduction of Exercise 47.4 gave a wrong total in all 20 runs, with
racecheck reports in each (`measurements/part12/ch47/counts.txt`). The corrected kernel waits after
every step:

```{.cpp include="exercises/ch47/e4_audit_reduction/solution/reduce.cpp" from="s.store(tid, i < n" to="t.sync();  // every step"}
```

Once the simple kernel is correct and measured, `__shfl_down_sync` reduces within a warp faster; the
emulator does not model it.
The whole file is `exercises/ch47/e4_audit_reduction/solution/reduce.cpp`.

::: box-mistakes
- **A barrier in a branch.** Put the barrier outside the branch and the bounds check inside.
- **Warp-synchronous code.** Use `__syncthreads()`, or the `_sync` intrinsics with their mask.
- **Reading shared memory before it is written.** It starts as garbage on a GPU.
:::

## Streams and overlap

Operations in one *stream* run in order. Different streams may overlap if the device has a free
engine, and copies overlap only from pinned memory, the host memory that `cudaMallocHost` gives. In chunks, a
job becomes a pipeline: copy in chunk 2, compute chunk 1, copy back chunk 0. Exercise 47.3 models 4
ms of copying in, 8 ms of kernels and 4 ms of copying back:

| Chunks | Streams | Copy engines | Issue order | Time (ms) |
|---:|---:|---:|---|---:|
| 4 | 1 | 2 | chunk by chunk | 16.000 |
| 4 | 4 | 2 | chunk by chunk | 10.000 |
| 4 | 4 | 1 | chunk by chunk | 16.000 |
| 4 | 4 | 1 | stage by stage | 10.000 |
| 64 | 8 | 2 | chunk by chunk | 8.125 |

The bound is the busiest engine, 8 ms. With one copy engine, chunk 0's copy back blocks chunk 1's
copy in, and nothing overlaps unless every copy in is issued first. Chapter 48's reconstruction
avoids the copies: the image stays on the device for every iteration.

## Floating point on a GPU

A GPU's results differ from the CPU's in the last bits for three reasons:

- `nvcc` contracts a multiplication and an addition into one fused multiply-add by default
  (`-fmad=true`). The host compiler fuses only where its target has the instruction: not on
  MiniDAQ's x86-64 baseline, always on aarch64.
- `--use_fast_math` replaces division, square roots and transcendental functions with less accurate
  versions.
- A parallel reduction adds in the kernel's order, not the CPU loop's.

None is a defect; each is decided, not discovered, in a requirement for how close the GPU must be to
the CPU (Chapter 48). Consumer GPUs are slow in double precision, so MiniDAQ's GPU projector works
in single precision by default.

::: box-regulated
A result computed on a GPU belongs to the GPU, its driver and its compiler options. In a device's
output, CUDA and the driver are SOUP, the options that change the arithmetic are fixed and reviewed,
and the verification names the device. A team that brings a GPU into the product records that in an
architecture decision.
:::

## Building CUDA with CMake

CMake treats CUDA as a language: `check_language(CUDA)`, `enable_language(CUDA)`,
`find_package(CUDAToolkit)` and the target `CUDA::cudart`. MiniDAQ's GPU projector builds behind an
option that is off by default:

```{.cmake include="recon/CMakeLists.txt" from="if(MINIDAQ_BUILD_CUDA)" to="add_library(recon_cuda_kernels OBJECT"}
```

The `.cu` file has its own object library, so the warnings `nvcc` rejects stay on the C++ files, and
the option refuses the sanitizer presets. Compiling needs the toolkit, not a GPU.
`.github/workflows/cuda.yml` builds the projector, its device tests (skipped) and the exercises'
kernels on every pull request and push to `main`. It runs on Ubuntu 24.04, since CUDA 12.8 accepts host compilers up to GCC 14
(CR-0043). CUDA code never compiled rots.
The whole file is `recon/CMakeLists.txt`.

## Reviewing a kernel

A kernel's defects rarely show in its result on one machine. Review it with these questions, and ask
for evidence for each answer:

::: {.box-steps #steps-ch47 title="On the job: review a kernel"}
1. **Check the indexes.** Which element does each thread compute? Is the index checked against the
   size, in a type wide enough?
2. **Check the writers.** Can two threads write one element? With an atomic? Does the result depend
   on order?
3. **Check the barriers.** Is there one between every shared write and another thread's read,
   reached by every thread? Does anything assume lockstep?
4. **Check the memory.** Are a warp's reads coalesced where it matters? Is shared memory written
   before read?
5. **Check the host.** Is every call checked? Are the copies the ones the algorithm needs?
6. **Check the tests.** Do they compare element by element with a CPU path, to a tolerance from an
   analysis? Do they cover sizes that are not multiples of the block, an empty input and one
   element? Did `compute-sanitizer` or the emulator run?
:::

Twenty passes on one GPU show the right total there. Only an analysis or racecheck shows freedom
from races on every device. Exercise 47.4 applies these questions to an agent's change.

::: box-askteam
1. Which of our tools use a GPU, and where are the devices, drivers and CUDA versions recorded?
2. Do the GPU paths have a CPU path the tests compare with, and to which tolerance?
3. Does CI compile the CUDA code, and does anything run it on a device?
4. Is there warp-synchronous code in what we have, written before 2017?
:::

## Exercises {.unnumbered}

Every exercise runs on the emulator, `exercises/ch47/simt/simt.hpp`, without a GPU. A reader with
one runs the CUDA kernels in `exercises/ch47/cuda/` (Exercises 47.1, 47.2 and 47.4), and `reduce.cu`
under `compute-sanitizer --tool racecheck`.

**Exercise 47.1 (E): An energy histogram with shared memory.** *Goal:* histogram the 12-bit energies
of single events into 64 channels with one global atomic per channel per block. *Time:* 60 minutes.
Files: `exercises/ch47/e1_histogram/`.

**Exercise 47.2 (M): A convolution with a tile in shared memory.** *Goal:* smooth a signal with a
9-tap kernel, reading each input from global memory about once, with the bits of the CPU's
convolution. *Time:* 90 minutes. Files:
`exercises/ch47/e2_tiled_convolution/`.

**Exercise 47.3 (M): Overlap copies and kernels with streams.** *Goal:* model a GPU's engines and
streams, predict what overlap saves, and see why the issue order matters with one copy engine.
*Time:* 60 minutes. Files:
`exercises/ch47/e3_overlap/`.

**Exercise 47.4 (A): Review an agent's block reduction.** *Goal:* review a reduction kernel that a
coding agent wrote and tested twenty times on a GPU, find what is wrong with it and with its test,
and correct it. *Time:* 90 minutes. Files:
`exercises/ch47/e4_audit_reduction/`.

## MiniDAQ milestone: the GPU build in CI, without a GPU {.unnumbered}

::: box-milestone
**Goal.** The reconstruction tool has a GPU projector whose CUDA path is compiled in CI on every
change, on a runner without a GPU, behind an option that is off by default. **Start:** tag `ch46`.
**End:** tag `ch47`.
:::

1. Under CR-0040, add the option `MINIDAQ_BUILD_CUDA` to `recon/CMakeLists.txt`:
   `check_language(CUDA)`, a clear error when no compiler is found, the architectures in
   `MINIDAQ_CUDA_ARCHITECTURES`, and the `.cu` file in its own object library.
2. Add `recon::GpuProjector::cuda_available()` and `cuda_status()`, which say why CUDA is
   unavailable: not built, or no device.
3. Add the workflow `cuda.yml`: install the CUDA compiler, configure with the option on, build, run
   the tests, and compile `exercises/ch47/cuda/`.
4. Add the emulator and Exercises 47.1 to 47.4, and run `measurements/part12/ch47/run.sh`.

**Definition of done.** The default build needs no CUDA toolkit, and its tests pass. The `cuda`
workflow is green. `MINIDAQ_BUILD_CUDA=ON` without a compiler stops with a message that names the
option. The exercise solutions pass and every starter fails. Tag `ch47`.

## Summary {.unnumbered}

- A GPU hides memory latency by keeping thousands of threads in flight; blocks share memory and a
  barrier, but are independent and unordered. A launch returns no error: always check
  `cudaGetLastError()` and the next synchronization.
- Shared memory turned 9.00 global reads per output into 1.06; privatizing a histogram cut global
  atomics from 50,000 to 512.
- A warp is not in lockstep: the agent's warp-synchronous reduction gave a wrong total in 20 of 20
  emulator runs; a barrier after every step corrects it.
- Streams overlap copies with kernels up to the busiest engine; GPU results differ from the CPU's in
  the last bits (contraction, fast math, order), within a tolerance a requirement gives.
- Kernels are tested without a GPU, on a CPU path and an emulator that checks races, bounds and
  barriers; CI compiles the CUDA code without a device. HIP, SYCL, OpenCL, OpenMP offloading,
  Thrust, CUB, unified memory, CUDA graphs, tensor cores and several GPUs are left out; the model
  taught here underlies them all.

## Further reading {.unnumbered}

- NVIDIA, *CUDA Programming Guide* (before CUDA 13.1, *CUDA C++ Programming Guide*), at docs.nvidia.com: the programming model, the memory, and
  independent thread scheduling.
- NVIDIA, *CUDA C++ Best Practices Guide*, at docs.nvidia.com: coalescing, occupancy, streams.
- NVIDIA, *Compute Sanitizer User Manual*, at docs.nvidia.com: memcheck, racecheck, synccheck and
  initcheck.
- W. W. Hwu, D. B. Kirk and I. El Hajj, *Programming Massively Parallel Processors: A Hands-on
  Approach*, 5th edition, Morgan Kaufmann, 2026.

