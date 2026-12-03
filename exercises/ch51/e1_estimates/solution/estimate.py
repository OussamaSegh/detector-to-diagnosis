# SPDX-License-Identifier: MIT
"""An estimate from the team's own history (Exercise 51.1, solution).

A new estimate is scaled by the ratios actual / estimate of the team's past tasks: the median
ratio gives a likely duration, a high quantile one the team can commit to. The total of several
tasks is simulated, because their overruns do not all happen at once: the 80th percentile of a
sum is less than the sum of 80th percentiles.
"""
import math
import random


def ratios(history):
    """The sorted ratios actual / estimate of [(estimate, actual)]."""
    if not history:
        raise ValueError("no history to estimate from")
    if any(e <= 0 for e, _ in history):
        raise ValueError("an estimate of zero days says nothing about the ratio")
    return sorted(a / e for e, a in history)


# [snippet:quantile]
def quantile(values, p):
    """The nearest-rank p-quantile of sorted values: the smallest value with at least a share p
    of the values at or below it."""
    if not 0 < p <= 1:
        raise ValueError("p is a probability in (0, 1]")
    rank = math.ceil(p * len(values) - 1e-9)  # 0.8 * 10 is 8, not 8.000000000000002
    return values[max(rank, 1) - 1]
# [/snippet:quantile]


def half_days_up(x):
    return math.ceil(x * 2 - 1e-9) / 2


def single(estimate, history, p=(0.5, 0.8)):
    """The estimate scaled by the history's ratio at each quantile p, in half days, rounded up."""
    r = ratios(history)
    return tuple(half_days_up(estimate * quantile(r, q)) for q in p)


# [snippet:total]
def total(estimates, history, p, trials=10000, seed=1):
    """The p-quantile of the total of several tasks, each scaled by a ratio drawn from the
    history, independently, in `trials` simulated projects; in half days, rounded up."""
    r = ratios(history)
    rng = random.Random(seed)
    sums = sorted(sum(e * rng.choice(r) for e in estimates) for _ in range(trials))
    return half_days_up(quantile(sums, p))
# [/snippet:total]
