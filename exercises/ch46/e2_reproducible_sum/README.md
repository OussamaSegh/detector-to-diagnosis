# Exercise 46.2 (M): A parallel sum with the same bits on any number of threads

**Goal.** Sum a million doubles on several threads so that the result does not depend on the
number of threads, not even in the last bit, and stays accurate when large values cancel.

**Time.** 90 minutes.

**What to write** (`sum.cpp`): `sum(values, threads)`. Cut the values into blocks of `kBlock`
(4096), whatever the number of threads; sum each block in order; add the blocks' sums in block
order. Use Neumaier's compensated summation for both.

**Starter.** `starter/sum.cpp` gives each thread a contiguous share, `values.size() / threads`
values, sums each share in a double, and adds the shares.

**Acceptance** (`tests/test_sum.cpp`):
- The sum of 1,000,003 values of both signs from 1e-3 to 1e3 has the same bits for 0 to 16
  threads.
- 1e16, then a thousand ones, then -1e16 sum to exactly 1000 on 1, 2 and 4 threads.
- Values that are exact in binary sum exactly; an empty input sums to 0.

**Then, by hand** (`NOTES.md`):
1. How large is the difference between the starter's results on 1 and 4 threads, in units in
   the last place? Why does it come from the shares, not from the threads?
2. What does the block size trade? What happens to the bits if a later version changes it?
3. A requirement of the reconstruction tool says "the same result for any thread count within
   1e-12 relative" (SRS-REC-006). When would you ask for the same bits instead, and what does it
   cost?
