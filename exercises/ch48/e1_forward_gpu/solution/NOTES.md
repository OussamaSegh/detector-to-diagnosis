# Exercise 48.1: notes

- One thread per line writes only its own element of the sinogram: no atomics, no barrier, and
  the threads past the last line return before doing anything.
- The sum runs over the steps in the oracle's order, so the bits agree. On a GPU, nvcc would
  contract `sum + a * b` into a fused multiply-add and change the last bits: the product's tests
  compare to a tolerance (10^-5 of the largest value in single precision) for that reason.
- The reads are not coalesced for every view: neighboring lines of a view read neighboring
  pixels at each step when the view is stepped along x, and pixels a row apart otherwise.
- The starter's copy of the image per thread is what a CPU programmer might write; on a GPU each
  thread's copy would be in global memory, 16 KB per thread here.
