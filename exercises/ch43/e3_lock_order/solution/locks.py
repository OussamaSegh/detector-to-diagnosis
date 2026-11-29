# SPDX-License-Identifier: MIT
"""The lock order, checked from a trace (Exercise 43.3)."""


def edges(trace):
    held = {}
    out = set()
    for thread, op, lock in trace:
        mine = held.setdefault(thread, [])
        if op == "acquire":
            out.update((h, lock) for h in mine if h != lock)
            mine.append(lock)
        elif op == "release" and lock in mine:
            mine.remove(lock)
    return out


def violations(trace, order):
    rank = {lock: i for i, lock in enumerate(order)}
    return sorted((h, a) for h, a in edges(trace)
                  if h in rank and a in rank and rank[a] < rank[h])


def cycles(trace):
    graph = {}
    for h, a in edges(trace):
        graph.setdefault(h, set()).add(a)
    found = set()

    def walk(start, node, path):
        for nxt in sorted(graph.get(node, ())):
            if nxt == start:
                found.add(tuple(path))
            elif nxt not in path and nxt > start:  # each cycle once, from its smallest lock
                walk(start, nxt, path + [nxt])

    for start in sorted(graph):
        walk(start, start, [start])
    return [list(c) for c in sorted(found)]
