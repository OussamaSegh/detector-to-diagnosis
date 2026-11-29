# SPDX-License-Identifier: MIT
"""The coincidence search cut into time slices at safe boundaries (Exercise 41.3)."""
from search import coincidences


def boundaries(singles, slice_ps, window):
    """Indices where slices begin: after each multiple of slice_ps, at the first gap > window."""
    if not singles:
        return []
    starts, i = [0], 1
    nominal = (singles[0][0] // slice_ps + 1) * slice_ps
    while i < len(singles):
        if singles[i][0] >= nominal and singles[i][0] - singles[i - 1][0] > window:
            starts.append(i)
            nominal = (singles[i][0] // slice_ps + 1) * slice_ps
        i += 1
    return starts


def sliced(singles, slice_ps, window):
    starts = boundaries(singles, slice_ps, window)
    out = []
    for k, a in enumerate(starts):
        b = starts[k + 1] if k + 1 < len(starts) else len(singles)
        out += coincidences(singles[a:b], window)
    return out
