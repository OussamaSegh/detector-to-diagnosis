# Exercise 46.3: notes

The starter fails four of the five tests: `max` instead of `min` puts every kernel on the higher
roof; counting reads only doubles the intensity (0.5 instead of 0.25); the cached model without
the threads' images says nothing about the cost of more threads.

On the book's machine (`measurements/part12/ch46/parallel.txt` and `scaling.txt`), the triad
moves about 41 GB/s on 4 threads and the arithmetic of the projector's kind of code reaches about
28 GFLOP/s on 4 threads. The backprojection of 192 x 227 lines into 128 x 128 pixels runs at a
few GFLOP/s: below both roofs. The image (128 KiB in double) stays in each core's 2 MiB L2 cache,
so the memory roof of the DRAM model does not apply; the cached model puts it at an intensity of
about 29, on the arithmetic roof. What holds it below is neither: each step's floor, its
conversion to an index and its two dependent read-modify-writes of the same image cost latency,
not bandwidth or flops. The roofline says where the ceiling is; it does not say why a kernel is
under it. Moving it up means fewer instructions per step (Chapter 29's f0 + k df instead of a
division), or more independent work per thread (two lines at once), not more threads.
