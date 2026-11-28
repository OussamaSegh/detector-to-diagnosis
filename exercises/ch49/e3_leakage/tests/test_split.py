# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 49.3: a validation set without leakage."""
import unittest

import numpy as np

from split import split
from subjects import SLICES, nearest_neighbour_mse, subjects


class Split(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.noisy, cls.clean, cls.subject = subjects(40, seed=4)

    def test_no_subject_is_on_both_sides(self):
        train, val = split(self.subject, 0.25, seed=1)
        self.assertFalse(set(self.subject[train]) & set(self.subject[val]))

    def test_every_slice_is_used_once(self):
        train, val = split(self.subject, 0.25, seed=1)
        self.assertEqual(sorted(np.concatenate([train, val]).tolist()),
                         list(range(len(self.subject))))
        self.assertEqual(len(val), 10 * SLICES)  # a quarter of 40 subjects

    def test_the_honest_estimate_is_worse_than_the_leaked_one(self):
        # A random split of the slices, as the starter makes, for comparison.
        rng = np.random.default_rng(1)
        order = rng.permutation(len(self.subject))
        leaked = nearest_neighbour_mse(self.noisy, self.clean, order[60:], order[:60])
        train, val = split(self.subject, 0.25, seed=1)
        honest = nearest_neighbour_mse(self.noisy, self.clean, train, val)
        self.assertGreater(honest, 3.0 * leaked, f"honest {honest:.4f}, leaked {leaked:.4f}")


if __name__ == "__main__":
    unittest.main()
