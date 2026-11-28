# Exercise 45.2: notes

The starter fails all five tests: one line through blocks that each restart the server
is nearly flat (the restarts undo the leak between blocks), it has no standard error, and so it
passes the leak and the gate's minute alike.

Design choices:

- Each block its own intercept, one common slope: the restarts are part of the design of the
  soak (interleaved blocks, CR-0038), so the model has to have them too. This is
  `tools/soak_ab.py`'s `pooled_slope`.
- Three verdicts. A minute of running has a standard error of the slope in the hundreds of MiB
  per hour; "not above the limit" is then no evidence of anything. A check that reports pass
  there is the gate's blind spot written as a green line.
- To the questions: with one sample a minute, m samples have
  `Sxx = m (m^2 - 1) / 12` square minutes (a noise of 0.3 MiB read as its standard deviation). For a noise of 0.3 MiB and a margin of 2 MiB/h
  (3 against 1) at two standard errors, the standard error must be at most 1 MiB/h, that is
  `0.3 * 60 / sqrt(Sxx) <= 1` (in MiB/h, with t in minutes): `Sxx >= 324`, so `m >= 16`
  minutes. One block of 20 minutes resolves it; five resolve it with room. `tools/soak_ab.py`
  fails a release only when the slope is above the limit by two standard errors, and otherwise
  passes it: for a release soak of 100 minutes, whose standard error is small, "undecided" does
  not arise in practice, and the record states the slope and its standard error. For a short
  run, as a gate's, it would: that is why the gate does not judge memory at all, and why the
  incident of Chapter 45 was found in the soak.
