# SPDX-License-Identifier: MIT
"""Exercise 45.2: a soak's memory trend, pooled within its blocks, with a verdict that can be
"undecided". The same model as tools/soak_ab.py: one slope, one intercept per block."""
import math


def pooled_slope(blocks):
    used = [b for b in blocks if len(b) >= 2]
    n = sum(len(b) for b in used)
    if n < 3:
        return None
    sxx = sxy = 0.0
    means = []
    for b in used:
        mt = sum(t for t, _ in b) / len(b)
        my = sum(y for _, y in b) / len(b)
        means.append((mt, my))
        sxx += sum((t - mt) ** 2 for t, _ in b)
        sxy += sum((t - mt) * (y - my) for t, y in b)
    if sxx == 0:
        return None
    slope = sxy / sxx  # MiB per second
    dof = n - len(used) - 1
    if dof <= 0:
        return slope * 3600.0, math.inf
    rss = sum((y - my - slope * (t - mt)) ** 2 for b, (mt, my) in zip(used, means) for t, y in b)
    se = math.sqrt(rss / dof) / math.sqrt(sxx)
    return slope * 3600.0, se * 3600.0


def verdict(blocks, limit=1.0):
    r = pooled_slope(blocks)
    if r is None:
        return "undecided"
    slope, se = r
    if slope - 2 * se > limit:
        return "fail"
    if slope + 2 * se < limit:
        return "pass"
    return "undecided"
