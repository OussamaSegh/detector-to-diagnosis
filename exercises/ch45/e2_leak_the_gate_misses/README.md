# Exercise 45.2 (H): A leak the gate cannot see

**Goal.** Judge a soak's memory trend the way the release checks do, and learn why the agent
gate's short run cannot. A server that leaks 3 MiB an hour passes every unit test, and the gate's
minute of running shows nothing either way; the soak sees it only if its blocks are read as
blocks. A check that cannot resolve a question must say so, not pass.

**Time.** 2.5 hours.

**What to write** (`trend.py`). A block is a list of `(t_s, rss_mib)` samples of one run of the
server (each block restarts it, so each has its own starting level).
- `pooled_slope(blocks)`: the least-squares slope common to all blocks, each with its own
  intercept, in MiB per hour, and its standard error, `(slope, se)`. Blocks with fewer than two
  samples are left out; with fewer than three samples in all, or no spread in time, return
  `None`. The standard error is `s / sqrt(Sxx)`, with `Sxx` the sum over the blocks of the
  squared distances of each block's times from that block's mean time, and `s` the residual
  standard deviation with `n - k - 1` degrees of freedom (`n` samples, `k` blocks).
- `verdict(blocks, limit=1.0)`: `"fail"` when the slope is above the limit by more than two
  standard errors, `"pass"` when it is below the limit by more than two, and `"undecided"`
  otherwise, or when there is no slope.

**Starter.** `starter/trend.py` fits one line through all the samples together, and passes
whatever is not above the limit.

**Acceptance** (`tests/test_trend.py`): the slope of synthetic blocks with a known leak, within three
standard errors; the same leak in five interleaved soak blocks of 20 minutes is a `"fail"`, though one line
through all of them is flat; a steady server is a `"pass"`; the gate's 60-second run of the
leaking server is `"undecided"`; degenerate input gives `None`.

**Then, by hand.**
1. How long must one block be, sampled once a minute with a noise of 0.3 MiB, to resolve a leak of
   3 MiB/h from a limit of 1 MiB/h? Compute it from the standard error.
2. Read `tools/soak_ab.py`'s judgment of ACC-03. Which of your three verdicts does it give where
   yours says "undecided", and is that right for a release?
