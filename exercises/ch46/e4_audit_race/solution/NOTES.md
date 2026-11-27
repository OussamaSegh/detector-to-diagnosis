# Exercise 46.4: the review

**Verdict: request changes.** The change has a data race, and its test does not run it.

1. **Data race on the image (blocking).** Every thread adds into the one image the caller
   passes. Two lines of different chunks cross the same pixel, so two threads read, add and
   write the same pixel with no order between them: one of the two additions can be lost.
   Evidence: `NoPixelHasTwoWriters` finds every pixel of the 48 x 48 image written by more than
   one thread; `AgreesWithTheSerialOneToRounding` fails on the first run with 2 threads. In
   plain code it is undefined behavior, and ThreadSanitizer reports a read and a previous write
   of the same 8 bytes by two workers on the line that adds into the image (here the harness's
   atomics remove the undefined behavior, not the lost additions). Measured at MiniDAQ's size on 4 threads, plain code lost additions in every one
   of 200 runs, by up to 28% of the largest pixel (`measurements/part12/ch46/parallel.txt`).
   Fix: one image per chunk, written only by its thread, added on the calling thread after the
   join, in chunk order.
2. **The test never ran the parallel code (blocking).** The agent's test passes `threads = 0`
   for "every core", the convention of `recon::JosephProjector`; `ex::parallel_chunks` takes 0
   as one thread. The 50 passes are 50 runs of the serial code. Fix: test 1 to 8 threads
   explicitly, and assert something the race would break.
3. **The tolerance cannot see a race (major).** 1% of the largest pixel was chosen "for
   rounding", but a different order of additions changes a double by about 1e-16 relative: the
   tolerance is fourteen orders of magnitude too wide, and a lost addition of one line's
   contribution to a pixel crossed by a hundred lines fits inside it. Fix: 1e-12 relative, and a
   test of the same bits in repeated runs, which the reduction in a fixed order makes possible.
4. **The speed-up claim (minor).** It was timed with 4 threads, never checked against the
   values: a fast wrong result. It is plausible for the corrected code too (Chapter 46 measures
   3.5 on 4 threads for the product's backprojection), but must be measured again after the fix,
   which adds the sum of the images.

What holds: the interface is unchanged, the chunks cover every line once, and the walk is
untouched.
