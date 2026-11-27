# Exercise 46.1 (M): The projector with OpenMP, and its scaling curve

**Goal.** Run a Joseph projector on an OpenMP team: the forward projection with `parallel for`,
the backprojection with chunks of your own, so that its result is the same bits as the C++
projector's `std::jthread` chunks (`recon/src/joseph.cpp`) for every thread count. Then measure
its scaling curve.

**Time.** 2 hours.

**What to write** (`projector.cpp`):
- `forward(g, image, out, threads)`: one line per iteration, under `#pragma omp parallel for`.
- `back(g, sino, image, threads)`: chunk t of T is the lines [L t / T, L (t + 1) / T),
  backprojected into an image of its own; the images are added in chunk order. A team smaller
  than T (OMP_THREAD_LIMIT, a nested region) runs several chunks per thread.
- `team_size(threads)`: the size of the team OpenMP starts; 1 without OpenMP.

The geometry and the walk of one line are given in `tests/geometry.hpp`. The code must build and
pass without OpenMP too: then its pragmas are ignored and everything runs on one thread.

**Starter.** `starter/projector.cpp` has a correct `forward`. Its `back` puts the line loop under
`#pragma omp parallel for schedule(static)` and adds into `partial[omp_get_thread_num()]`, and
its `team_size` returns 1.

**Acceptance** (`tests/test_projector.cpp`):
- `forward` gives the same bits for 0 to 8 threads.
- `back` gives, bit for bit, the sum in chunk order of the chunks' single-thread
  backprojections, for 1 to 8 threads (3120 lines: chunks of unequal size for 7 threads).
- `back` is the adjoint of `forward` to 1e-12.
- `team_size(3)` is 3 with OpenMP and 1 without.

**Then, measure.** Configure with `-DMINIDAQ_BUILD_OPENMP=ON` (and `MINIDAQ_BUILD_BENCHMARKS`),
build `ch46_e1_openmp_projector_solution_bench` in a release build, and run it on an idle
machine. Plot the speed-up of `forward` and `back` against the thread count, with the line of
perfect scaling, and answer in `NOTES.md`:
1. What serial fraction does Amdahl's law give for each, from the speed-up on 4 threads?
2. Which part of `back` does not scale, and how would you shrink it?
3. Why does the starter's `back` give different bits with and without OpenMP, and why is a
   `reduction(+ : image[:n])` clause no better?
