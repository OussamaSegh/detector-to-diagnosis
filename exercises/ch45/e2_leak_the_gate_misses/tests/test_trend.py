# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 45.2, on synthetic soaks with a known leak."""
import random
import unittest

from trend import pooled_slope, verdict


def block(start_s, minutes, leak_mib_h, level, step_s=60, seed=0):
    """Samples of one run: a level, a leak, and a noise uniform in [-0.3, 0.3] MiB from a fixed
    seed, the same on every run of the tests."""
    rng = random.Random(seed)
    out = []
    for k in range(int(minutes * 60 / step_s) + 1):
        t = start_s + k * step_s
        out.append((t, level + leak_mib_h * (t - start_s) / 3600.0 + rng.uniform(-0.3, 0.3)))
    return out


def soak(leak):
    # Five candidate blocks of 20 minutes, interleaved with the previous release's: the candidate
    # runs at 0, 40, 80, 120 and 160 minutes, restarted each time.
    return [block(i * 2400, 20, leak, 60.0 + (i % 2), seed=100 * i) for i in range(5)]


class Trend(unittest.TestCase):
    def test_the_slope_is_pooled_within_blocks(self):
        slope, se = pooled_slope(soak(3.0))
        self.assertAlmostEqual(slope, 3.0, delta=3 * se)
        self.assertGreater(se, 0.05)
        self.assertLess(se, 0.3)

    def test_the_leak_fails_the_soak_though_one_line_is_flat(self):
        blocks = soak(3.0)
        everything = [s for b in blocks for s in b]
        xs = [t for t, _ in everything]
        ys = [y for _, y in everything]
        mx, my = sum(xs) / len(xs), sum(ys) / len(ys)
        one_line = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sum((x - mx) ** 2 for x in xs) * 3600
        self.assertLess(abs(one_line), 0.5)  # what the starter sees
        self.assertEqual(verdict(blocks), "fail")

    def test_a_steady_server_passes(self):
        self.assertEqual(verdict(soak(0.0)), "pass")
        slope, se = pooled_slope(soak(0.0))
        self.assertLess(abs(slope), 3 * se)

    def test_the_gate_s_minute_cannot_decide(self):
        gate_run = [block(0, 1, 3.0, 60.0, step_s=10, seed=7)]
        slope, se = pooled_slope(gate_run)
        self.assertGreater(se, 10.0)
        self.assertEqual(verdict(gate_run), "undecided")
        self.assertEqual(verdict([block(0, 1, 0.0, 60.0, step_s=10, seed=9)]), "undecided")

    def test_degenerate_input(self):
        self.assertIsNone(pooled_slope([]))
        self.assertIsNone(pooled_slope([[(0, 1.0)], [(5, 2.0)]]))
        self.assertIsNone(pooled_slope([[(0, 1.0), (0, 2.0), (0, 3.0)]]))
        self.assertEqual(verdict([]), "undecided")


if __name__ == "__main__":
    unittest.main()
