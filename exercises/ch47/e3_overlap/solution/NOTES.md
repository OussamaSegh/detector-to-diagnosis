# Exercise 47.3: notes

Four chunks of 1 ms in, 2 ms of kernel and 1 ms out, on four streams and two copy engines:

```
copy       H0 H1 H2 H3
compute       K0 K0 K1 K1 K2 K2 K3 K3
copy back           D0    D1    D2    D3
time (ms)  0  1  2  3  4  5  6  7  8  9  10
```

The compute engine is busy from 1 to 9 ms: the kernels set the pace, and the copies hide behind
them except the first copy in and the last copy out. More chunks shrink those two ends: 64 chunks
take 8.125 ms against the bound of 8 ms.

With one copy engine and the chunk-by-chunk order, the copy back of chunk 0 is queued before the
copy in of chunk 1 and blocks it until kernel 0 has ended: nothing overlaps. Issuing every copy
in first lets the engine run them while the kernels start.

The model leaves out: the time to launch and to synchronize; copies from pageable memory, which
are not asynchronous at all (only pinned memory overlaps); a kernel that does not fill the GPU, so
that two kernels of two streams can run together; the bus's bandwidth shared by both directions
on some systems; and the variation of every duration. Measure with a profiler's timeline.
