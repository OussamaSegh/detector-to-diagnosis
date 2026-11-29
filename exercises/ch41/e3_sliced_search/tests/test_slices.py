# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 41.3."""
import random
import unittest

from search import coincidences
from slices import boundaries, sliced


def run(rng, n, mean_gap):
    t, out = 0, []
    for _ in range(n):
        t += int(rng.expovariate(1 / mean_gap))
        out.append((t, rng.randrange(1000)))
    return out


class Slices(unittest.TestCase):
    def test_the_slices_give_the_whole_runs_coincidences(self):
        rng = random.Random(4103)
        for case in range(300):
            window = rng.choice([2, 4, 10])
            singles = run(rng, rng.randint(0, 400), rng.choice([2, 4, 8]))
            slice_ps = rng.choice([7, 20, 50, 200])
            with self.subTest(case=case):
                self.assertEqual(sliced(singles, slice_ps, window), coincidences(singles, window))

    def test_a_pair_across_a_nominal_boundary_is_found_once(self):
        singles = [(95, 1), (101, 2), (300, 3), (303, 4)]
        self.assertEqual(sliced(singles, 100, 10), [((95, 1), (101, 2)), ((300, 3), (303, 4))])
        three = [(98, 1), (102, 2), (106, 3)]  # a multiple across the boundary: no pair
        self.assertEqual(sliced(three, 100, 10), [])

    def test_every_boundary_is_at_a_gap_longer_than_the_window(self):
        rng = random.Random(7)
        singles = run(rng, 2000, 3)
        b = boundaries(singles, 50, 4)
        self.assertGreater(len(b), 20, "the run is long enough to be cut")
        self.assertEqual(b[0], 0)
        for i in b[1:]:
            self.assertGreater(singles[i][0] - singles[i - 1][0], 4)
        self.assertEqual(boundaries([], 50, 4), [])


if __name__ == "__main__":
    unittest.main()
