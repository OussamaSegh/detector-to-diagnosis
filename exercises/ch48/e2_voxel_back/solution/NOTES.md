# Exercise 48.2: notes

- The scatter, `back_cpu`, is the adjoint by construction: it walks each line as the forward
  projection does and adds into the pixels the forward projection read. On a GPU it needs one
  atomic per step, two lines can add into one pixel, and with floating-point atomics the bits
  change from run to run.
- The gather computes the same weights from the pixel's side. The only way to get exactly the
  same weights is the same function with the same inputs: `crossing()` for the same line and
  step. A formula that is equal on paper (the distance from the pixel's center to the line)
  differs in the last bits, and a pixel at a boundary then gets a weight from a line the forward
  walk gave to its neighbor.
- The window comes from inverting f, which is linear in s for a view; widening it by a bin
  each way costs a few more calls to `crossing()` and makes the result independent of how the
  inversion rounds. A pixel reads 1.80 lines per view on average here, and the starter 2.00
  (`measurements/part12/ch48/counts.txt`); the solution's dot-product test agrees to 1.4e-9,
  the starter's is off by 2.2e-4.
- OSEM's update multiplies by `A^T (m / A x) / A^T 1`. With a backprojector B that is not A's
  transpose, the fixed point is that of a different problem: the image converges to a solution
  of `B (m / A x) = B 1`, which is not the maximum-likelihood image of the data.
- Product: `recon/include/recon/kernels.hpp`, `back_pixel`, does the same for MiniDAQ's
  interleaved sinogram, whose two angles per view and non-uniform s need the families and a
  binary search instead of a formula.
