#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of the GPU projector through its Python module, recon_cuda (Chapter 48).

The projection and reconstruction tests of tools/test_recon.py run again with recon_cuda in place
of the numpy projector, on the device in MINIDAQ_RECON_CUDA_DEVICE ("cpu" unless set; "cuda" on a
machine with a GPU), in double precision; then its single precision is compared line by line with
recon_cpp on MiniDAQ's geometry, and the module is given what it must refuse. CTest sets
MINIDAQ_RECON_CUDA and MINIDAQ_RECON_CPP to the modules' build directories.

    MINIDAQ_RECON_CUDA=build/debug/recon MINIDAQ_RECON_CPP=build/debug/recon \\
        recon/tests/test_recon_cuda.py
"""
import os
import pathlib
import sys
import unittest

try:
    import numpy as np
except ImportError:
    print("numpy is not installed: skipped")
    sys.exit(77)

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
where = os.environ.get("MINIDAQ_RECON_CUDA")
if where:
    sys.path.insert(0, where)

import recon_cuda  # noqa: E402
import test_recon as base  # noqa: E402
from test_recon import header, mlem, project  # noqa: E402

DEVICE = os.environ.get("MINIDAQ_RECON_CUDA_DEVICE", "cpu")


# [snippet:adapter]
class CudaProjector:
    """tools/recon's Projector interface on recon_cuda (as project.CppProjector is on recon_cpp)."""

    def __init__(self, s_mm, phi, n=128, pixel_mm=2.0, threads=0, device=DEVICE,
                 precision="double"):
        self._p = recon_cuda.Projector(s_mm, phi, n, pixel_mm, threads, device, precision)
        self.n, self.pixel_mm = n, float(pixel_mm)
        self.shape = tuple(np.shape(s_mm))

    def forward(self, image, views=None):
        return self._p.forward(image, None if views is None else [int(v) for v in views])

    def back(self, sino, views=None):
        return self._p.back(sino, None if views is None else [int(v) for v in views])

    def pixel_centers(self):
        c = (np.arange(self.n) - (self.n - 1) / 2.0) * self.pixel_mm
        return np.meshgrid(c, c, indexing="xy")
# [/snippet:adapter]


def gpu(s, phi, n=128, pixel_mm=2.0):
    return CudaProjector(s, phi, n=n, pixel_mm=pixel_mm, threads=4)


class GpuProjection(base.Projection):
    make = staticmethod(gpu)


class GpuReconstruction(base.Reconstruction):
    make = staticmethod(gpu)


class SameAsCpp(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        project.load_cpp()
        cls.s, cls.phi = project.bin_lines(header(), radius_mm=156.0)
        cls.cc = project.CppProjector(cls.s, cls.phi, n=128, pixel_mm=2.0, threads=4)
        cls.single = CudaProjector(cls.s, cls.phi, precision="single", threads=4)

    def test_single_precision_gives_recon_cpps_projections(self):
        # REQ: SRS-REC-011, SRS-REC-012
        rng = np.random.default_rng(48)
        x = rng.random((128, 128))
        # CR-0053, CR-0054: the bound of a line's 2 n additions in single precision, n = 128 pixels.
        tolerance = 2 * 128 * 2.0 ** -24
        a, b = self.cc.forward(x), self.single.forward(x)
        self.assertLess(np.abs(a - b).max() / np.abs(a).max(), tolerance)
        y = rng.random(a.shape)
        a, b = self.cc.back(y), self.single.back(y)
        self.assertLess(np.abs(a - b).max() / np.abs(a).max(), tolerance)

    def test_osem_in_single_precision_gives_recon_cpps_image(self):
        # REQ: SRS-REC-014
        xs, ys = self.single.pixel_centers()
        truth = ((xs ** 2 + ys ** 2) <= 80.0 ** 2) * 1.0 + ((xs - 30) ** 2 + ys ** 2 <= 100) * 3.0
        rng = np.random.default_rng(49)
        mult = rng.uniform(0.5, 1.0, self.cc.shape)
        y = rng.poisson(mlem.expected(truth, self.cc, mult, 0.3)).astype(float)
        a = mlem.osem(y, self.cc, mult, 0.3, 10, n_subsets=4)
        b = mlem.osem(y, self.single, mult, 0.3, 10, n_subsets=4)
        self.assertLess(np.abs(a - b).max() / a.max(), 1e-3)


class TheBoundary(unittest.TestCase):
    def test_refuses_what_does_not_fit(self):
        # REQ: SRS-REC-015
        s, phi = project.bin_lines(header())
        p = CudaProjector(s, phi, n=32, pixel_mm=8.0)
        with self.assertRaisesRegex(ValueError, "image must be 32 x 32, got 32 x 31"):
            p.forward(np.zeros((32, 31)))
        with self.assertRaisesRegex(ValueError, "sinogram must be 2 x"):
            p.back(np.zeros(s.shape), views=[0, 1])
        with self.assertRaises(IndexError):
            p.forward(np.zeros((32, 32)), views=[0, 192])
        with self.assertRaisesRegex(ValueError, "device must be"):
            recon_cuda.Projector(s, phi, 32, 8.0, 0, "gpu", "single")
        with self.assertRaisesRegex(ValueError, "precision must be"):
            recon_cuda.Projector(s, phi, 32, 8.0, 0, "cpu", "half")

    def test_cuda_is_refused_without_a_device(self):
        # REQ: SRS-REC-015
        s, phi = project.bin_lines(header())
        if recon_cuda.cuda_available():
            self.skipTest("a CUDA device is present: " + recon_cuda.cuda_status())
        with self.assertRaisesRegex(RuntimeError, "no CUDA device"):
            recon_cuda.Projector(s, phi, 32, 8.0, 0, "cuda", "single")

    def test_converts_other_dtypes_and_leaves_inputs_alone(self):
        # REQ: SRS-REC-015
        s, phi = project.bin_lines(header())
        p = CudaProjector(s, phi, n=32, pixel_mm=8.0)
        x = np.random.default_rng(3).random((32, 32))
        keep = x.copy()
        want = p.forward(x)
        np.testing.assert_array_equal(p.forward(np.asfortranarray(x)), want)
        np.testing.assert_allclose(p.forward(x.astype(np.float32)), want, rtol=1e-6)
        np.testing.assert_array_equal(x, keep)


if __name__ == "__main__":
    unittest.main()
