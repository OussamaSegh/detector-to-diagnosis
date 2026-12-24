# GPU reconstruction {#ch48}

::: box-why
OSEM spends nearly all its time in projections: the textbook case for a GPU. A team ported its
backprojector with atomic additions, and it was twenty times faster. The regression hash failed with
a new value every run, and the team relaxed the test to 0.1%. A month later two reconstructions of the
same data gave lesion uptakes that differed in the fourth digit. The team decides before the port
how close is close enough, and tests against the CPU code, its oracle, on every change.
:::

**Before you start.** Chapters 28, 29, 39, 46 and 47. No GPU is needed. Reading: about 1.5 hours.
Exercises: 6 hours. Milestone: 3 hours. If time is short, do Exercises 48.1 and 48.4.

## Two ways to parallelize a projection

Joseph's forward projection (Chapter 29) walks each line through the image, adding the two pixels it
passes between at each step. The backprojection walks the same lines with the same weights: it is
the exact transpose.

On a GPU the forward projection is one thread per line, each writing its own sinogram element: a
*ray-driven* kernel (Exercise 48.1). Written the same way, the backprojection is a *scatter*:
threads add into shared pixels with atomics, whose floating-point results change in the last bits on
every run. A *gather* instead gives one thread per pixel, which sums the lines that cross it in a
fixed order.

| | Ray-driven scatter | Voxel-driven gather |
|---|---|---|
| A thread computes | one line | one pixel |
| Writes | many pixels, shared | its own pixel |
| Needs | atomic additions | a search for the lines that cross the pixel |
| The same bits in every run | no, with floating-point atomics | yes |
| The exact adjoint of the forward walk | by construction | if it computes the same weights |

MiniDAQ's GPU projector uses the ray-driven kernel forward and the gather back.

::: box-mistakes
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
threads; on the GPU, a kernel calls them, one thread per line or pixel:

```{.cpp include="recon/src/gpu_projector.cpp" from="void cpu_forward(" to="=}"}
```

The whole file is `recon/src/gpu_projector.cpp`.

```{.cpp include="recon/cuda/gpu_projector.cu" from="__global__ void forward_kernel(" to="=}"}
```

The two paths share every line of arithmetic, but `nvcc` fuses multiply-adds where the x86-64 host
compiler does not, so they agree to rounding, not to the bit. `JosephProjector` (Chapter 29) is the
independent reference.
The whole file is `recon/cuda/gpu_projector.cu`.

## The adjoint as a gather

A line's walk crosses a pixel at exactly one step. There it computes *f* = `crossing(line, step)`
and gives weights 1 − (*f* − ⌊*f*⌋) and *f* − ⌊*f*⌋ to the two pixels. The gather computes *f* with
the same function and gives the same weight. A formula equal on paper, such as the distance from
the pixel's center to the line, differs in the last bits. A pixel at a boundary then takes a weight
the walk gave its neighbor.

MiniDAQ's sinogram is *interleaved* (Chapter 28), with uneven bins. To find the few lines without
testing all of them, the projector groups each view's lines into *families* of one angle, sorted by
distance:

```{.cpp include="recon/src/gpu_geometry.hpp" snippet="families"}
```

Along a family *f* is monotonic, so a binary search finds the short run of lines within one pixel.
The window is widened by a margin, and `crossing()` decides each line in it:

```{.cpp include="recon/include/recon/kernels.hpp" from="const Real center = (x * g.cos_phi[l0])" to="sum += sino["}
```

Why the exact adjoint? The fixed point of MLEM, which OSEM approximates, is the maximum-likelihood
image only because the backprojection is the transpose of the projection it divides by. With another
backprojector *B*, the iterations may not converge, and where they settle they solve *B*(*m* / *Ax*) = *B***1**, a
different equation. The difference shows first at edges and in small hot regions.
The whole file is `recon/include/recon/kernels.hpp`.

The check is the *dot-product test*: ⟨*Ax*, *y*⟩ = ⟨*x*, *A*^T^*y*⟩ for any *x* and *y*. For
Exercise 48.2's geometry, the gather's two sides agreed to 1.4 × 10^−9^ relative in single
precision. The starter's pixel-driven backprojector was off by 2.2 × 10^−4^
(`measurements/part12/ch48/counts.txt`). A mutation tests the search window: at half its
width, the projector fails both the backprojection test and the OSEM test.

## Behind the projector's interface

The GPU projector implements `JosephProjector`'s interface, `forward` and `back`, so the tool's
Python OSEM and its tests do not change:

```{.cpp include="recon/include/recon/gpu_projector.hpp" from="class GpuProjector {" to="Precision precision = Precision::single);"}
```

The whole file is `recon/include/recon/gpu_projector.hpp`.

It holds three decisions:

- **The device is chosen at run time.** A CUDA build still runs on the CPU when asked or when no GPU
  exists.
- **No silent fallback.** A request for `Device::cuda` that cannot be met throws with the reason
  from `cuda_status()`. A user who asked for the GPU and got the CPU would record the wrong
  configuration.
- **Precision is a parameter.** Single by default, as a GPU computes; double for tests.

The C++ files include no CUDA header: the CUDA side, `recon/cuda/gpu_projector.cu`, is reached
through a bridge in `recon/src/cuda_bridge.hpp`, with stubs that report "built without CUDA". A RAII
class owns device memory, and the module `recon_cuda` gives the projector to Python with pybind11.
An adapter runs the tool's own tests on it unchanged:

```{.python include="recon/tests/test_recon_cuda.py" snippet="adapter"}
```

The kernels are templates on `float` or `double`. The geometry uses 32-bit indices, faster on a GPU:
at most 2^32^ − 1 lines and 65,535 pixels on a side, checked by the constructor (SRS-REC-015). Both
kernels launch blocks of 128 threads without shared memory or barriers, so the block size changes
speed, not results.

## Testing the GPU path

In every build, the tests compare the GPU projector with `recon::JosephProjector` on the CPU path.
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
random walk, to about 10^−6^, which is what was measured. It was 1.02 × 10^−6^ forward and
1.71 × 10^−6^ back in single, and about 4 × 10^−15^ in double
(`measurements/part12/ch48/cpu_path.txt`).

That count is a test's tolerance, not a worst case: it covers the additions, not the rounding of
`crossing()` itself. A review built an image of zeros and ones that differs by 1.25 times the
tolerance with no defect anywhere (`measurements/mdq-pr-132/weights_rounding.txt`), and CR-0054
states the bound for what it is. An analysis guarantees only the operations it counts.

Records: MDQ-PR-131, MDQ-PR-132, CR-0053, CR-0054.

The third requirement is tested to the bit:

```{.cpp include="recon/tests/test_gpu_projector.cpp" from="p.forward(x, g.all(), f1, 1);" to="ASSERT_EQ(b, b1)"}
```

Tests that need a device are in `recon/tests/test_gpu_device.cpp`, labeled `gpu`, and report
themselves skipped without one. No GPU was available for this book's measurements.
The whole file is `recon/tests/test_gpu_projector.cpp`.

::: box-regulated
A GPU path added to a validated tool changes its arithmetic and is verified as such: "the same
result" defined from a rounding analysis, the existing implementation kept as the oracle, the
comparison run on every change, and the device, driver and CUDA version recorded. Whether the image
must be the same in every run decides whether the backprojection may use atomics.
:::

## What it costs, on a CPU

On the book's machine, MiniDAQ's sinogram (`cpu_path.txt`, median of 7 runs, OSEM 4 × 8):

| Projector | Threads | Forward (ms) | Back (ms) | OSEM (s) |
|---|---:|---:|---:|---:|
| `recon_cpp`, double | 1 | 30.3 | 31.6 | 0.290 |
| `recon_cpp`, double | 4 | 8.4 | 8.3 | 0.122 |
| GPU kernels on the CPU, single | 1 | 45.6 | 313.3 | 2.543 |
| GPU kernels on the CPU, single | 4 | 14.9 | 90.1 | 0.714 |

On one CPU thread the gather is ten times slower than the scatter: a binary search per pixel costs
more than walking each line once. On a CPU the scatter with an image per thread wins (Chapter 46).
On a GPU an image per thread is impossible, and the gather's extra arithmetic buys the absence of
atomics. Before timing the kernels on a GPU, run `recon_gpu_tests`, and the CTest test
`recon.cuda_module` with `MINIDAQ_RECON_CUDA_DEVICE=cuda`, which check the results against the CPU
projector. Record the device and driver with the times.

## When the GPU disagrees

Debug from the cheapest place outward:

::: {.box-steps #steps-ch48 title="On the job: debug a GPU result that disagrees"}
1. **Try the CPU path.** If the kernels are wrong there, the debugger and sanitizers of Chapter 21
   find it.
2. **Make the problem smaller.** Shrink until one line or pixel shows the difference, and print its
   `crossing()` values.
3. **Check the precision.** If double agrees and single does not, question the tolerance, not the
   logic.
4. **Go to the device**, with `compute-sanitizer` on the device tests.
:::

## OSEM on the device

Every call to the GPU projector copies its input in and its result out: 64 round trips in the iterations
of OSEM 4 × 8. Exercise 48.3 keeps the arrays on the device:

```{.python include="exercises/ch48/e3_osem_on_device/solution/osem.py" snippet="osem"}
```

The first port copies 8,383,488 bytes; the OSEM on the device copies 239,872, 35 times fewer
(`measurements/part12/ch48/counts.txt`). MiniDAQ keeps the projector's interface for now; an OSEM on
device arrays would be a later change with its own requirement.

## List mode and time of flight

A list-mode reconstruction with time of flight (Chapter 39) backprojects millions of events, too
many for a gather. The kernel is a scatter with atomics. Exercise 48.4 has two defects in an agent's
version:

- **Not reproducible.** Floating-point atomics made all 10 runs differ. The remedy is fixed point.
  Scale each weight by 2^32^, add as 64-bit integer atomics, whose result does not depend on order,
  and convert once at the end. It was also more accurate. The agent's version, with both defects,
  had 852 pixels off by more than 10^−5^ (115 of them in the first or last column); the corrected
  one had none. The corrected walk adds each scaled weight as an integer:

  ```{.cpp include="exercises/ch48/e4_audit_listmode/solution/backproject.cpp" from="const Walk w = walk(" to="std::llround("}
  ```

  The whole file is `exercises/ch48/e4_audit_listmode/solution/backproject.cpp`.

- **A bound check on the linear index.** A step at column −1 lands on the last pixel of the row
  before, where no memory checker sees it. The worst pixel was off by 1.8%, and the agent's test of
  total activity passed.

::: box-mistakes
- **A tolerance chosen after the fact.** Derive it before the port and write it in the requirement.
- **Copies inside the iterations.** Keep the data on the device; count the bytes.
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
- **Validation.** Results differ between CPU, GPU and GPU generations; verification defines
  equivalence on every supported device.
- **SOUP.** The driver and CUDA runtime join the SOUP list; a driver update is a configuration
  change (Chapter 16).
- **Supply.** GPU models are sold for a few years; plan for the successor.
- **Failure.** Define what happens when the GPU is absent, fails or runs out of memory.

None of this forbids a GPU; it makes the GPU a recorded design decision, not an optimization that
arrived in a pull request.

## Exercises {.unnumbered}

Exercises 48.1, 48.2 and 48.4 run on Chapter 47's emulator, with the CPU oracles and geometry of
`exercises/ch48/common/joseph.hpp` (60 views of 91 bins, 64 × 64 pixels). Exercise 48.3 is Python.

**Exercise 48.1 (E): The forward projection as a kernel.** *Goal:* write Joseph's forward projection
as a ray-driven kernel with one thread per line and the bits of the CPU's projection. *Time:* 45
minutes. Files: `exercises/ch48/e1_forward_gpu/`.

**Exercise 48.2 (H): The backprojection as a gather, the exact adjoint.** *Goal:* write the
backprojection as a voxel-driven kernel that gives each line exactly the weight its forward walk
gives the pixel. *Time:* 2.5 hours. Files:
`exercises/ch48/e2_voxel_back/`.

**Exercise 48.3 (M): OSEM with the image on the device.** *Goal:* port OSEM so that the sinogram
crosses the bus once, the image stays on the device, and the copies do not grow with the iterations.
*Time:* 60 minutes. Files:
`exercises/ch48/e3_osem_on_device/`.

**Exercise 48.4 (A): Review an agent's list-mode backprojection.** *Goal:* review an agent's GPU
kernel for the list-mode backprojection with time of flight, find what is wrong with it and with
its test, and correct it. *Time:* 2 hours. Files:
`exercises/ch48/e4_audit_listmode/`.

## MiniDAQ milestone: the GPU projector, with the CPU as its oracle {.unnumbered}

::: box-milestone
**Goal.** The reconstruction tool has a GPU projector behind `JosephProjector`'s interface, tested
against the C++ projector. Its kernels run on the CPU in every build, and on a CUDA device in a build
with `MINIDAQ_BUILD_CUDA=ON`. **Start:** tag `ch47`. **End:** tag `ch48`.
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

**Definition of done.** `recon_tests` and `recon.cuda_module` pass in the default build. The `cuda`
workflow builds the CUDA path, runs the tests and records the device tests as skipped. Narrowing the
gather's window fails the backprojection and OSEM tests. The requirements are in the SRS under
CR-0040, and every starter fails. Tag `ch48`.

## Summary {.unnumbered}

- MiniDAQ's GPU projector projects forward ray-driven, one thread per line, and backprojects as a
  voxel-driven gather, one thread per pixel, without atomics. It is the exact adjoint because it
  computes each weight with the forward walk's own `crossing()`.
- The kernels are written once and run on the CPU in every build, with the C++ projector as their
  oracle. `recon::GpuProjector` chooses the device at run time and refuses one it does not have.
- SRS-REC-011 to SRS-REC-015 give tolerances from the rounding and require the same bits in every
  run. The tolerance is 2n × 2^−24^ in single, a test's tolerance and not a worst case, and 10^−12^
  in double. The CPU path met them with 1.0 × 10^−6^ and 1.7 × 10^−6^.
- On the CPU the gather was ten times slower than the scatter, and the book reports no GPU times.
  Keeping OSEM's arrays on the device cut the copies 35 times; fixed-point integer atomics make a
  list-mode scatter reproducible and more accurate.
- A GPU in a product is an architecture decision: need, validation, SOUP, supply and failure. Three
  dimensions, Siddon's and distance-driven projectors, texture memory, several GPUs and cuBLAS are
  left out. The further reading covers Siddon's and distance-driven projectors.

## Further reading {.unnumbered}

- P. M. Joseph, "An improved algorithm for reprojecting rays through pixel images", *IEEE
  Transactions on Medical Imaging* 1(3), 1982.
- R. L. Siddon, "Fast calculation of the exact radiological path for a three-dimensional CT array",
  *Medical Physics* 12(2), 1985.
- B. De Man and S. Basu, "Distance-driven projection and backprojection in three dimensions",
  *Physics in Medicine and Biology* 49(11), 2004.
- G. L. Zeng and G. T. Gullberg, "Unmatched projector/backprojector pairs in an iterative
  reconstruction algorithm", *IEEE Transactions on Medical Imaging* 19(5), 2000.
