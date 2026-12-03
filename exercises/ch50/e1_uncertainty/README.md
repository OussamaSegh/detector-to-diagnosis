# Exercise 50.1 (E): A number with its uncertainty

**Goal.** State a measured number the way a physicist will read it: the uncertainty rounded by
one rule, the value rounded to the same place, and a comparison of two measurements that says
"not distinguishable" when it cannot say more. A count rate written as `412.6371 kcps` claims a
precision nobody measured; `413 ± 8 kcps` says what is known.

**Time.** 45 minutes.

**What to write** (`measured.py`):

- `round_uncertainty(sigma)`: `(text, decimals)`. Take the uncertainty's leading three digits:
  100 to 354 keep two significant digits, 355 to 949 keep one, and 950 to 999 round up to the
  next power of ten with two (the rule of the Particle Data Group's *Review of Particle
  Physics*). `decimals` is the decimal place kept (2 for `0.04`, -1 for `230`). A zero,
  negative, infinite or NaN uncertainty raises `ValueError`.
- `state(value, sigma, unit="")`: `"value ± sigma unit"`, the value rounded to the uncertainty's
  place, half away from zero, with the zeros that place makes significant (`1.500 ± 0.012 ns`).
- `compare(a, sigma_a, b, sigma_b, k=2)`: `(difference, uncertainty, verdict)` of two
  independent measurements, the difference `b - a` with its sign and the uncertainty
  `sqrt(sigma_a² + sigma_b²)`, both rounded as above; the verdict is `"higher"` or `"lower"`
  only if the difference is more than `k` times its uncertainty, else `"not distinguishable"`.

**Starter.** `starter/measured.py` rounds the value to three significant digits whatever its
uncertainty, keeps one digit of the uncertainty, and adds the uncertainties of a difference as
they come.

**Acceptance** (`tests/test_measured.py`): the three bands of the rule and their edges, large
uncertainties, refused uncertainties, trailing zeros kept, halves rounded away from zero, the
difference's uncertainty in quadrature, and a difference of exactly `k` sigma not called a
change.

**Then, by hand.**

1. A colleague writes "the new sorter loses 0.8 % fewer coincidences" from two runs of 1.21 ± 0.35 %
   and 0.41 ± 0.38 %. What does `compare` say, and what would you write in the status update?
2. Why is "not distinguishable" not the same as "the same"? What would it take to say "the same
   within 0.1 %"?
3. Which of your team's reports quote a number without its spread? Pick one and find the spread.
