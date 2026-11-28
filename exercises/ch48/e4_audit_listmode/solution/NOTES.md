# Exercise 48.4: the review

1. **Steps past the image's edge land in the next row (blocking).** The index `row * n + col` is
   checked as a whole: a step at column -1 of row r is pixel n - 1 of row r - 1, a step at
   column n is pixel 0 of row r + 1. Memcheck sees nothing, since the index is inside the image.
   Evidence: pixels of the first and last columns differ from the CPU's for every source,
   including the central one, whose lines of response cross the whole image; the worst by 1.8%
   of the largest pixel. Fix: check the row
   and the column each.
2. **The image changes from run to run (blocking).** `atomicAdd` on floats is safe and its order
   is the threads': the sum of one pixel's additions is rounded differently in each run.
   Evidence: all 10 runs differed from the first (`measurements/part12/ch48/counts.txt`). The
   sum in single precision of thousands of additions is also less accurate: 852 pixels were
   beyond 10^-5 of the largest, against none with the fixed point. The reconstruction tool's results must be
   the same bits for every run (SRS-REC-023, proposed). Fix: add in 64-bit fixed point with
   integer atomics, whose sum does not depend on the order, and convert once at the end; the
   resolution of 2^-32 per addition is far below single precision's for these values.
3. **The test could not see either (major).** A total hides a wrong distribution, a central
   source hides the edges, and one run hides the order. Fix: every pixel against the CPU,
   sources near the edges, repeated runs.

An alternative to the fixed point is to sort the events by pixel and reduce in a fixed order, or
to accumulate per block and add the blocks in order: both cost more memory or a sort. The
gather of Exercise 48.2 is not available for list-mode data: a pixel cannot find its events
without a search over all of them.
