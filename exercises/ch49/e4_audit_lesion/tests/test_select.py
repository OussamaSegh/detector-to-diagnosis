# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 49.4: the agent's choice of denoiser, reviewed."""
import unittest

import numpy as np

from lesions import CANDIDATES, gaussian, lesion_set, smooth_set
from select_model import choose, psnr


def recovery(images, lesion, background):
    r = [(im[le].mean() / im[bg].mean() - 1.0) / 2.0
         for im, le, bg in zip(images, lesion, background)]
    return float(np.mean(r))


class Selection(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.validation = smooth_set(64, seed=1)
        cls.lesions = lesion_set(64, seed=2)
        cls.chosen = choose(CANDIDATES, cls.validation, cls.lesions)

    def test_agents_test_the_chosen_denoiser_gains_3_db(self):
        noisy, clean = self.validation
        self.assertGreater(psnr(gaussian(noisy, self.chosen), clean), psnr(noisy, clean) + 3.0)

    def test_the_chosen_denoiser_keeps_small_lesions(self):
        noisy, _, lesion, background = self.lesions
        self.assertGreaterEqual(recovery(gaussian(noisy, self.chosen), lesion, background), 0.8,
                                f"sigma {self.chosen}")

    def test_it_is_the_best_that_keeps_them(self):
        # Among the candidates that keep 80% of the contrast, none has a better PSNR.
        noisy, clean = self.validation
        l_noisy, _, lesion, background = self.lesions
        for s in CANDIDATES:
            if recovery(gaussian(l_noisy, s), lesion, background) >= 0.8:
                self.assertLessEqual(psnr(gaussian(noisy, s), clean),
                                     psnr(gaussian(noisy, self.chosen), clean))

    def test_the_contrast_recovery_of_known_images(self):
        from select_model import contrast_recovery
        _, clean, lesion, background = self.lesions
        self.assertAlmostEqual(contrast_recovery(clean, lesion, background), 1.0)
        flat = np.ones_like(clean)
        self.assertAlmostEqual(contrast_recovery(flat, lesion, background), 0.0)


if __name__ == "__main__":
    unittest.main()
