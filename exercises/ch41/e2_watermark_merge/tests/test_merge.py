# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 41.2: the single-node oracle."""
import random
import unittest

from merge import Merge


def run(nodes, chunks_of, rng, markers=True):
    """Feeds each node's singles in random chunks, interleaved at random, then ends them."""
    m = Merge(len(nodes))
    pos = [0] * len(nodes)
    out = []
    while any(p < len(s) for p, s in zip(pos, nodes)):
        n = rng.choice([k for k in range(len(nodes)) if pos[k] < len(nodes[k])])
        k = rng.randint(1, chunks_of)
        m.push(n, nodes[n][pos[n]:pos[n] + k])
        pos[n] += k
        if markers and pos[n] < len(nodes[n]) and rng.random() < 0.3:
            m.advance(n, nodes[n][pos[n]][0])  # nothing earlier than its next single follows
        out += m.drain()
    for n in range(len(nodes)):
        m.end(n)
        out += m.drain()
    return m, out


def oracle(nodes):
    """Every single of every node, in time order; equal times in node order, then send order."""
    return [x[3] for x in sorted((s[0], n, i, s) for n, ss in enumerate(nodes)
                                 for i, s in enumerate(ss))]


def divide(singles, nodes, rng):
    """The run's singles divided among nodes by crystal, each node's in time order."""
    owner = {}
    out = [[] for _ in range(nodes)]
    for s in singles:
        owner.setdefault(s[1], rng.randrange(nodes))
        out[owner[s[1]]].append(s)
    return out


class Merging(unittest.TestCase):
    def test_random_divisions_give_the_oracle(self):
        rng = random.Random(41)
        for case in range(200):
            t, singles = 0, []
            for _ in range(rng.randint(1, 300)):
                t += rng.choice([0, 0, 1, 2, 5, 40])  # many equal times
                singles.append((t, rng.randrange(64)))
            nodes = divide(singles, rng.randint(1, 8), rng)
            m, out = run(nodes, rng.randint(1, 20), rng, markers=case % 2 == 0)
            self.assertEqual(out, oracle(nodes), f"case {case}")
            self.assertEqual(m.late, 0, f"case {case}")

    def test_nothing_is_released_while_a_node_has_said_nothing(self):
        m = Merge(2)
        m.push(0, [(10, 1), (20, 2)])
        self.assertEqual(m.drain(), [])
        m.advance(1, 15)
        self.assertEqual(m.drain(), [(10, 1)])

    def test_an_equal_time_waits_and_comes_out_in_node_order(self):
        m = Merge(2)
        m.push(1, [(10, 7)])
        m.push(0, [(10, 3)])
        self.assertEqual(m.drain(), [], "both nodes are at 10: either may send another 10")
        m.push(1, [(10, 8)])
        m.advance(0, 11)
        self.assertEqual(m.drain(), [], "node 1 is still at 10")
        m.advance(1, 12)
        self.assertEqual(m.drain(), [(10, 3), (10, 7), (10, 8)])

    def test_a_broken_promise_is_counted_and_dropped(self):
        m = Merge(2)
        m.advance(0, 100)
        m.push(0, [(50, 1), (100, 2)])
        m.end(1)
        m.end(0)
        self.assertEqual(m.drain(), [(100, 2)])
        self.assertEqual(m.late, 1)


if __name__ == "__main__":
    unittest.main()
