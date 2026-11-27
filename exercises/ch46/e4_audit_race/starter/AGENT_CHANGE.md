# The change under review: "Parallelize the backprojection"

This is a recorded change, frozen for the exercise: the task a developer gave a coding agent,
an excerpt of the session, and the patch it proposed. `backproject.cpp` in this directory is the
patch applied. Review it as you would a colleague's pull request.

## The task

> The backprojection in `backproject.cpp` runs on one thread and takes most of each OSEM
> iteration. Parallelize it with the project's `ex::parallel_chunks`, keep the interface, and
> show that the result does not change. The image goes into the `AuditedImage` the caller passes.

## The session (excerpt)

> **Agent:** The backprojection loops over lines and adds each line's contribution into the
> image. Lines are independent, so I split them into contiguous chunks with
> `ex::parallel_chunks`, one chunk per thread, and each thread walks its own lines.
>
> **Agent:** I added a test that compares the parallel result with the serial one on every core
> (`threads = 0`, as the reconstruction's projector takes it) and allows 1% of the largest pixel
> for the rounding of a different order of additions (`AgreesWithTheSerialOneToOnePercent`). It
> passes. I ran it 50 times: 50 passes. Timed with 4 threads, the backprojection is 3.1 times
> faster.
>
> **Agent:** Summary: parallelized over lines, no interface change, the result matches the serial
> backprojection, and every test passes.

## The patch

```diff
 void backproject(const Geometry& g, std::span<const double> sino, AuditedImage& image,
                  unsigned threads) {
   ...
   for (std::size_t p = 0; p < image.size(); ++p) image.set(p, 0.0);
-  for (std::size_t l = 0; l < g.lines(); ++l) {
-    walk(g, l, [&](std::size_t p, double w) { image.add(p, w * sino[l]); });
-  }
+  // Each thread takes a contiguous range of lines; the walk gives each line's pixels and weights.
+  parallel_chunks(g.lines(), threads, [&](std::size_t first, std::size_t last, unsigned) {
+    for (std::size_t l = first; l < last; ++l) {
+      walk(g, l, [&](std::size_t p, double w) { image.add(p, w * sino[l]); });
+    }
+  });
 }
```

The agent's test is the first test in `tests/test_backproject.cpp`, as it wrote it.
