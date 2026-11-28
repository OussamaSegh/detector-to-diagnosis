# Exercise 47.3 (M): Overlap copies and kernels with streams

**Goal.** Model a GPU's copy and compute engines to predict how much streams save, and see why the
order in which the host issues the operations matters on a device with one copy engine.

**Time.** 60 minutes.

**What to write** (`overlap.py`): `timeline(chunks, h2d, kernel, d2h, streams, copy_engines,
order)`. Chunk c runs in stream c mod `streams`. An engine (compute; copy, or copy and copy back
with two copy engines) runs its operations in issue order; an operation starts when its engine is
free and the previous operation of its stream has ended. `best_case` is the busiest engine.

**Starter.** `starter/overlap.py` runs every operation after the previous one, on one "device".

**Acceptance** (`tests/test_overlap.py`): with 4 ms in, 8 ms of kernels and 4 ms out, one stream
takes 16 ms; four chunks on four streams take 10 ms, and on two streams too; with one copy engine
the chunk-by-chunk order takes 16 ms and the stage-by-stage order 10 ms; 64 chunks on 8 streams
come within 0.5 ms of the bound of 8 ms.

**Then, by hand** (`NOTES.md`): draw the timeline of four chunks on four streams. What does the
model leave out that a real GPU adds?
