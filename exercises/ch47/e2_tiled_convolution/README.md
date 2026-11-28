# Exercise 47.2 (M): A convolution with a tile in shared memory

**Goal.** Smooth a signal with a 9-tap kernel on the GPU's model, reading each input from global
memory about once instead of nine times, with the same bits as the CPU.

**Time.** 90 minutes.

**What to write** (`convolve.cpp`): `convolve(x, w, y, threads)`. A block loads the tile of
`block_dim() + 2 kRadius` values of x that its outputs need (zeros outside x) and the 9 weights
into shared memory, waits for the whole block, and each thread sums its 9 products from there, in
the order j = -4 .. 4.

**Starter.** `starter/convolve.cpp` reads its 9 inputs from global memory in each thread.

**Acceptance** (`tests/test_convolve.cpp`):
- y has the bits of the CPU's convolution for 1,000, 1, 7, 256 and 1,023 values in blocks of 128,
  32, 32, 64 and 256 threads, and the checks find nothing.
- 4,096 values in blocks of 128 read x at most 4,096 + 32 x 8 = 4,352 times.

**Then, by hand** (`NOTES.md`): what does racecheck report without the barrier? How many global
reads does a tile save for a radius of 4 and blocks of 128, and why does it matter less on a GPU
with a large cache?
