# SPDX-License-Identifier: MIT
"""The agent's own tests of its merge (Exercise 41.4): they pass."""
import random
import unittest

from agent_merge import Merge


class AgentMerge(unittest.TestCase):
    def test_random_streams_come_out_sorted(self):
        rng = random.Random(1)
        for nodes in range(2, 9):
            streams = [sorted(rng.random() for _ in range(100)) for _ in range(nodes)]
            m, out = Merge(nodes), []
            for n, s in enumerate(streams):
                m.push(n, [(t, n) for t in s])
                out += m.drain()
            for n in range(nodes):
                m.end(n)
            out += m.drain()
            self.assertEqual([t for t, _ in out], sorted(t for s in streams for t in s))

    def test_nothing_before_every_node_has_spoken(self):
        m = Merge(2)
        m.push(0, [(1.0, 0)])
        self.assertEqual(m.drain(), [])

    def test_a_marker_releases(self):
        m = Merge(2)
        m.push(0, [(1.0, 0)])
        m.advance(1, 2.0)
        self.assertEqual(m.drain(), [(1.0, 0)])

    def test_end_releases_everything(self):
        m = Merge(2)
        m.push(0, [(1.0, 0), (3.0, 0)])
        m.end(0)
        m.end(1)
        self.assertEqual(len(m.drain()), 2)

    def test_one_node(self):
        m = Merge(1)
        m.push(0, [(1.0, 0)])
        m.end(0)
        self.assertEqual(m.drain(), [(1.0, 0)])


if __name__ == "__main__":
    unittest.main()
