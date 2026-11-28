# SPDX-License-Identifier: MIT
"""Exercise 45.2 starter: a soak's memory trend."""


def pooled_slope(blocks):
    # TODO: each block its own intercept; a standard error
    xs = [t for b in blocks for t, _ in b]
    ys = [y for b in blocks for _, y in b]
    if len(xs) < 3:
        return None
    mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
    sxx = sum((x - mx) ** 2 for x in xs)
    if sxx == 0:
        return None
    slope = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sxx
    return slope * 3600.0, 0.0


def verdict(blocks, limit=1.0):
    r = pooled_slope(blocks)
    return "fail" if r and r[0] > limit else "pass"  # TODO: undecided
