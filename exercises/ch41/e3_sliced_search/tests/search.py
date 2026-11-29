# SPDX-License-Identifier: MIT
"""The single-node coincidence search, the oracle of Exercise 41.3 (given)."""


def coincidences(singles, window):
    """Pairs (a, b) of singles, by a window that opens at each single no earlier window holds."""
    out, i = [], 0
    while i < len(singles):
        j = i + 1
        while j < len(singles) and singles[j][0] - singles[i][0] <= window:
            j += 1
        if j - i == 2:
            out.append((singles[i], singles[i + 1]))
        i = j
    return out
