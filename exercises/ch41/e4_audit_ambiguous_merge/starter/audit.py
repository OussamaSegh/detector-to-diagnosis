# SPDX-License-Identifier: MIT
"""The audit of the agent's node merge (Exercise 41.4): the starter."""
import random

from harness import oracle, replay


def counterexample(merge_class, tries=3000, seed=0):
    """Small node streams on which the merge's output is not the oracle's; None if none found."""
    rng = random.Random(seed)
    for _ in range(tries):
        nodes = []
        for n in range(rng.randint(1, 4)):
            times = sorted(rng.random() for _ in range(rng.randint(0, 5)))  # TODO: which inputs?
            nodes.append([(t, 10 * n + i) for i, t in enumerate(times)])
        if replay(merge_class, nodes)[1] != oracle(nodes):
            return nodes
    return None


def audit(merge_class):
    """The findings, sorted. TODO: 'releases an equal time early', 'loss not counted'."""
    return []
