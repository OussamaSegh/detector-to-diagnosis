#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Chapter 48 measurements: the GPU projector's CPU path (recon_cuda, device "cpu") against the
C++ projector (recon_cpp) on MiniDAQ's sinogram, and how far apart their results are.

    measurements/part12/ch48/cpu_path.py build/release/recon > cpu_path.txt

Geometry: 192 views of 227 bins, lines at 156 mm, 128 x 128 pixels of 2 mm (Chapter 29). Times
are the median of 7 runs (3 for OSEM, 4 iterations of 8 subsets). No GPU was available: these
are the CPU path's numbers, which say what the kernels cost on a CPU, not on a GPU.
"""
import hashlib
import os
import pathlib
import platform
import statistics
import sys
import time

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(pathlib.Path(sys.argv[1]).resolve()))
os.environ.setdefault("MINIDAQ_RECON_CPP", sys.argv[1])

import recon_cuda  # noqa: E402
from tools.recon import mlem, project, sinogram as sg  # noqa: E402


def median_time(f, runs=7):
    times = []
    for _ in range(runs):
        t = time.perf_counter()
        f()
        times.append(time.perf_counter() - t)
    return statistics.median(times)


class Gpu:
    def __init__(self, s, phi, threads, precision):
        self._p = recon_cuda.Projector(s, phi, 128, 2.0, threads, "cpu", precision)
        self.n, self.pixel_mm, self.shape = 128, 2.0, tuple(s.shape)

    def forward(self, image, views=None):
        return self._p.forward(image, None if views is None else [int(v) for v in views])

    def back(self, sino, views=None):
        return self._p.back(sino, None if views is None else [int(v) for v in views])


def main():
    project.load_cpp()
    h = sg.Header(path=None, radial_bins=227, views=192, slices=1, tof_bins=1, first_r=-113,
                  max_ring_difference=0, fov_radius_mm=120.0, files={})
    s, phi = project.bin_lines(h, radius_mm=156.0)
    rng = np.random.default_rng(48)
    x = rng.random((128, 128))
    y = rng.random(s.shape)
    print(f"machine: {platform.machine()}, {os.cpu_count()} logical CPUs; "
          f"{recon_cuda.cuda_status()}")
    print("projector                  threads  forward ms  back ms   OSEM s")
    results = {}
    for name, make in (("recon_cpp (double)", lambda t: project.CppProjector(s, phi, n=128,
                                                                               pixel_mm=2.0,
                                                                               threads=t)),
                       ("GPU kernels, CPU, single", lambda t: Gpu(s, phi, t, "single")),
                       ("GPU kernels, CPU, double", lambda t: Gpu(s, phi, t, "double"))):
        for t in (1, 2, 4):
            p = make(t)
            fwd = median_time(lambda: p.forward(x))
            bck = median_time(lambda: p.back(y))
            ybar = p.forward(np.ones((128, 128))) * 50.0
            counts = np.random.default_rng(1).poisson(ybar).astype(float)
            ones, zeros = np.ones_like(counts), np.zeros_like(counts)
            osem = median_time(lambda: mlem.osem(counts, p, ones, zeros, iterations=4, n_subsets=8),
                               runs=3)
            print(f"{name:26s} {t:7d} {fwd * 1e3:11.1f} {bck * 1e3:8.1f} {osem:8.3f}")
            results[name, t] = p
    ref = results["recon_cpp (double)", 4]
    fr, br = ref.forward(x), ref.back(y)
    print("largest difference from recon_cpp, relative to the largest value:")
    for name in ("GPU kernels, CPU, single", "GPU kernels, CPU, double"):
        p = results[name, 4]
        f = np.max(np.abs(p.forward(x) - fr)) / np.max(np.abs(fr))
        b = np.max(np.abs(p.back(y) - br)) / np.max(np.abs(br))
        print(f"  {name}: forward {f:.2e}, back {b:.2e}")
    print("backprojection hashes, GPU kernels on the CPU, single precision, 1 to 4 threads:")
    for t in (1, 2, 4):
        digest = hashlib.sha256(results["GPU kernels, CPU, single", t].back(y).tobytes())
        print(f"  {t}: {digest.hexdigest()[:16]}")


if __name__ == "__main__":
    main()
