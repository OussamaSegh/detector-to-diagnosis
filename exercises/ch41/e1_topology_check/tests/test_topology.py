# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 41.1."""
import unittest

from topology import check


def paths(problems):
    return [p for p, _ in problems]


class Topology(unittest.TestCase):
    def test_valid_topologies_pass(self):
        self.assertEqual(check({"nodes": [{"name": "node-0", "blocks": [[0, 71]]}]}), [])
        two = {"nodes": [{"name": "east", "blocks": [[0, 35]], "clock_offset_ps": -1200},
                         {"name": "west", "blocks": [36, [37, 71]], "clock_offset_ps": 999_999}]}
        self.assertEqual(check(two), [])
        self.assertEqual(check({"nodes": [{"name": "a", "blocks": [0, 1]},
                                          {"name": "b", "blocks": [2]}]}, blocks=3), [])

    def test_a_name_is_checked_whole(self):
        for bad in ["East", "east node", "a" * 33, "", "east\n", 7]:
            t = {"nodes": [{"name": bad, "blocks": [[0, 71]]}]}
            self.assertEqual(paths(check(t)), ["/nodes/0/name"], repr(bad))
        t = {"nodes": [{"name": "a", "blocks": [[0, 35]]}, {"name": "a", "blocks": [[36, 71]]}]}
        self.assertEqual(paths(check(t)), ["/nodes/1/name"])

    def test_every_block_is_read_exactly_once(self):
        twice = {"nodes": [{"name": "a", "blocks": [[0, 36]]}, {"name": "b", "blocks": [[36, 71]]}]}
        self.assertEqual(paths(check(twice)), ["/nodes/1/blocks/0"])
        self.assertIn("36", check(twice)[0][1])
        self.assertEqual(paths(check({"nodes": [{"name": "a", "blocks": [3, 3]}]}, blocks=4)),
                         ["/nodes/0/blocks/1", "/nodes"])
        gap = {"nodes": [{"name": "a", "blocks": [[0, 34]]}, {"name": "b", "blocks": [[36, 71]]}]}
        self.assertEqual(check(gap), [("/nodes", "block 35 is read by no node")])

    def test_the_form_of_blocks(self):
        for bad, at in [([[5, 2]], "/nodes/0/blocks/0"), ([72], "/nodes/0/blocks/0"),
                        ([-1], "/nodes/0/blocks/0"), ([True], "/nodes/0/blocks/0"),
                        ([[0, 1, 2]], "/nodes/0/blocks/0"), ([], "/nodes/0/blocks"),
                        ("0-71", "/nodes/0/blocks")]:
            self.assertIn(at, paths(check({"nodes": [{"name": "a", "blocks": bad}]})), repr(bad))

    def test_nodes_offsets_and_endpoints(self):
        self.assertEqual(paths(check({"nodes": []})), ["/nodes"])
        nine = {"nodes": [{"name": f"n{i}", "blocks": [i]} for i in range(9)]}
        self.assertEqual(paths(check(nine, blocks=9)), ["/nodes"])
        for o in [1_000_001, 2.5, "0", True]:
            t = {"nodes": [{"name": "a", "blocks": [[0, 71]], "clock_offset_ps": o}]}
            self.assertEqual(paths(check(t)), ["/nodes/0/clock_offset_ps"], repr(o))
        same = {"nodes": [{"name": "a", "blocks": [[0, 35]], "udp": {"port": 7701}},
                          {"name": "b", "blocks": [[36, 71]], "udp": {"port": 7701}}]}
        self.assertEqual(paths(check(same)), ["/nodes/1/udp"])
        apart = {"nodes": [{"name": "a", "blocks": [[0, 35]], "udp": {"port": 7701}},
                           {"name": "b", "blocks": [[36, 71]], "udp": {"port": 7702}}]}
        self.assertEqual(check(apart), [])


if __name__ == "__main__":
    unittest.main()
