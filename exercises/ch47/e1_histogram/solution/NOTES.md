# Exercise 47.1: notes

- The first barrier separates the zeroing from the counting: without it, a thread may add into a
  channel another thread has not yet zeroed, and the zeroing then erases the count. Racecheck
  reports a plain write and an atomic of two threads on one element between the same barriers.
- The second separates the counting from the reading: a thread that reads its channel before the
  other threads have finished adding to it adds a partial count to global memory.
- Global atomics fall from 50,000 to at most 8 x 64 = 512 (the measured number is in
  `measurements/part12/ch47/counts.txt`). The shared atomics are as many as the energies, but
  they are local to a block and, on a GPU, much cheaper than global ones under contention.
- More blocks spread the counting over more of the GPU, and each adds its histogram once: the
  global atomics grow with the grid. A grid of a few blocks per multiprocessor is the usual
  balance.
