# Exercise 47.1 (E): An energy histogram with shared memory

**Goal.** Histogram the 12-bit energies of a list of single events into 64 channels on the GPU's
model, so that global memory sees one atomic addition per channel per block, not one per event.

**Time.** 60 minutes.

**What to write** (`histogram.cpp`): `histogram(energies, bins, blocks, threads)`. Each block
zeroes a histogram in its shared memory (`t.shared<std::uint32_t>(kBins)`), waits, counts its
energies into it with `atomic_add` in a grid-stride loop, waits, and adds each non-empty channel
to `bins` with one global `atomic_add`.

**Starter.** `starter/histogram.cpp` adds every energy to `bins` with a global atomic. It is
correct, and on a GPU every one of those additions contends for 64 addresses.

**Acceptance** (`tests/test_histogram.cpp`):
- The histogram is exact for 50,000, 12,345, 1 and 4,000 energies on grids of 8 x 128, 3 x 96,
  1 x 32 and 20 x 256 threads, and the checks find no race, no access out of bounds and no
  divergent barrier.
- 50,000 energies on 8 x 128 threads make at most 512 global atomics.
- An empty input adds nothing.
- An energy above 12 bits is counted in the last bin, without an access out of bounds.

**Then, by hand** (`NOTES.md`): why are the two barriers needed, and what would racecheck report
without each? What does the grid size trade, with a histogram per block?

The same kernel in CUDA is `../cuda/histogram.cu`, for a reader with a GPU.
