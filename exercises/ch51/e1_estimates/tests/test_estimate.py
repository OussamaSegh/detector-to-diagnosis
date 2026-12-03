# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 51.1."""
import unittest

from estimate import quantile, ratios, single, total

# Ten past tasks of a team: (estimated days, actual days). Most ran over, two ran far over.
HISTORY = [(2, 2), (3, 4), (1, 1.5), (5, 6), (2, 3), (4, 4), (1, 2), (3, 3.5), (2, 5), (5, 15)]


class Ratios(unittest.TestCase):
    def test_actual_over_estimate_sorted(self):
        self.assertEqual(ratios([(2, 3), (4, 4), (1, 0.5)]), [0.5, 1.0, 1.5])

    def test_an_estimate_of_nothing_is_refused(self):
        with self.assertRaises(ValueError):
            ratios([(2, 3), (0, 1)])
        with self.assertRaises(ValueError):
            ratios([])


class Quantile(unittest.TestCase):
    def test_nearest_rank(self):
        values = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
        self.assertEqual(quantile(values, 0.5), 5)
        self.assertEqual(quantile(values, 0.8), 8)
        self.assertEqual(quantile(values, 0.85), 9)
        self.assertEqual(quantile(values, 1.0), 10)
        self.assertEqual(quantile([4], 0.1), 4)

    def test_p_is_a_probability(self):
        for p in (0, -0.1, 1.1):
            with self.assertRaises(ValueError):
                quantile([1, 2], p)


class Single(unittest.TestCase):
    def test_a_range_from_the_teams_own_ratios_rounded_up_to_half_days(self):
        # Ratios sorted: 1.0, 1.0, 1.1667, 1.2, 1.3333, 1.5, 1.5, 2.0, 2.5, 3.0
        self.assertEqual(single(4, HISTORY), (5.5, 8.0))
        self.assertEqual(single(4, HISTORY, p=(0.5, 0.9)), (5.5, 10.0))


class Total(unittest.TestCase):
    def test_the_same_seed_gives_the_same_total(self):
        tasks = [3, 2, 5, 1, 4]
        self.assertEqual(total(tasks, HISTORY, 0.8, seed=7), total(tasks, HISTORY, 0.8, seed=7))

    def test_a_history_without_spread_gives_the_scaled_sum(self):
        flat = [(2, 3), (4, 6), (1, 1.5)]
        self.assertEqual(total([3, 2, 5], flat, 0.8), 15.0)

    def test_the_p80_of_a_sum_is_less_than_the_sum_of_p80s(self):
        tasks = [3, 2, 5, 1, 4, 2, 3, 1, 2, 4]
        whole = total(tasks, HISTORY, 0.8, seed=1)
        added = sum(single(t, HISTORY, p=(0.8,))[0] for t in tasks)
        self.assertLess(whole, added)
        self.assertGreater(whole, sum(tasks))

    def test_the_total_is_rounded_up_to_half_days(self):
        self.assertEqual(total([3, 2, 5, 1, 4], HISTORY, 0.8, seed=1) * 2 % 1, 0)


if __name__ == "__main__":
    unittest.main()
