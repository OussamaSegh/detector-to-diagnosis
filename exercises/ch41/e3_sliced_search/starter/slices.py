# SPDX-License-Identifier: MIT
"""The coincidence search cut into time slices (Exercise 41.3): the starter."""
from search import coincidences


def boundaries(singles, slice_ps, window):
    """Indices where slices begin. TODO: a slice may begin only where no window can be open."""
    if not singles:
        return []
    starts = [0]
    for i in range(1, len(singles)):
        if singles[i][0] // slice_ps != singles[i - 1][0] // slice_ps:
            starts.append(i)
    return starts


def sliced(singles, slice_ps, window):
    starts = boundaries(singles, slice_ps, window)
    out = []
    for k, a in enumerate(starts):
        b = starts[k + 1] if k + 1 < len(starts) else len(singles)
        out += coincidences(singles[a:b], window)
    return out
