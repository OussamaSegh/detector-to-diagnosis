# SPDX-License-Identifier: MIT
"""The agent's own tests (Exercise 42.4): they pass."""
import unittest

from agent_loss import LossDetector, complete_until


class AgentLoss(unittest.TestCase):
    def test_a_stopped_node_is_lost_after_the_timeout(self):
        d = LossDetector(2, 200)
        d.arrived(0, 0)
        d.arrived(1, 0)
        d.arrived(0, 150_000)
        self.assertEqual(d.check(150_000), [])
        d.arrived(0, 250_000)
        self.assertEqual(d.check(250_000), [1])

    def test_no_node_is_lost_while_every_node_is_silent(self):
        d = LossDetector(2, 200)
        d.arrived(0, 0)
        d.arrived(1, 0)
        self.assertEqual(d.check(1_000_000), [])

    def test_an_ended_node_is_never_lost(self):
        d = LossDetector(2, 200)
        d.arrived(0, 0)
        d.arrived(1, 0)
        d.end(1)
        d.arrived(0, 300_000)
        self.assertEqual(d.check(300_000), [])

    def test_complete_until(self):
        self.assertEqual(complete_until(1_000_000, 4_000, 100_000), 996_000)


if __name__ == "__main__":
    unittest.main()
