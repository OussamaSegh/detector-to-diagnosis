# SPDX-License-Identifier: MIT
"""Chapter 48 measurements: the bytes each OSEM of Exercise 48.3 copies, for MiniDAQ's size in
single precision (192 views of 227 bins, 128 x 128 pixels), 4 iterations of 8 subsets. A device
that knows only shapes stands in for tests/device.py's, which needs the system matrix."""
import importlib.util
import pathlib
import sys

import numpy as np

EX = pathlib.Path(__file__).resolve().parents[3] / "exercises/ch48/e3_osem_on_device"
VIEWS, BINS, N, WORD = 192, 227, 128, 4


class Shape:
    def __init__(self, shape):
        self.shape = shape


class ShapeDevice:
    def __init__(self):
        self.bins, self.bytes_to_device, self.bytes_to_host = BINS, 0, 0

    def upload(self, host):
        self.bytes_to_device += int(np.prod(np.shape(host))) * WORD
        return Shape(np.shape(host))

    def download(self, a):
        self.bytes_to_host += int(np.prod(a.shape)) * WORD
        return np.ones(a.shape)

    def full(self, shape, value):
        return Shape(shape)

    def forward(self, image, views):
        return Shape((len(views), BINS))

    def back(self, sino, views):
        return Shape((N * N,))

    def rows(self, sino, views):
        return Shape((len(views), BINS))

    def ratio(self, m, e, eps=1e-12):
        return Shape(e.shape)

    def update(self, image, c, s, eps=1e-12):
        return Shape(image.shape)


for variant in ("starter", "solution"):
    spec = importlib.util.spec_from_file_location(f"osem_{variant}", EX / variant / "osem.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    dev = ShapeDevice()
    mod.osem(dev, np.zeros((VIEWS, BINS)), N * N, subsets=8, iterations=4)
    print(f"{variant}: {dev.bytes_to_device} bytes to the device, {dev.bytes_to_host} back, "
          f"{dev.bytes_to_device + dev.bytes_to_host} in all", file=sys.stdout)
