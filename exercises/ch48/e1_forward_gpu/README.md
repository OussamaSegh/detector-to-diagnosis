# Exercise 48.1 (E): The forward projection as a kernel

**Goal.** Write Joseph's forward projection as a ray-driven kernel, one thread per line of the
sinogram, with the bits of the CPU's projection.

**Time.** 45 minutes.

**What to write** (`forward.cpp`): `forward(g, image, sino, threads)`. Thread `l` of the grid
computes line `l = view * bins + bin`: it walks the n steps of the line, sums the two pixels of
each step with the weights `1 - frac` and `frac` in the order of `ex::forward_line`, and stores
the sum times the step's length. The grid covers every line.

**Starter.** `starter/forward.cpp` uses one thread per view, which walks its 91 lines in turn
from a private copy of the image: 60 threads for a device built for tens of thousands.

**Acceptance** (`tests/test_forward.cpp`): the sinogram has the bits of `ex::forward_cpu` in
blocks of 64, 128 and 256, with no atomic and clean checks; the launch has one thread per line,
rounded up to a whole block, and stores each line once.

The geometry and the oracles are in `../common/joseph.hpp`; the product's kernel is
`recon/include/recon/kernels.hpp`, `forward_line`.
