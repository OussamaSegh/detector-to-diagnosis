# Exercise 46.3 (M): A roofline of the backprojector

**Goal.** Count what MiniDAQ's backprojector computes and moves, place it on the roofline of
your machine, and say what limits it.

**Time.** 90 minutes.

**The model.** A backprojection walks each line in n steps (Chapter 29). Per step it computes the
position across the line (2 flops) and, for each of its 2 pixels, a weight, a product and a sum
(3 flops each): 8 flops. From memory, each step reads and writes its 2 pixels: 2 x 2 words. When
each thread's image fits in its cache, memory sees only the sinogram read once, each thread's
image written once and read once by the final sum, and the result written once.

**What to write** (`roofline.py`): `attainable`, `ridge`, `bound`, `back_counts`,
`back_counts_cached` and `gflops`, as their docstrings say.

**Starter.** `starter/roofline.py` takes the higher of the two roofs, counts only the reads of a
pixel, and forgets the threads' images in the cached model.

**Acceptance** (`tests/test_roofline.py`):
- The roof is the lower of the two; the ridge is peak / bandwidth.
- For 128 x 128 pixels and 192 x 227 lines: 44,630,016 flops and 178,520,064 bytes from memory,
  an intensity of 0.25, memory-bound on a machine of 50 GFLOP/s and 10 GB/s.
- With 4 threads' images in cache: 1,528,320 bytes, an intensity of 29.2, compute-bound; more
  threads move more bytes.
- Single precision halves the bytes; 44.6 Mflop in 15 ms is 2.98 GFLOP/s.

**Then, measure** (`NOTES.md`). Take your machine's bandwidth and arithmetic peak from
`measurements/part12/ch46/run.sh` (or measure them the same way), and the backprojector's time
from `measurements/part12/ch46/scaling.txt` or your own run. Where does the backprojector sit on
the roofline? Which roof is closer, and why is it far below both? What would move it up?
