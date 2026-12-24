# Exercise 51.1: notes

The starter fails seven of the nine tests: the mean ratio is neither the median nor a high
quantile, the same number comes back for every `p`, nothing is refused, and the total adds the
worst cases.

Design choices:

- Nearest rank, not interpolation: the quantile is a ratio that really happened, which is easier
  to defend in a planning meeting ("one task in five ran over by this much or more").
- `ceil(p n - 1e-9)`: `0.55 * 100` is `55.00000000000001` in binary floating point, and the
  ceiling of that is 56.
- `random.Random(seed)` rather than the module's functions, so that the total is the same on every
  run and in the test, and no other code's use of `random` moves it.
- Rounding up to the half day: an estimate is a commitment, and a committed day is rarely a
  fraction.

By hand:

1. The 50th percentile of the total is 43.5 days and the 80th is 49.0; the tasks' own 80th
   percentiles add up to 54.0, against 27 days of bare estimates. To the lead: "27 days of work
   as estimated; on our record that is likely 44 days, and 49 with four chances in five. If the
   date must hold, plan 49, and tell me which tasks could be cut." The ratio matters more than
   the method: this team's history says its estimates are about 60 % of what the work takes.
2. The change request and its impact analysis, the tests and their requirement tags, the
   documents that change with the code (SRS, risk file, architecture), the review and its
   rework, the release record's evidence, and waiting: for a bench, a reviewer, a decision.
   Keep a history per part, and the ratio of each part becomes visible.
3. Independence. A shared cause moves several tasks the same way, and the real spread of the total
   is wider than the simulation's. Name the shared causes next to the estimate, and add a
   separate allowance for them, rather than trusting the 80th percentile of the simulation.
