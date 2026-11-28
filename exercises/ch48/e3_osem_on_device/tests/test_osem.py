# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 48.3: OSEM with the image kept on the device."""
import unittest

import numpy as np

from device import Device
from osem import osem, osem_host

VIEWS, BINS, PIXELS = 24, 20, 100  # a small system: 480 lines through 10 x 10 pixels


def system():
    rng = np.random.default_rng(48)
    a = rng.random((VIEWS * BINS, PIXELS))
    return np.where(a > 0.8, a, 0.0)  # sparse, as a projector's matrix is


def measured(a):
    truth = np.zeros(PIXELS)
    truth[33:37] = 4.0
    truth[60:70] = 1.0
    rng = np.random.default_rng(3)
    return rng.poisson(a @ truth * 10.0).astype(np.float64).reshape(VIEWS, BINS)


class OsemOnTheDevice(unittest.TestCase):
    def setUp(self):
        self.a = system()
        self.sino = measured(self.a)

    def test_the_image_is_the_hosts(self):
        dev = Device(self.a, BINS)
        image = osem(dev, self.sino, PIXELS, subsets=4, iterations=5)
        expected = osem_host(self.a, BINS, self.sino, PIXELS, subsets=4, iterations=5)
        np.testing.assert_allclose(image, expected, rtol=1e-12, atol=1e-12)

    def test_the_sinogram_crosses_once_and_the_image_once(self):
        dev = Device(self.a, BINS)
        image = osem(dev, self.sino, PIXELS, subsets=4, iterations=5)
        self.assertEqual(dev.bytes_to_device, self.sino.nbytes)
        self.assertEqual(dev.bytes_to_host, image.nbytes)

    def test_the_copies_do_not_grow_with_the_iterations(self):
        few, many = Device(self.a, BINS), Device(self.a, BINS)
        osem(few, self.sino, PIXELS, subsets=4, iterations=1)
        osem(many, self.sino, PIXELS, subsets=4, iterations=10)
        self.assertEqual(few.bytes_to_device + few.bytes_to_host,
                         many.bytes_to_device + many.bytes_to_host)
        self.assertGreater(many.launches, few.launches)


if __name__ == "__main__":
    unittest.main()
