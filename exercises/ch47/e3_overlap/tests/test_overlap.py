# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 47.3: overlapping copies and kernels with streams."""
import unittest

from overlap import best_case, makespan, timeline

# A reconstruction step as an example: 4 ms to copy in, 8 ms of kernels, 4 ms to copy out.
H2D, K, D2H = 4.0, 8.0, 4.0


class Overlap(unittest.TestCase):
    def test_one_stream_is_serial(self):
        self.assertEqual(makespan(4, H2D, K, D2H, streams=1), 16.0)
        self.assertEqual(makespan(1, H2D, K, D2H, streams=4), 16.0)  # one chunk: nothing to overlap

    def test_four_streams_and_two_copy_engines(self):
        self.assertEqual(makespan(4, H2D, K, D2H, streams=4), 10.0)
        ops = {(op.stage, op.chunk): op for op in timeline(4, H2D, K, D2H, streams=4)}
        self.assertEqual((ops["K", 1].start, ops["K", 1].end), (3.0, 5.0))  # waits for the engine
        self.assertEqual((ops["D2H", 3].start, ops["D2H", 3].end), (9.0, 10.0))

    def test_two_streams_reuse_each_stream_in_order(self):
        self.assertEqual(makespan(4, H2D, K, D2H, streams=2), 10.0)
        ops = {(op.stage, op.chunk): op for op in timeline(4, H2D, K, D2H, streams=2)}
        self.assertEqual(ops["H2D", 2].start, 4.0)  # after chunk 0's D2H, in the same stream

    def test_one_copy_engine_and_the_issue_order(self):
        # Chunk 0's D2H, issued before chunk 1's H2D, holds the only copy engine until it can run.
        self.assertEqual(makespan(4, H2D, K, D2H, streams=4, copy_engines=1), 16.0)
        self.assertEqual(makespan(4, H2D, K, D2H, streams=4, copy_engines=1, order="breadth"), 10.0)

    def test_the_bound(self):
        self.assertEqual(best_case(H2D, K, D2H), 8.0)
        many = makespan(64, H2D, K, D2H, streams=8)
        self.assertGreater(many, best_case(H2D, K, D2H))
        self.assertLess(many, 8.5)

    def test_refuses_what_is_not_a_schedule(self):
        with self.assertRaises(ValueError):
            timeline(0, H2D, K, D2H)
        with self.assertRaises(ValueError):
            timeline(4, H2D, K, D2H, copy_engines=3)
        with self.assertRaises(ValueError):
            timeline(4, H2D, K, D2H, order="random")


if __name__ == "__main__":
    unittest.main()
