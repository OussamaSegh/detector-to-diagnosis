# Exercise 50.1: notes

The starter fails eleven of the twelve tests: three significant digits of the value whatever the
uncertainty, one digit of the uncertainty always, banker's rounding from `format`, and the
uncertainties of a difference added linearly, with `k` ignored.

Design choices:

- `Decimal(repr(x))` reads the number as it was written, so `0.125` is the decimal 0.125 and
  rounds half up to `0.13` if asked; a binary float would be 0.12499999... and round down.
- The leading three digits are rounded before they are banded, so `0.09996` is `1000`, which goes
  up to `0.10`, not to a band at all.
- The rounding is done on the value only once, at the place the uncertainty allows. Rounding in two
  steps (first to three digits, then to the place) can move a half the wrong way.
- `compare` returns text, not floats: the point of the function is what is written down.

By hand:

1. `compare(1.21, 0.35, 0.41, 0.38)` gives `("-0.8", "0.5", "not distinguishable")`. The status
   update says: "The new sorter's loss is 0.4 ± 0.4 %, against 1.21 ± 0.35 % before; with two runs
   each the difference, -0.8 ± 0.5 %, is not yet distinguishable. Four more runs of each would
   make a difference of that size visible at two sigma." That sentence tells the reader what
   they can decide now and what it would cost to decide more.
2. "Not distinguishable" says the data cannot tell; "the same within 0.1 %" is a claim that needs
   an uncertainty of the difference well below 0.1 % (an equivalence test: the whole interval
   inside the bound).
3. Typical answers: a throughput from one run, a latency percentile without the run count, a
   dead-time fraction from a model with no stated input uncertainty.
