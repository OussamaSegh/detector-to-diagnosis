# Exercise 47.4: the review

1. **A race in the last warp (blocking).** The unrolled steps read `s[tid + k]` while thread
   `tid + k` writes it, between the same two barriers. Since Volta (compute capability 7.0) a
   warp's threads are scheduled independently, and the CUDA programming guide says code must not
   assume they execute in lockstep. Evidence: racecheck reports hazards in every block, and on the
   emulator the agent's own test loses additions in every run. Fix: a barrier after every step.
2. **Reads past the end (blocking).** The last block loads `counts[global_idx()]` without a
   bound: memcheck reports loads past `counts.size()` for any size that is not a multiple of the
   block. On a GPU the load reads another buffer, or faults. Fix: load zero past the end.
3. **Only powers of two from 64 (blocking).** In blocks of 32 the unrolled loop reads `s[32..63]`
   of an array of 32 (memcheck); in blocks of 96 the halving skips elements and the sum is wrong.
   Fix: fold from `std::bit_ceil(dim) / 2` and skip partners past the end.
4. **The test could not see any of it (major).** One size, a multiple of the block, one block
   size, and the total only, where a wrong block sum can hide. Twenty runs on one GPU say nothing
   about another GPU or another driver. Fix: sizes that are not multiples, block sizes that are
   not powers of two, each block's sum, and the checks of compute-sanitizer (racecheck,
   memcheck) in the tests.

The corrected kernel is `reduce.cpp`. The barriers it adds in the last steps cost little; a fast
reduction uses warp shuffles (`__shfl_down_sync`), which are synchronized by their mask.
