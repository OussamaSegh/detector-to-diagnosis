# SPDX-License-Identifier: MIT
"""The lock order, checked from a trace (Exercise 43.3): the starter."""


def edges(trace):
    out = set()
    taken = {}
    for thread, op, lock in trace:
        if op == "acquire":  # TODO: a released lock is no longer held
            for h in taken.get(thread, []):
                out.add((h, lock))
            taken.setdefault(thread, []).append(lock)
    return out


def violations(trace, order):
    rank = {lock: i for i, lock in enumerate(order)}
    return sorted((h, a) for h, a in edges(trace)
                  if h in rank and a in rank and rank[a] < rank[h])


def cycles(trace):
    """TODO: cycles across threads, of any length."""
    out = []
    for thread in {t for t, _, _ in trace}:
        mine = edges([x for x in trace if x[0] == thread])
        out += [sorted([h, a]) for h, a in mine if (a, h) in mine and h < a]
    return out
