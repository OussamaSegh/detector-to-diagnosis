# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 42.1."""
import unittest

from loss import LossDetector

MS = 1_000_000


class Loss(unittest.TestCase):
    def test_lost_after_the_timeout_and_not_before(self):
        d = LossDetector(2, 200 * MS)
        d.arrived(0, 0)
        d.arrived(1, 0)
        for t in range(10, 200, 10):
            d.arrived(0, t * MS)
            self.assertEqual(d.check(t * MS), [], f"{t} ms")
        d.arrived(0, 200 * MS)
        self.assertEqual(d.check(200 * MS), [1])
        self.assertEqual(d.state(1), "lost")
        self.assertEqual(d.check(400 * MS), [])
        self.assertEqual(d.state(0), "silent", "the only open node is quiet: the run is idle")

    def test_none_is_lost_while_every_node_is_silent(self):
        d = LossDetector(3, 200 * MS)
        d.arrived(0, 0)
        self.assertEqual(d.check(5_000 * MS), [])
        self.assertEqual([d.state(n) for n in range(3)], ["silent"] * 3)

    def test_after_a_silence_the_others_count_from_the_resumption(self):
        d = LossDetector(2, 200 * MS)
        d.arrived(0, 0)
        d.arrived(1, 0)
        self.assertEqual(d.check(5_000 * MS), [])
        d.arrived(0, 5_010 * MS)
        self.assertEqual(d.check(5_020 * MS), [], "node 1 has been quiet for 20 ms of activity")
        d.arrived(0, 5_100 * MS)
        self.assertEqual(d.check(5_199 * MS), [], "silence counts from the idle run's last check")
        d.arrived(0, 5_199 * MS)
        self.assertEqual(d.check(5_200 * MS), [1])

    def test_an_ended_node_is_never_lost_and_a_lost_one_stays_lost(self):
        d = LossDetector(3, 100 * MS)
        d.arrived(0, 0)
        d.arrived(1, 0)
        d.arrived(2, 0)
        d.end(2)
        d.arrived(0, 150 * MS)
        self.assertEqual(d.check(150 * MS), [1])
        self.assertEqual(d.state(2), "ended")
        d.arrived(1, 160 * MS)
        self.assertEqual(d.check(160 * MS), [])
        self.assertEqual(d.state(1), "lost", "a node that comes back stays lost until the next run")
        d.end(1)
        self.assertEqual(d.state(1), "lost")

    def test_the_clock_starts_at_the_first_call(self):
        d = LossDetector(2, 100 * MS)
        self.assertEqual(d.check(10_000 * MS), [], "the run starts now, not at time zero")
        d.arrived(0, 10_050 * MS)
        self.assertEqual(d.check(10_060 * MS), [])


if __name__ == "__main__":
    unittest.main()
