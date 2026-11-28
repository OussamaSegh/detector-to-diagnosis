# Exercise 46.1: notes

The starter fails `BackIsTheSumOfItsChunksInOrder` with and without OpenMP. Without OpenMP every
line goes into `partial[0]`, so the result is the serial sum, whose rounding differs from the sum
of chunk images. With OpenMP, `schedule(static)` hands each thread one contiguous block of about
L / T lines, but where each block starts is the implementation's choice (libgomp gives the first
L mod T threads one line more): the partial images are not the chunks [L t / T, L (t + 1) / T).
Its `team_size` returns 1, which fails with OpenMP only.

Design choices:

- `parallel for` is right for the forward projection: one iteration writes one line, so the
  result cannot depend on which thread ran it, and `schedule(dynamic, 16)` balances lines of
  different cost (a line near the edge of the field of view crosses fewer pixels).
- The backprojection needs the reduction order to be ours. A `parallel` region with an explicit
  loop over chunks (`for c = thread; c < chunks; c += team`) fixes the chunks whatever team
  OpenMP gives, and the sum in chunk order on one thread fixes the order of the additions.
- An array reduction, `reduction(+ : image[:n])`, gives each thread a private image too, but
  combines them in an order the standard leaves to the implementation (libgomp: as threads
  finish), so two runs can differ in the last bits.
- `if (t != 1)` keeps the one-thread case free of a team's start-up.

Measured on the book's machine (4 vCPUs, release build with OpenMP, `measurements/part12/ch46/`):
see the chapter for the curve; the forward projection scales better than the backprojection,
whose sum of 4 images of 128 x 128 doubles and their allocation are serial.
