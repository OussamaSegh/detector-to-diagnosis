# GPU reconstruction {#ch48}

::: box-why
OSEM spends nearly all its time in the forward projection and the backprojection, millions of
independent sums: the textbook case for a GPU. Moving them is also a lesson in changing a regulated
tool's arithmetic. The GPU's image is not the CPU's to the bit, so the team says before the port how
close is close enough, keeps the CPU code as the oracle, and tests against it on every change, even
on machines without a GPU.
:::

**A day in the life.** A team ports its backprojector to a GPU: one thread per line, atomic
additions into the pixels. It is twenty times faster, and the regression hash fails on every run
with a new value. The team relaxes the test to 0.1%. A month later, two reconstructions of the same
data give lesion uptakes that differ in the fourth digit. Nobody had decided whether the tool must
give the same image twice; the atomics decided for them.

**Before you start.** Chapters 28, 29, 39, 46 and 47. No GPU is needed. Reading: about 1.5 hours.
Exercises: 6 hours. Milestone: 3 hours. If time is short, do Exercises 48.1 and 48.4.

## Two ways to parallelize a projection

Joseph's forward projection (Chapter 29) walks each line through the image and adds the two pixels
it passes between at each step. The backprojection walks the same lines with the same weights, so
the two are exact transposes.

On a GPU the forward projection is one thread per line, each writing its own sinogram element: a
*ray-driven* kernel (Exercise 48.1). The backprojection written the same way is a *scatter*: threads
add into pixels other threads also cross, so the additions must be atomic, and floating-point atomics
change the image's last bits on every run. The alternative is a *gather*: one thread per pixel,
finding the lines that cross it and summing them in its own fixed order.

| | Ray-driven scatter | Voxel-driven gather |
|---|---|---|
| A thread computes | one line | one pixel |
| Writes | many pixels, shared | its own pixel |
| Needs | atomic additions | a search for the lines that cross the pixel |
| The same bits in every run | no, with floating-point atomics | yes |
| The exact adjoint of the forward walk | by construction | if it computes the same weights |

MiniDAQ's GPU projector uses the ray-driven kernel forward and the gather back.

::: box-mistakes
- **Porting the scatter with atomics**, and finding later that the image is not reproducible.
  Decide first whether it must be.
- **An "equivalent" backprojector.** The pixel-driven backprojector is a smooth, fast gather, and
  not the transpose of Joseph's projection. OSEM with an unmatched pair may not converge.
- **Too few threads.** One thread per view is 192 threads: the starter of Exercise 48.1.
:::

## Kernels written once

The kernels live in one header, `recon/include/recon/kernels.hpp`, that both the host compiler and
`nvcc` compile. A macro marks the functions `__host__ __device__` under `nvcc`:

```cpp
#if defined(__CUDACC__)
#define RECON_HD __host__ __device__
#else
#define RECON_HD
#endif
```

The geometry is a structure of pointers, so it describes host arrays and their device copies alike:

```{.cpp include="recon/include/recon/kernels.hpp" snippet="lines"}
```

Where a line crosses the image is one function, `crossing()`:

```{.cpp include="recon/include/recon/kernels.hpp" snippet="crossing"}
```

The forward projection of one line is Chapter 29's walk:

```{.cpp include="recon/include/recon/kernels.hpp" snippet="forward"}
```

On the CPU, `recon::GpuProjector` runs these functions in a loop split into fixed chunks over
threads; on the GPU, a kernel calls the same functions, one thread per line or pixel:

```{.cpp include="recon/src/gpu_projector.cpp" snippet="cpu-path"}
```

```{.cpp include="recon/cuda/gpu_projector.cu" snippet="kernels"}
```

The two paths share every line of arithmetic, but `nvcc` fuses multiply-adds where the x86-64 host
compiler does not, so they agree to rounding, not to the bit. The CPU path tests the kernels' logic;
its results are compared with `JosephProjector`, the independent reference since Chapter 29.

## The adjoint as a gather

A pixel is crossed by a line's walk at exactly one step. At that step the walk computes *f* =
`crossing(line, step)` and gives weights 1 − (*f* − ⌊*f*⌋) and *f* − ⌊*f*⌋ to the two pixels.
The gather computes *f* with the same function and gives the same weight. A formula equal on paper,
such as the distance from the pixel's center to the line, differs in the last bits, and a pixel at a
boundary then takes a weight the walk gave its neighbor.

The remaining problem is finding the few lines without testing all of them. MiniDAQ's sinogram is
*interleaved* (Chapter 28) and its bins are not evenly spaced, so when the projector is built, each
view's lines are grouped into *families* of one angle, sorted by distance:

```{.cpp include="recon/src/gpu_geometry.hpp" snippet="families"}
```

Along a family, *f* is monotonic, so a binary search finds the short run of lines within one pixel.
The window is widened by a margin, and `crossing()` decides each line in it:

```{.cpp include="recon/include/recon/kernels.hpp" snippet="back"}
```

Why the exact adjoint? OSEM's fixed point is the maximum-likelihood image only because the
backprojection is the transpose of the projection it divides by. With another backprojector *B*,
the iterations may not converge, and where they settle they solve *B*(*m* / *Ax*) = *B***1**, a
different equation. The difference shows first at edges and in small hot regions.

The test is the *dot-product test*: ⟨*Ax*, *y*⟩ = ⟨*x*, *A*^T^*y*⟩ for any *x* and *y*. For
Exercise 48.2's geometry, the gather's two sides agreed to 1.4 × 10^−9^ relative in single
precision; the starter's pixel-driven backprojector was off by 2.2 × 10^−4^
(`measurements/part12/ch48/counts.txt`). The margin is tested by mutation: halved, it fails both the
backprojection test and the OSEM test.

## Behind the projector's interface

The tool's Python OSEM calls a projector through `forward` and `back`. The GPU projector implements
the same interface as `JosephProjector`, so OSEM and its tests do not change:

```{.cpp include="recon/include/recon/gpu_projector.hpp" snippet="api"}
```

Three decisions are in it:

- **The device is chosen at run time.** A CUDA build still runs on the CPU when asked or when no GPU
  exists.
- **No silent fallback.** A request for `Device::cuda` that cannot be met throws with the reason
  from `cuda_status()`. A user who asked for the GPU and got the CPU would record the wrong
  configuration.
- **Precision is a parameter.** Single by default, as a GPU computes; double for tests.

The C++ files include no CUDA header. The CUDA side, `recon/cuda/gpu_projector.cu`, is reached
through a bridge in `recon/src/cuda_bridge.hpp`; without CUDA, stubs report "built without CUDA".
Every runtime call goes through one check that throws, device memory is owned by a small RAII class,
and the geometry is copied to the device once. The module `recon_cuda` gives the projector to
Python with pybind11, and an adapter lets the tool's own tests run on it unchanged:

```{.python include="recon/tests/test_recon_cuda.py" snippet="adapter"}
```

The kernels are templates on `float` or `double`; the caller's arrays are always `double` and are
converted on the way in and out. The geometry uses 32-bit indices, which a GPU computes faster: at
most 2^32^ − 1 lines and 65,535 pixels on a side, checked by the constructor (SRS-REC-015). Both
kernels launch blocks of 128 threads; neither uses shared memory or barriers, so the block size
changes speed, not results. A subset launches only its own lines forward; the backprojection loops
over the selected views per pixel.

## Testing the GPU path

The tests compare the GPU projector with `recon::JosephProjector` on the CPU path in every build.
Five requirements (CR-0040) state what they check:

| Requirement | The GPU projector |
|---|---|
| SRS-REC-011 | forward projection within 2n × 2^−24^ (single, n pixels wide), 10^−12^ (double) of `recon_cpp`'s peak |
| SRS-REC-012 | backprojection within the same, and the adjoint by the dot-product test |
| SRS-REC-013 | the same bits for every thread count and in every run |
| SRS-REC-014 | OSEM, 10 iterations of 4 subsets, within 10^−3^ of the image with `recon_cpp` |
| SRS-REC-015 | refuses what it cannot hold and a device it does not have, and says which |

The tolerances come from counting the arithmetic. A line across MiniDAQ's 128-pixel image is a
single-precision sum of 256 roundings of about 6 × 10^−8^ each. If all go the same way, the sum is
within 256 × 6 × 10^−8^ ≈ 1.5 × 10^−5^, which is 2n × 2^−24^. Roundings of either sign add like a
random walk, to about 10^−6^, and that is what was measured: 1.02 × 10^−6^ forward and
1.71 × 10^−6^ back in single, about 4 × 10^−15^ in double
(`measurements/part12/ch48/cpu_path.txt`).

That count is a test's tolerance, not a worst case. It covers the additions but not the rounding of
`crossing()` itself, which shifts each weight slightly. A review built an image of zeros and ones,
chosen against one line's rounded weights, that differs by 1.25 times the tolerance with no defect
anywhere (`measurements/mdq-pr-132/weights_rounding.txt`). CR-0054 states the bound for what it
is. Records: MDQ-PR-131, MDQ-PR-132, CR-0053, CR-0054. The lesson: an analysis guarantees only the
operations it counts, so list them all before you call a number a worst case.

The third requirement is tested to the bit:

```{.cpp include="recon/tests/test_gpu_projector.cpp" snippet="same-bits"}
```

Tests that need a device are in `recon/tests/test_gpu_device.cpp`, labeled `gpu`, and report
themselves skipped without one. No GPU was available for this book's measurements.

::: box-regulated
A GPU path added to a validated tool changes its arithmetic and is verified as such: define "the
same result" from an analysis of the rounding, keep the existing implementation as the oracle, run
the comparison on every change, and record the device, driver and CUDA version. Decide before the
port whether the image must be the same in every run, because that decides whether the
backprojection may use atomics.
:::

## What it costs, on a CPU

On the book's machine, MiniDAQ's sinogram (`cpu_path.txt`, median of 7 runs, OSEM 4 × 8):

| Projector | Threads | Forward (ms) | Back (ms) | OSEM (s) |
|---|---:|---:|---:|---:|
| `recon_cpp`, double | 1 | 30.3 | 31.6 | 0.290 |
| `recon_cpp`, double | 4 | 8.4 | 8.3 | 0.122 |
| GPU kernels on the CPU, single | 1 | 45.6 | 313.3 | 2.543 |
| GPU kernels on the CPU, single | 4 | 14.9 | 90.1 | 0.714 |

The gather is ten times slower than the scatter on one CPU thread: a binary search per pixel and
family costs more than walking each line once. On a CPU the scatter with an image per thread is the
better algorithm (Chapter 46). On a GPU, an image per thread is impossible, and the gather's extra
arithmetic buys the absence of atomics. An algorithm is chosen for a machine. To time the kernels on
a GPU, run `recon_gpu_tests` with `MINIDAQ_RECON_CUDA_DEVICE=cuda`, check the results against the
CPU path first, and record the device and driver with the times.

## When the GPU disagrees

Debug from the cheapest place outward:

1. **The CPU path.** If the kernels are wrong there, the debugger and sanitizers of Chapter 21 find
   it.
2. **A smaller problem.** Shrink until one line or pixel shows the difference, and print its
   `crossing()` values.
3. **The precision.** If double agrees and single does not, question the tolerance, not the logic.
4. **The device**, with `compute-sanitizer` on the device tests.

## OSEM on the device

Every call to the GPU projector copies its input in and its result out: 64 round trips for OSEM of
4 × 8. An OSEM whose arrays stay on the device copies the sinogram in once and the image out once.
Exercise 48.3 counts it:

```{.python include="exercises/ch48/e3_osem_on_device/solution/osem.py" snippet="osem"}
```

The first port copies 8,383,488 bytes; the OSEM on the device copies 239,872, 35 times fewer
(`measurements/part12/ch48/counts.txt`). MiniDAQ keeps the projector's interface for now; an OSEM on
device arrays would be a later change with its own requirement.

## List mode and time of flight

A list-mode reconstruction with time of flight (Chapter 39) backprojects millions of events, and a
pixel cannot search them all. The kernel is a scatter, one thread per event, with atomics. Exercise
48.4 asks you to find two defects in an agent's version:

- **Not reproducible.** Floating-point atomics made all 10 runs differ. The remedy is fixed point:
  scale each weight by 2^32^, add as 64-bit integer atomics, whose result does not depend on order,
  and convert once at the end. The fixed-point image was also more accurate: in single precision,
  852 pixels were off by more than 10^−5^, in fixed point none.

  ```{.cpp include="exercises/ch48/e4_audit_listmode/solution/backproject.cpp" snippet="fix"}
  ```

- **A bound check on the linear index.** A step at column −1 lands on the last pixel of the row
  before, where no memory checker sees it. The worst pixel was off by 1.8%, and the agent's test of
  total activity passed.

::: box-mistakes
- **A tolerance chosen after the fact.** Derive it before the port and write it in the requirement.
- **A silent fallback to the CPU.** Refuse and say why.
- **Copies inside the iterations.** Keep the data on the device; count the bytes.
- **Floating-point atomics in a result that must be reproducible.** Use a gather, or fixed point.
- **A bound check on the linear index of a 2-D array.** Check each coordinate.
:::

::: box-askteam
1. Which reconstructions run on a GPU, and does each have a CPU path its tests compare with?
2. Must our images be the same bits in every run? Which requirement says so?
3. When did the device tests last run on a device, and which one?
4. Is our backprojector the exact adjoint of our forward projector? Which test says so?
:::

## When a GPU belongs in the product

MiniDAQ keeps its GPU path in the reconstruction tool, outside the product. A team that moves a
computation onto a GPU inside a medical device records the decision in an architecture decision
record and weighs:

- **Need.** Does a CPU path meet the required throughput? A whole OSEM of MiniDAQ's sinogram takes
  0.12 s on four cores.
- **Validation.** Results differ between CPU and GPU and between GPU generations. The verification
  defines equivalence and repeats on every supported device.
- **SOUP.** The driver and CUDA runtime join the SOUP list; a driver update is a configuration
  change (Chapter 16).
- **Supply.** GPU models are sold for a few years; plan for the successor.
- **Failure.** Define what happens when the GPU is absent, fails or runs out of memory.

None of this forbids a GPU. It makes the GPU a design decision with a record, not an optimization
that arrived in a pull request.

## What this leaves out

Three dimensions, Siddon's and distance-driven projectors, texture memory, several GPUs and
libraries such as cuBLAS. The further reading covers them.

## Exercises {.unnumbered}

The kernels of Exercises 48.1, 48.2 and 48.4 run on Chapter 47's emulator over the geometry of
`exercises/ch48/common/joseph.hpp`, a parallel-beam sinogram of 60 views of 91 bins through 64 × 64
pixels, with its CPU oracles. Exercise 48.3 is Python.

**Exercise 48.1 (E): The forward projection as a kernel.** *Goal:* write Joseph's forward projection
as a ray-driven kernel with one thread per line and the bits of the CPU's projection. *Time:* 45
minutes. The starter, the acceptance tests and the hints are in `exercises/ch48/e1_forward_gpu/`.

**Exercise 48.2 (H): The backprojection as a gather, the exact adjoint.** *Goal:* write the
backprojection as a voxel-driven kernel that gives each line exactly the weight its forward walk
gives the pixel. *Time:* 2.5 hours. The starter, the acceptance tests and the hints are in
`exercises/ch48/e2_voxel_back/`.

**Exercise 48.3 (M): OSEM with the image on the device.** *Goal:* port OSEM so that the sinogram
crosses the bus once, the image stays on the device, and the copies do not grow with the iterations.
*Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch48/e3_osem_on_device/`.

**Exercise 48.4 (A): Review an agent's list-mode backprojection.** *Goal:* review a GPU kernel for
the list-mode backprojection with time of flight that a coding agent wrote, find what is wrong with
it and with its test, and correct it. *Time:* 2 hours. The starter, the acceptance tests and the
hints are in `exercises/ch48/e4_audit_listmode/`.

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

