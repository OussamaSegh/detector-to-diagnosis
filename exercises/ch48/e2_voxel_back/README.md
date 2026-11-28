# Exercise 48.2 (H): The backprojection as a gather, the exact adjoint

**Goal.** Write the backprojection as a voxel-driven kernel, one thread per pixel, that gives
each line exactly the weight the line's forward walk gives the pixel, so that it is the adjoint
of Exercise 48.1's projection and needs no atomics.

**Time.** 2.5 hours.

**What to write** (`back.cpp`): `back(g, sino, image, threads)`. For each view, the pixel
(row, col) is on step `k` of the walk (its column if the view is stepped along x, else its row)
and at index `across` across it. A line gives it weight `1 - frac` if `floor(f) == across` and
`frac` if `floor(f) + 1 == across`, where `f = g.crossing(view, bin, k)`. f is linear in s:
invert it to find the bins whose f is within one pixel of `across`, widen by a bin, and let
`crossing()` decide each.

**Starter.** `starter/back.cpp`, the pixel-driven backprojector: the pixel's center projected
onto each view, interpolated between the two nearest bins. It is smooth and fast, and not the
adjoint.

**Acceptance** (`tests/test_back.cpp`):
- `<A x, y> = <x, A^T y>` to 10^-5 relative, with A the CPU's forward projection.
- The image is the CPU's scatter (`ex::back_cpu`) to 10^-5 of its largest pixel, with no atomic
  and clean checks.
- The same bits for blocks of 64, 96 and 256.

**Then, by hand** (`NOTES.md`): why does OSEM need the exact adjoint, and what does the pixel-
driven pair converge to? How many bins does the window test per view, and what does that cost
against a scatter?
