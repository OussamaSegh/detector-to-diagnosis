# SPDX-License-Identifier: MIT
"""The audit of the agent's node merge (Exercise 41.4)."""
import random

from harness import oracle, replay


def counterexample(merge_class, tries=3000, seed=0):
    """Small node streams, each in non-decreasing time order, on which the merge's output is not
    the oracle's; None if none is found. Times are drawn from a few values, so that equal times,
    within one node and across nodes, are common: the inputs a draft is silent about."""
    rng = random.Random(seed)
    for _ in range(tries):
        nodes = []
        for n in range(rng.randint(1, 4)):
            times = sorted(rng.randint(0, 4) for _ in range(rng.randint(0, 5)))
            nodes.append([(t, 10 * n + i) for i, t in enumerate(times)])
        if replay(merge_class, nodes)[1] != oracle(nodes):
            return nodes
    return None


def audit(merge_class):
    """The findings, sorted: what the merge does that the corrected requirement forbids."""
    findings = set()
    # Directed: two nodes at the same time; either may still send another single at it.
    m = merge_class(2)
    m.push(0, [(10, 1)])
    m.push(1, [(10, 2)])
    if m.drain():
        findings.add("releases an equal time early")
    # From the property: a single that went missing must be counted as late.
    nodes = counterexample(merge_class)
    if nodes is not None:
        m, out = replay(merge_class, nodes)
        missing = len(oracle(nodes)) - len(out)
        if missing > getattr(m, "late", 0):
            findings.add("loss not counted")
    return sorted(findings)
