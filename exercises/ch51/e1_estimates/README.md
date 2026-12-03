# Exercise 51.1 (M): An estimate from your own history

**Goal.** Turn a bare estimate ("four days") into a range the team can plan with, using the
team's own record of how long its tasks really took, and add up several tasks without adding up
their worst cases. The record is the cheapest calibration an estimator has, and the one most
teams already own in their tickets and their history.

**Time.** 60 minutes.

**What to write** (`estimate.py`):

- `ratios(history)`: the ratios actual / estimate of `[(estimate, actual)]`, sorted. An empty
  history, or an estimate of zero or less, raises `ValueError`.
- `quantile(values, p)`: the nearest-rank quantile of sorted values, the smallest value with at
  least a share `p` of the values at or below it (`ceil(p n)`-th, counting from 1). `p` outside
  (0, 1] raises `ValueError`.
- `single(estimate, history, p=(0.5, 0.8))`: the estimate times the ratio at each quantile, in
  days rounded up to the half day.
- `total(estimates, history, p, trials=10000, seed=1)`: the `p`-quantile of the total of several
  tasks, each multiplied by a ratio drawn at random from the history, independently, in `trials`
  simulated projects with `random.Random(seed)`; rounded up to the half day.

**Starter.** `starter/estimate.py` scales by the mean ratio, gives the same number for every `p`,
and adds the tasks' numbers for a total.

**Acceptance** (`tests/test_estimate.py`): the ratios and the refused histories; the nearest rank
at several `p`, and `p` refused outside (0, 1]; the range of one task; a total that is
reproducible with its seed, exact for a history without spread, below the sum of the tasks' 80th
percentiles and above the sum of the estimates, and in half days.

**Then, by hand.**

1. With the history of the tests, ten tasks estimated at 27 days in all: what are the 50th and
   80th percentiles of the total, and what would adding each task's 80th percentile have given?
   Which number do you give your lead, and how do you say it?
2. In a regulated team, which parts of a change does a code-only estimate leave out? Split the
   history's tasks the way you would split your own.
3. What does the simulation assume about the tasks that is not true when one cause (a bench that
   is not free, a review that waits) delays several of them at once?
