# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 49.2: a denoiser for low-count images, trained in numpy."""
import unittest

import numpy as np

from denoiser import apply, train
from nn import mse
from phantoms import dataset


class Denoiser(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.noisy, cls.clean = dataset(256, seed=1)          # training
        cls.v_noisy, cls.v_clean = dataset(64, seed=2)       # validation: other phantoms
        cls.params, cls.history = train(cls.noisy, cls.clean, epochs=15, seed=0)

    def test_the_training_loss_falls(self):
        self.assertLess(self.history[-1], 0.5 * self.history[0])

    def test_it_removes_most_of_the_noise_on_images_it_has_not_seen(self):
        before = mse(self.v_noisy, self.v_clean)[0]
        after = mse(apply(self.params, self.v_noisy), self.v_clean)[0]
        self.assertLess(after, 0.4 * before, f"validation MSE {after:.4f}, input {before:.4f}")

    def test_the_same_seed_gives_the_same_bits(self):
        again, history = train(self.noisy[:32], self.clean[:32], epochs=1, seed=5)
        same, history2 = train(self.noisy[:32], self.clean[:32], epochs=1, seed=5)
        self.assertEqual(history, history2)
        for (w1, b1), (w2, b2) in zip(again, same):
            np.testing.assert_array_equal(w1, w2)
            np.testing.assert_array_equal(b1, b2)


if __name__ == "__main__":
    unittest.main()
