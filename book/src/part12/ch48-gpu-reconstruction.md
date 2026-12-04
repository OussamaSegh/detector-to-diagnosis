# GPU reconstruction {#ch48}

::: box-why
OSEM spends nearly all its time in two operations, the forward projection and the backprojection,
and both are millions of independent sums. They are the textbook case for a GPU. Moving them is also
a lesson in how a regulated tool changes its arithmetic: the GPU's image is not the CPU's to the
bit, so the team must say, before the port, how close is close enough, keep the CPU's code as the
oracle, and test the GPU's against it on every change, including on machines that have no GPU. This
chapter does that for MiniDAQ's reconstruction tool.
:::

**A day in the life.** A team ports its reconstruction's backprojector to a GPU. The kernel is a
direct translation of the CPU's loop: one thread per line of the sinogram, each adding its values
into the pixels it crosses with an atomic addition. The images look right, and the reconstruction is
twenty times faster. Then the regression test, which compares a stored image of a phantom with a
hash, fails on every run, each time with a different hash. The team relaxes the test to a tolerance
of 0.1%, and a month later a physicist notices that two reconstructions of the same data, made on
the same day, give lesion uptake values that differ in the fourth digit. Nobody had written down
whether the tool had to give the same image twice. The atomics had decided it for them.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Choose between ray-driven and voxel-driven kernels for a projection and its adjoint, and say what
   each costs in conflicts, atomics and reproducibility.
2. Write kernels once for the CPU and the GPU, and run them on the CPU as the tests' path.
3. Build a backprojection that is the exact adjoint of a forward projection as a gather, and verify
   it with the dot-product test.
4. Put a GPU path behind an existing interface, with the device chosen at run time and a build that
   works without CUDA.
5. Write requirements for a GPU path's results, with tolerances that come from an analysis, and test
   them with the CPU as the oracle.
6. Keep data on the device across an algorithm's iterations, and count what the copies cost.
7. Make a scatter with atomics reproducible, and say when a gather is not available.

## Prerequisites and estimated time {.unnumbered}

Chapters 28 and 29 (OSEM and the C++ projector), Chapter 39 (time of flight), Chapters 46 and 47. No
GPU is needed. Reading: about 3.5 hours. Exercises: 6 hours. Milestone: 3 hours. If time is short,
do Exercises 48.1 and 48.4.

## Two ways to parallelize a projection

Chapter 29's projector computes the forward projection one line at a time: it walks the line through
the image, one column (or one row) per step, and at each step adds the two pixels the line passes
between, weighted by how close it passes to each. This is Joseph's method. Its backprojection walks
the same lines and adds each line's value into the same pixels with the same weights. The two are
exact transposes of each other, because they make the same walk.

On a GPU, the forward projection maps to threads directly: one thread per line, each walking its own
line and writing its own element of the sinogram. Nothing is shared but the image, which every
thread only reads. This is a *ray-driven* kernel, and it is Exercise 48.1.

The backprojection is harder. Written the same way, one thread per line, each thread adds into
pixels that other threads' lines also cross: a *scatter*. Two threads that add into one pixel at
once lose one addition, as Chapter 46 showed for the CPU, so each addition must be atomic. An atomic
addition of floating-point numbers is correct to rounding, and its rounding depends on the order in
which the threads arrive, which changes from run to run: the image changes in its last bits on every
run. On a GPU, thousands of threads then also queue at the same pixels.

The other way is a *gather*: one thread per pixel, each finding the lines that cross its pixel and
summing their values with their weights. Each thread writes only its own pixel, so there are no
atomics and the sum has one order, its own. This is a *voxel-driven* kernel. Its difficulty is the
finding: a pixel cannot test every line of a view, which would cost as many tests as there are bins,
and it must give each line exactly the weight the line's walk gives the pixel, or the pair is no
longer a projection and its transpose.

| | Ray-driven scatter | Voxel-driven gather |
|---|---|---|
| A thread computes | one line | one pixel |
| Writes | many pixels, shared with other threads | its own pixel |
| Needs | atomic additions | a search for the lines that cross the pixel |
| The same bits in every run | no, with floating-point atomics | yes |
| The exact adjoint of the forward walk | by construction | if it computes the same weights |

MiniDAQ's GPU projector uses the ray-driven kernel for the forward projection and the voxel-driven
gather for the backprojection. The rest of this chapter is about making the gather exact and fast
enough, and about everything around it that a tool needs: an interface, a build, tests and
requirements.

::: box-mistakes
- **Porting the scatter with atomics** and finding out later that the image is not reproducible.
  Decide first whether it must be.
- **An "equivalent" backprojector.** The pixel-driven backprojector (each pixel's center projected
  onto each view, interpolated between the two nearest bins) is smooth, fast and a gather, and it is
  not the transpose of Joseph's forward projection. OSEM with an unmatched pair is not guaranteed
  to converge, and where it settles it solves a different problem.
- **Too few threads.** One thread per view gives 192 threads for MiniDAQ's sinogram: the starter of
  Exercise 48.1.
- **Measuring the kernel without the copies.** See Chapter 47.
:::

## Kernels written once

The kernels are in one header, `recon/include/recon/kernels.hpp`, compiled by both the host's C++
compiler and `nvcc`. A macro marks the functions as callable from both sides when `nvcc` compiles
them, and as ordinary functions otherwise:

```cpp
#if defined(__CUDACC__)
#define RECON_HD __host__ __device__
#else
#define RECON_HD
#endif
```

The geometry is passed as a structure of pointers, so that the same structure describes arrays in
the host's memory (the CPU path) and their copies in the device's (the GPU path):

```{.cpp include="recon/include/recon/kernels.hpp" snippet="lines"}
```

Everything that decides where a line crosses the image is one function, `crossing()`, and the length
of one step another:

```{.cpp include="recon/include/recon/kernels.hpp" snippet="crossing"}
```

The forward projection of one line is the walk of Chapter 29, in the kernels' precision:

```{.cpp include="recon/include/recon/kernels.hpp" snippet="forward"}
```

On the CPU, `recon::GpuProjector` runs these functions in a loop over lines (or pixels), split into
fixed chunks over threads as Chapter 46 split the C++ projector's work:

```{.cpp include="recon/src/gpu_projector.cpp" snippet="cpu-path"}
```

On the GPU, a kernel calls the same functions, one thread per line or per pixel:

```{.cpp include="recon/cuda/gpu_projector.cu" snippet="kernels"}
```

The two paths share every line of arithmetic. What differs is the compiler: `nvcc` contracts
multiplications and additions into fused multiply-adds. The host's compiler does not on MiniDAQ's
x86-64 baseline, which has no such instruction, and does on aarch64, where GCC and Clang fuse by
default and in other places than `nvcc`. Either way the two paths agree to rounding, not to the
bit (Chapter 47). The CPU path is not a simulation of
the GPU's results; it is a test of the kernels' logic, and its own results are compared with the C++
projector's, the independent implementation that has been MiniDAQ's reference since Chapter 29.

## The adjoint as a gather

A pixel at row *r* and column *c* is crossed by the walk of a line at exactly one step: its column,
if the view is stepped one column at a time, else its row. At that step the line's walk computes *f*
= `crossing(line, step)` and gives weight 1 − (*f* − ⌊*f*⌋) to the pixel ⌊*f*⌋ across the step and
*f* − ⌊*f*⌋ to the pixel ⌊*f*⌋ + 1. So the pixel's gather is: for each view, for each line of the
view whose *f* at this step is within one pixel of the pixel's index across it, compute *f* with the
same function and give the same weight. Using the same function is not a detail. A formula that is
equal on paper, such as the distance from the pixel's center to the line, differs in the last bits,
and a pixel at a boundary then takes a weight from a line that the forward walk gave to its
neighbor: the pair is no longer exactly a projection and its transpose.

What remains is finding the few lines without testing all of them. For a parallel-beam view with
evenly spaced bins, *f* is a linear function of the bin, and the bins within one pixel can be
computed by inverting it, as Exercise 48.2 does. MiniDAQ's sinogram is not that simple. It is
*interleaved* (Chapter 28): the even and odd bins of a view come from two angles half a view apart,
and the distances *s* of its lines are not evenly spaced, since they come from the geometry of the
detector ring. So the lines of each view are grouped into *families* of one angle, sorted by *s*,
when the projector is built:

```{.cpp include="recon/src/gpu_geometry.hpp" snippet="families"}
```

Along a family, *f* at a given step is monotonic in *s*, and the lines whose *f* is within one pixel
of a given index are a short run that a binary search finds. The window is widened by a margin and
`crossing()` decides each line in it:

```{.cpp include="recon/include/recon/kernels.hpp" snippet="back"}
```

Why the exact adjoint, and not merely a good backprojector? OSEM's update multiplies the image by
*A*^T^(*m* / *Ax*) / *A*^T^**1**, and its fixed point is the maximum-likelihood image only because
the backprojection is the transpose of the projection it divides by. With a backprojector *B* that
is not *A*'s transpose, the iterations lose that guarantee: they may not converge at all, and where
they settle, often on an image that looks plausible, it is a solution of
*B*(*m* / *Ax*) = *B***1**, a different equation. The difference is small for a
good *B* and grows with the number of iterations; it shows first at edges and in small hot regions,
where the two operators differ most, and it is invisible to a test that only compares images by eye.

The test that the backprojection is the adjoint is the *dot-product test*: for any image *x* and
sinogram *y*, ⟨*Ax*, *y*⟩ = ⟨*x*, *A*^T^*y*⟩, where *A* is the forward projection. For Exercise
48.2's uniform geometry, the gather's two sides agreed to 1.4 × 10^−9^ relative, in single
precision; the pixel-driven backprojector of the starter was off by 2.2 × 10^−4^
(`measurements/part12/ch48/counts.txt`). The product's test checks it for three geometries,
MiniDAQ's interleaved one included.

A test of the margin itself is a mutation: with the window halved, the backprojection test and the
OSEM test of `recon_tests` both failed, as they should. A window that is too wide costs only time;
one that is too narrow loses lines at the edges of each pixel.

## Behind the projector's interface

The reconstruction tool's Python OSEM (Chapter 28) calls a projector through two methods, `forward`
and `back`, with an optional list of views for a subset. Chapter 29's `recon::JosephProjector`
implements them in C++. The GPU projector implements the same interface, so that OSEM, its tests and
its users do not change:

```{.cpp include="recon/include/recon/gpu_projector.hpp" snippet="api"}
```

Three decisions are in this interface. The device is chosen at run time, not at build time: a build
with CUDA still runs on the CPU when asked, or when the machine has no GPU, and the same binary
serves both. A request for `Device::cuda` that cannot be met throws, with the reason from
`cuda_status()`, rather than falling back silently: a user who asked for the GPU and got the CPU
would draw wrong conclusions from the time it took, and a result's configuration would be recorded
wrongly. And the precision is a parameter: single by default, as a GPU would compute, and double for
tests that need to see past single precision's rounding.

The C++ files that implement the interface include no CUDA header. The CUDA side is a separate
translation unit, `recon/cuda/gpu_projector.cu`, reached through a small bridge of functions
declared in `recon/src/cuda_bridge.hpp`; a build without CUDA compiles stubs of those functions that
report "built without CUDA". A project that uses the projector links `recon::gpu` and never sees
CUDA, whether or not the library was built with it.

On the CUDA side, every runtime call goes through one check, which turns an error code into an
exception with the call and the reason:

```{.cpp include="recon/cuda/gpu_projector.cu" snippet="check"}
```

Device memory is owned by a small class, so that an exception thrown halfway through a projection
frees what was allocated, as `std::vector` does for the host's memory:

```{.cpp include="recon/cuda/gpu_projector.cu" snippet="buffer"}
```

The geometry (the lines, their families and their order) is copied to the device once, when the
projector is built, and stays there. A forward projection then copies the image in, launches one
thread per line of the selected views, waits, checks, and copies the projection out:

```{.cpp include="recon/cuda/gpu_projector.cu" snippet="forward"}
```

The module `recon_cuda` gives the projector to Python with pybind11, as `recon_cpp` gives
`JosephProjector` (Chapter 29): `recon_cuda.Projector(s_mm, phi, n, pixel_mm, threads, device,
precision)`, with `forward`, `back`, `cuda_available()` and `cuda_status()`. A short adapter gives
it the interface of the tool's projectors, so that the tool's own tests run on it unchanged:

```{.python include="recon/tests/test_recon_cuda.py" snippet="adapter"}
```

## Types, limits and launches

The kernels are templates on their precision, `float` or `double`, and the projector converts the
caller's arrays, which are always `double` as `JosephProjector`'s are, to the kernels' type on the
way in and back on the way out. The conversion is part of the cost of a call, and part of its
rounding: in single precision, the image is rounded to 24 bits before the first step. The tolerances
of the requirements include it.

The geometry is held in 32-bit indices on the device: `unsigned` line numbers in the families'
order, and 32-bit offsets of the families. A GPU computes 32-bit integers faster than 64-bit ones,
and the arrays are half the size. The price is a limit, which the constructor checks before anything
is allocated: at most 2^32^ − 1 lines, and at most 65,535 pixels on a side. A geometry beyond it is
refused with `std::invalid_argument` and a message that says which limit (SRS-REC-015).
MiniDAQ's sinogram is far inside both; a three-dimensional sinogram of a clinical scanner is not,
and a change to 64-bit indices would be a change to this check and its test, not a silent overflow
in a kernel.

Both kernels are launched in blocks of 128 threads, rounded up to cover the lines of the selected
views or the pixels of the image, and the threads past the end return at once. Neither kernel has a
barrier or shared memory, so the block size changes only how many blocks an SM holds at once, not
the result. A multiple of the warp's 32 threads keeps every warp full except the last. A different
block size is a measurement on a device, not a decision from first principles, and the requirements
do not depend on it.

A subset is a list of views. The forward kernel's thread *i* computes bin *i* mod `bins` of view
`selected[i / bins]`, so a subset launches only its own lines. The backprojection kernel launches
one thread per pixel whatever the subset, and each thread loops over the selected views: a subset of
24 views costs an eighth of the full backprojection, as it should.

## Testing the GPU path

The GPU projector's tests compare it with `recon::JosephProjector`, an independent implementation,
on the CPU path in every build. Five requirements of the reconstruction tool (CR-0040) state
what they check:

| Requirement | The GPU projector |
|---|---|
| SRS-REC-011 | forward projection within 2n × 2^−24^ (single, n pixels wide), 10^−12^ (double) of `recon_cpp`'s peak |
| SRS-REC-012 | backprojection within the same, and the adjoint by the dot-product test |
| SRS-REC-013 | the same bits for every thread count and in every run |
| SRS-REC-014 | OSEM, 10 iterations of 4 subsets, within 10^−3^ of the image with `recon_cpp` |
| SRS-REC-015 | refuses what it cannot hold and a device it does not have, and says which |

The tolerances come from the arithmetic, not from the first value that passed, and the arithmetic
has to be counted honestly. `forward_line` adds two terms at each step, so a line across MiniDAQ's
image of 128 pixels is a single-precision sum of 256 roundings, each at most about 6 × 10^−8^
relative. With every one of them going the same way, the sum is within
256 × 6 × 10^−8^ ≈ 1.5 × 10^−5^ of the exact sum. The first draft of the requirement said 10^−5^
for every geometry, which bounds these roundings only up to 64 pixels, 128 roundings and about
8 × 10^−6^, the size of the unit tests' geometries; a review found the gap (MDQ-PR-131), and
CR-0053 made the tolerance what the count gives: 2n × 2^−24^ for an image n pixels wide, which
each test computes from its geometry. The expected error is much smaller. Roundings of either sign
add like a random walk, to about √256 × 6 × 10^−8^ ≈ 10^−6^, and the measured differences on the
CPU path, for MiniDAQ's sinogram, were 1.02 × 10^−6^ for the forward projection and 1.71 × 10^−6^
for the backprojection in single precision, and 4.5 × 10^−15^ and 3.8 × 10^−15^ in double
(`measurements/part12/ch48/cpu_path.txt`). The GPU's fused multiply-adds round less often, not
more, so they do not change the count.

The count is still not a worst case, and the released requirement said it was. The review after
the release counted what the paragraph above leaves out (MDQ-PR-132). The additions are not the
only roundings of a line: `crossing` computes each step's position in single precision too, in
several operations on numbers as large as the image is wide, so each interpolation weight is off by
a few units of 2^−24^ times n. A wrong weight moves a little of one pixel's value to its
neighbour, which costs nothing where the two are alike and the whole error where they differ by
the image's range. The review built that image: zeros and ones, chosen pixel by pixel against one
line's rounded weights. At 128 pixels of 1.7 mm the two precisions differ by 1.9 × 10^−5^ of the
largest value, 1.25 times the tolerance, with no defect anywhere
(`measurements/mdq-pr-132/weights_rounding.txt`). No bound relative to the largest value holds
for every image, because the error of the weights grows with the contrast between neighbours and
the largest value does not. CR-0054 therefore states 2n × 2^−24^ as what it is: the bound of a
line's additions and the tolerance of the tests' geometries and images, an order of magnitude above
their measured error, not a guarantee for every image. The lesson is the chapter's own, applied once
more: an analysis is a guarantee only for the operations it counts, so list every operation
between the inputs and the result before calling a number a worst case, and try to break the
bound before a reviewer does. OSEM's tolerance
is larger because its iterations multiply the projector's differences.

The third requirement is tested to the bit:

```{.cpp include="recon/tests/test_gpu_projector.cpp" snippet="same-bits"}
```

The backprojection's hash on MiniDAQ's sinogram was the same on 1, 2 and 4 threads (`cpu_path.txt`).
On a GPU the requirement holds for the gather by construction, since each pixel is one thread that
sums in one order; a device test checks it.

Tests that need a device are in `recon/tests/test_gpu_device.cpp`, built only with
`MINIDAQ_BUILD_CUDA=ON` and labeled `gpu`. Each begins with a check that a device is present and
reports itself skipped if not, so the compile-only job of Chapter 47 runs them and records the
skips. The Python module's test, `recon/tests/test_recon_cuda.py`, runs the tool's own projection
and reconstruction tests on the GPU projector, and on the device named by
`MINIDAQ_RECON_CUDA_DEVICE` when one is set. No GPU was available for this book's measurements;
`measurements/part12/` would record the device tests' results when they run on one.

::: box-regulated
A GPU path added to a validated tool is a change to the tool's arithmetic, and is verified as one.
The verification states what "the same result" means for it (the tolerances of SRS-REC-011 to
SRS-REC-014, from an analysis of the rounding), keeps the existing implementation as the oracle, and
runs the comparison on every change, on the CPU path where no device is available and on a device
where one is. The device, the driver and the CUDA version are part of a result's configuration
(Chapter 47). And the requirement that the image is the same in every run is decided before the
port, not discovered after it: it decides whether the backprojection may use atomics.
:::

## What it costs, on a CPU

The CPU path is not built for speed, and measuring it says what the kernels' design costs where
there is no GPU to hide it. On the book's machine, MiniDAQ's sinogram (`cpu_path.txt`, median of 7
runs, OSEM 4 iterations of 8 subsets):

| Projector | Threads | Forward (ms) | Back (ms) | OSEM (s) |
|---|---:|---:|---:|---:|
| `recon_cpp`, double | 1 | 30.3 | 31.6 | 0.290 |
| `recon_cpp`, double | 4 | 8.4 | 8.3 | 0.122 |
| GPU kernels on the CPU, single | 1 | 45.6 | 313.3 | 2.543 |
| GPU kernels on the CPU, single | 4 | 14.9 | 90.1 | 0.714 |
| GPU kernels on the CPU, double | 4 | 14.4 | 97.9 | 0.758 |

The forward kernel is about 1.5 times slower than Chapter 29's projector, which was tuned for a CPU.
The gather is ten times slower than the scatter on one thread. The scatter walks each line once and
adds into two pixels per step, a stream of work a CPU core does well; the gather, for each pixel and
each of its view's two families, runs a binary search over the family's lines and then tests a few
of them, which is several times more arithmetic and branches for the same result. On a CPU, the
scatter is the better algorithm, and Chapter 46 made it parallel without atomics by giving each
thread an image of its own. On a GPU, an image per thread is impossible (tens of thousands of
threads, 64 KB each), and the gather's extra arithmetic is what buys the absence of atomics and a
reproducible result. The comparison is a reminder that an algorithm is chosen for a machine: the
same mathematics, the same image to rounding, and a factor of ten between two implementations that
are each the right one somewhere.

Single precision is not faster than double on the CPU path. The CPU's arithmetic units are as fast
for both at this scale, and the cost is in the searches and the memory accesses. On a GPU the gap
would be large, and in the opposite direction (Chapter 47).

What these numbers do not say is how fast the kernels are on a GPU. That needs a GPU, and the honest
statement in this book is that none was available for its measurements. A reader with one runs
`recon_gpu_tests` and the `recon.cuda_module` test with `MINIDAQ_RECON_CUDA_DEVICE=cuda` on a build
with `MINIDAQ_BUILD_CUDA=ON`, and times the projector from Python as `cpu_path.py` does, with
`device="cuda"`. Before timing, check the results against the CPU path; after, record the device,
its driver and the CUDA version with the times.

## When the GPU disagrees

A kernel that disagrees with its oracle is debugged from the cheapest place outward. First, the CPU
path: if the kernels' code gives the wrong result on the CPU, the defect is in the arithmetic, and
the ordinary debugger and sanitizers of Chapter 21 find it. Second, a smaller problem: a geometry of
a few views and a small image, until one line or one pixel shows the difference, and its
`crossing()` values can be printed and compared step by step. Third, the precision: if the
double-precision path agrees and the single does not, the tolerance or the order of a sum is the
question, not the logic. Only then the device, with `compute-sanitizer`'s memcheck and racecheck on
the device tests, and a comparison of the device's result with the CPU path's for the same inputs.

The emulator of Chapter 47 belongs at the second step for kernels that use shared memory or
barriers, which the CPU path's loop does not exercise. MiniDAQ's two kernels use neither, which is
one reason they were written that way: a kernel without shared state has fewer ways to be wrong on a
device than on the CPU.

## OSEM on the device

The GPU projector has the interface of `JosephProjector`, and pays for it: every call copies the
image or the sinogram in and the result out. In an OSEM of 4 iterations of 8 subsets, that is 32
forward projections and 32 backprojections, each with its copies. The alternative is an OSEM whose
arrays live on the device for all its iterations: the measured sinogram is copied in once, the image
is made on the device, the sensitivity of each subset is computed there once, and only the final
image comes back.

Exercise 48.3 counts it with a model of the device whose arrays the host cannot read:

```{.python include="exercises/ch48/e3_osem_on_device/solution/osem.py" snippet="osem"}
```

For MiniDAQ's size in single precision, the first port, which projects on the device and computes
the rest on the host, copies 8,383,488 bytes; the OSEM on the device copies 239,872, 35 times fewer,
and the same for any number of iterations (`measurements/part12/ch48/counts.txt`). MiniDAQ's tool
keeps the projector's interface for now, because it is the projector that this chapter moves and the
tool's OSEM stays in Python; an OSEM on device arrays would be a later change, with its own
requirement.

The copies that remain can still be hidden. A reconstruction of many frames, a dynamic study for
example, reconstructs each frame independently: with the streams of Chapter 47, the sinogram of the
next frame is copied in while the current one is reconstructed, and the image of the previous one is
copied out. Exercise 47.3's model says what to expect: the copies disappear behind the kernels once
there are enough frames, as long as the host's arrays are in pinned memory and the copies in each
direction have an engine of their own. The opposite case is a single small reconstruction, where the
time to create the device's context and copy the geometry, paid once per process, can be larger than
the reconstruction itself. A tool that reconstructs one image per invocation and starts a new
process each time pays it every time; a service that keeps the projector alive pays it once.

## List mode and time of flight

A list-mode reconstruction with time of flight (Chapter 39) backprojects events, not a sinogram:
each event is a line of response with a measured position along it, and its backprojection walks the
line and adds a Gaussian weight of the distance from that position. There is no gather for it. A
pixel cannot find the events that cross it without searching all of them, and there are millions.
The kernel is a scatter, one thread per event, with atomic additions.

Two consequences follow, and Exercise 48.4 asks a reviewer to find both in an agent's kernel. The
first is the reproducibility the gather gave for free. Floating-point atomics make the image differ
in every run: in the exercise's measurement, all 10 runs differed from the first. The remedy is to
add in *fixed point*: each weight is scaled by 2^32^ and rounded to a 64-bit integer, the additions
are integer atomics, whose result does not depend on their order, and one pass at the end converts
the image back to floating point:

```{.cpp include="exercises/ch48/e4_audit_listmode/solution/backproject.cpp" snippet="fix"}
```

The resolution of 2^−32^ per addition is far below single precision's for these values, and the
fixed-point image is also more accurate than the floating-point one: summing thousands of additions
in single precision left 852 pixels beyond 10^−5^ of the largest, against none in fixed point
(`counts.txt`). The second is a bound check written against the linear index instead of the row and
the column: a step at column −1 of one row lands at the last pixel of the row before, inside the
image, where no memory checker sees it. The worst pixel was wrong by 1.8% of the largest, and the
agent's test, which compared total activity, passed.

::: box-mistakes
- **A tolerance chosen after the fact.** Derive it from the rounding before the port, and write it
  in the requirement.
- **A silent fallback to the CPU.** Refuse and say why; record the device a result came from.
- **The same expression, different bits.** Fused multiply-adds and fast-math options change the last
  bits; the tolerance must allow it, or the build must forbid them.
- **Copies inside the iterations.** Keep the data on the device; count the bytes.
- **Floating-point atomics in a result that must be reproducible.** Use a gather, or fixed point.
- **A bound check on the linear index of a 2-D array.** Check each coordinate.
:::

::: box-askteam
1. Which of our reconstructions run on a GPU, and does each have a CPU path its tests compare with?
2. Must our images be the same bits in every run? Is that written in a requirement, and tested?
3. Which of our GPU kernels use floating-point atomics, and are they in a path whose results must be
   reproducible?
4. Where do our tolerances come from: an analysis, or the first value that passed?
5. How many bytes does a reconstruction copy between the host and the device, and has anyone
   counted?
6. When did the device tests last run on a device, which one, with which driver?
7. Is our backprojector the exact adjoint of our forward projector? Which test says so?
:::

## When a GPU belongs in the product

MiniDAQ keeps its GPU path in the reconstruction tool, outside the acquisition product, and
optional. A team that considers moving a computation onto a GPU inside a medical device weighs more
than speed, and the decision belongs in an architecture decision record with its alternatives.

*Need.* What throughput is required, and does a CPU path meet it? Chapter 46's measurements put a
whole OSEM of MiniDAQ's sinogram at 0.12 s on four cores. A requirement met by the CPU does not need
a GPU; one met only by a GPU names the device class it needs.

*Validation.* A GPU's results differ from the CPU's in the last bits, and from one GPU generation to
the next. The verification must say what equivalence means and test it on the devices the product
supports, each time one of them changes. The CPU path and its oracle tests are what make that
affordable.

*Software of unknown provenance.* The driver and the CUDA runtime join the SOUP list with their
versions, their anomaly lists and their update policy (Chapter 16). A driver update on a deployed
system is then a change to the device's software configuration.

*Supply.* GPU models are sold for a few years. A device that needs a specific GPU needs a plan for
when it is no longer available, and a verification of its successor.

*Failure.* What happens when the GPU is absent, fails, or runs out of memory? MiniDAQ's projector
refuses with a clear error; a product would need a defined behavior, and possibly the CPU path as
the fallback, with its own requirement for the time it may take.

None of this forbids a GPU. It makes the GPU a design decision with a record, rather than an
optimization that arrived in a pull request.

## What this leaves out

Three dimensions, where the image is a volume and the lines are oblique: the same kernels with a
third index and more memory. Other projectors: Siddon's exact path lengths, the distance-driven
projector, and projectors that model the detector's response. Texture memory, whose hardware
interpolation is fast and only 8 bits precise in its fraction. Several GPUs, and a reconstruction
split across them. Libraries such as cuBLAS for the linear algebra around a projector, and
frameworks that write the projector in a higher-level language. The further reading has each.

## Exercises {.unnumbered}

The kernels of Exercises 48.1, 48.2 and 48.4 run on Chapter 47's emulator over the geometry of
`exercises/ch48/common/joseph.hpp`, a parallel-beam sinogram of 60 views of 91 bins through 64 × 64
pixels, with its CPU oracles. Exercise 48.3 is Python.

**Exercise 48.1 (E): The forward projection as a kernel.** *Goal:* write Joseph's forward projection
as a ray-driven kernel with one thread per line and the bits of the CPU's projection. *Starter:*
`exercises/ch48/e1_forward_gpu/starter/forward.cpp`, with one thread per view. *Acceptance:*
`tests/test_forward.cpp` passes: the oracle's bits in blocks of 64, 128 and 256, no atomics, clean
checks; one thread per line, rounded up to a block, and one store per line. *Time:* 45 minutes.

**Exercise 48.2 (H): The backprojection as a gather, the exact adjoint.** *Goal:* write the
backprojection as a voxel-driven kernel that gives each line exactly the weight its forward walk
gives the pixel. *Starter:* `exercises/ch48/e2_voxel_back/starter/back.cpp`, the pixel-driven
backprojector. *Acceptance:* `tests/test_back.cpp` passes: the dot-product test to 10^−5^; the CPU's
scatter to 10^−5^ of its largest pixel, without atomics; the same bits for three block sizes. Then
answer in `NOTES.md` why OSEM needs the exact adjoint. *Time:* 2.5 hours.

**Exercise 48.3 (M): OSEM with the image on the device.** *Goal:* port OSEM so that the sinogram
crosses the bus once, the image stays on the device, and the copies do not grow with the iterations.
*Starter:* `exercises/ch48/e3_osem_on_device/starter/osem.py`, which projects on the device and
computes the rest on the host. *Acceptance:* `tests/test_osem.py` passes: the host's image to
10^−12^; the sinogram's bytes in and the image's out; the same copies for 1 and 10 iterations.
*Time:* 60 minutes.

**Exercise 48.4 (A): Review an agent's list-mode backprojection.** *Goal:* review a GPU kernel for
the list-mode backprojection with time of flight that a coding agent wrote, find what is wrong with
it and with its test, and correct it. *Starter:* `exercises/ch48/e4_audit_listmode/starter/`, with
the agent's task and summary in `AGENT_CHANGE.md`. *Acceptance:* `tests/test_backproject.cpp`
passes: the agent's test of the total; every pixel the CPU's to 10^−5^ of the largest for sources at
the center and near the edges, with clean checks; ten runs with the bits of the first. Write the
review in `NOTES.md`. *Time:* 2 hours.

## MiniDAQ milestone: the GPU projector, with the CPU as its oracle {.unnumbered}

::: box-milestone
**Goal.** The reconstruction tool has a GPU projector behind `JosephProjector`'s interface, whose
kernels run on the CPU in every build and on a CUDA device in a build with `MINIDAQ_BUILD_CUDA=ON`,
tested against the C++ projector. **Start:** tag `ch47`. **End:** tag `ch48`.
:::

1. Under CR-0040, add `recon/include/recon/kernels.hpp`: the geometry as `kernels::Lines`,
   `crossing()`, `forward_line()` and the gather `back_pixel()`, with the families of
   `recon/src/gpu_geometry.hpp`.
2. Add `recon::GpuProjector` (`recon/include/recon/gpu_projector.hpp`,
   `recon/src/gpu_projector.cpp`), its CPU path, and its CUDA path in `recon/cuda/gpu_projector.cu`
   behind the bridge of `recon/src/cuda_bridge.hpp`.
3. Add the module `recon_cuda` and the adapter of its test.
4. Add the tests of SRS-REC-011 to SRS-REC-015 to `recon_tests`, the device tests with
   the label `gpu`, and the test `recon.cuda_module`.
5. Run `measurements/part12/ch48/run.sh`, and add Exercises 48.1 to 48.4.

**Definition of done.** `recon_tests` and `recon.cuda_module` pass in the default build; the `cuda`
workflow builds the CUDA path, runs the tests and records the device tests as skipped; a mutation
that narrows the gather's window fails the backprojection and OSEM tests; the requirements are
in the SRS, under CR-0040; every starter of the chapter fails. Tag `ch48`.

## Check yourself {.unnumbered}

1. Why is the forward projection ray-driven and the backprojection voxel-driven in MiniDAQ's GPU
   projector?
2. What makes a scatter with floating-point atomics give a different image in each run?
3. Why must the gather call the same `crossing()` as the forward walk, rather than an equivalent
   formula?
4. What are the families of a view, and why does MiniDAQ's sinogram need them?
5. State the dot-product test, and what it showed for the pixel-driven backprojector.
6. What does OSEM lose with an unmatched backprojector, and where can it settle?
7. Why does the projector refuse `Device::cuda` without a device instead of running on the CPU?
8. Derive the tolerance of SRS-REC-011 in single precision.
9. Why was the gather ten times slower than the scatter on the CPU, and why is it still the right
   choice on a GPU?
10. How many bytes did OSEM on the device save for MiniDAQ's size, and what did it keep on the
    device?
11. How does fixed point make an atomic scatter reproducible, and what limits its resolution?
12. What would you need before moving a computation of the acquisition product onto a GPU?

## Summary {.unnumbered}

- MiniDAQ's GPU projector computes the forward projection ray-driven, one thread per line, and the
  backprojection as a voxel-driven gather, one thread per pixel, without atomics.
- The gather is the exact adjoint because it computes each weight with the forward walk's own
  `crossing()`; families of lines of one angle, sorted by *s*, let a binary search find the few
  lines per pixel.
- The kernels are written once and run on the CPU in every build; the C++ projector is their oracle.
- `recon::GpuProjector` has `JosephProjector`'s interface, chooses the device at run time and
  refuses one it does not have.
- Proposed requirements SRS-REC-011 to SRS-REC-015 give tolerances from the rounding (2n × 2^−24^
  single, the bound of a line's additions and the tests' tolerance, not a worst case for every image; 10^−12^ double) and require the same bits in every run; the CPU path met them with 1.0 × 10^−6^
  and 1.7 × 10^−6^.
- On the CPU, the gather was ten times slower than the scatter; no GPU was available, and the book
  reports no GPU times.
- Keeping OSEM's arrays on the device cut the copies 35 times for MiniDAQ's size.
- A list-mode scatter has no gather; fixed-point integer atomics make it reproducible and more
  accurate.
- A GPU in a product is an architecture decision: need, validation, SOUP, supply and failure.

## Further reading {.unnumbered}

- P. M. Joseph, "An improved algorithm for reprojecting rays through pixel images", *IEEE
  Transactions on Medical Imaging* 1(3), 1982.
- R. L. Siddon, "Fast calculation of the exact radiological path for a three-dimensional CT array",
  *Medical Physics* 12(2), 1985.
- B. De Man and S. Basu, "Distance-driven projection and backprojection in three dimensions",
  *Physics in Medicine and Biology* 49(11), 2004.
- G. L. Zeng and G. T. Gullberg, "Unmatched projector/backprojector pairs in an iterative
  reconstruction algorithm", *IEEE Transactions on Medical Imaging* 19(5), 2000.
- H. M. Hudson and R. S. Larkin, "Accelerated image reconstruction using ordered subsets of
  projection data", *IEEE Transactions on Medical Imaging* 13(4), 1994.
- G. Pratx and L. Xing, "GPU computing in medical physics: a review", *Medical Physics* 38(5), 2011.
- P. Després and X. Jia, "A review of GPU-based medical image reconstruction", *Physica Medica* 42,
  2017.
- NVIDIA, *CUDA C++ Programming Guide*, at docs.nvidia.com: floating-point accuracy, and atomic
  functions.
- CR-0040, `recon/include/recon/kernels.hpp` and `measurements/part12/ch48/` in the repository.
