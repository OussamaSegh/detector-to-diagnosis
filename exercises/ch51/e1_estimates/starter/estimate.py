# SPDX-License-Identifier: MIT
"""An estimate from the team's own history (Exercise 51.1, starter).

TODO: quantiles of the ratios, a range for one task, and a simulated total. This version scales
every estimate by the mean ratio, gives one number whatever p is asked for, and adds the tasks'
numbers for a total.
"""


def ratios(history):
    return [a / e for e, a in history if e > 0]


def quantile(values, p):
    return sum(values) / len(values)


def single(estimate, history, p=(0.5, 0.8)):
    r = ratios(history)
    return tuple(round(estimate * quantile(r, q), 1) for q in p)


def total(estimates, history, p, trials=10000, seed=1):
    return sum(single(e, history, p=(p,))[0] for e in estimates)
