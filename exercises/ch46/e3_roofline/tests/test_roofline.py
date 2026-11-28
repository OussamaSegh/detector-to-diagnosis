# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 46.3: a roofline of the backprojector."""
import unittest

from roofline import attainable, back_counts, back_counts_cached, bound, gflops, intensity, ridge

N, LINES = 128, 192 * 227  # MiniDAQ's image and sinogram (Chapter 29)


class Roofline(unittest.TestCase):
    def test_the_roof_is_the_lower_of_the_two(self):
        self.assertEqual(attainable(50.0, 10.0, 0.25), 2.5)
        self.assertEqual(attainable(50.0, 10.0, 30.0), 50.0)
        self.assertEqual(ridge(50.0, 10.0), 5.0)
        self.assertEqual(attainable(50.0, 10.0, ridge(50.0, 10.0)), 50.0)

    def test_the_backprojector_from_memory(self):
        flops, nbytes = back_counts(N, LINES)
        self.assertEqual(flops, 44_630_016)
        self.assertEqual(nbytes, 178_520_064)  # 32 bytes a step: two pixels read and written
        self.assertEqual(intensity(flops, nbytes), 0.25)
        self.assertEqual(bound(50.0, 10.0, 0.25), "memory")

    def test_the_backprojector_from_cache(self):
        flops, nbytes = back_counts_cached(N, LINES, threads=4)
        self.assertEqual(nbytes, 348_672 + 1_048_576 + 131_072)
        self.assertAlmostEqual(intensity(flops, nbytes), 29.2020, places=4)
        self.assertEqual(bound(50.0, 10.0, intensity(flops, nbytes)), "compute")
        # More threads, more images to write and add: the intensity falls.
        _, more = back_counts_cached(N, LINES, threads=16)
        self.assertGreater(more, nbytes)

    def test_single_precision_halves_the_bytes(self):
        self.assertEqual(back_counts(N, LINES, word=4)[1] * 2, back_counts(N, LINES)[1])

    def test_a_measured_speed(self):
        self.assertAlmostEqual(gflops(44_630_016, 0.015), 2.9753, places=4)


if __name__ == "__main__":
    unittest.main()
