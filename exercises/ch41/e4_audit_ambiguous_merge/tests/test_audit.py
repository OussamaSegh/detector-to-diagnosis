# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 41.4."""
import unittest

from audit import audit, counterexample
from harness import load, oracle, replay

AGENT, REFERENCE = load("agent"), load("reference")


class Audit(unittest.TestCase):
    def test_a_counterexample_rejects_the_agent_s_merge(self):
        nodes = counterexample(AGENT)
        self.assertIsNotNone(nodes, "the agent's merge is wrong on some input")
        for stream in nodes:
            times = [t for t, _ in stream]
            self.assertEqual(times, sorted(times), "every node's stream is in time order")
        self.assertNotEqual(replay(AGENT, nodes)[1], oracle(nodes))
        self.assertEqual(replay(REFERENCE, nodes)[1], oracle(nodes),
                         "on the same input the corrected merge gives the oracle")

    def test_no_counterexample_for_the_corrected_merge(self):
        self.assertIsNone(counterexample(REFERENCE))

    def test_the_findings(self):
        self.assertEqual(audit(AGENT), ["loss not counted", "releases an equal time early"])
        self.assertEqual(audit(REFERENCE), [])


if __name__ == "__main__":
    unittest.main()
