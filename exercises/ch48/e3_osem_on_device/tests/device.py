# SPDX-License-Identifier: MIT
"""Exercise 48.3: a model of a GPU's memory, for counting what OSEM copies. Given, not to change.

A Device holds arrays the host cannot read: a DeviceArray is a handle, and its values reach the
host only through Device.download, which counts the bytes, as every copy over the bus costs time.
The device computes what MiniDAQ's GPU projector computes: forward and back projections of a
subset of the sinogram's rows, and element-wise arithmetic, all on the device.
"""
import numpy as np


class DeviceArray:
    __slots__ = ("_values",)

    def __init__(self, values):
        self._values = values

    @property
    def shape(self):
        return self._values.shape

    def __array__(self, *args, **kwargs):
        raise TypeError("a DeviceArray lives on the device: Device.download it first")


class Device:
    """system: the system matrix, rows = sinogram bins (rows of `bins`), columns = pixels."""

    def __init__(self, system, bins):
        self._a = np.asarray(system, dtype=np.float64)
        self.bins = bins
        self.bytes_to_device = 0
        self.bytes_to_host = 0
        self.launches = 0

    def upload(self, host):
        host = np.ascontiguousarray(host, dtype=np.float64)
        self.bytes_to_device += host.nbytes
        return DeviceArray(host.copy())

    def download(self, array):
        self.bytes_to_host += array._values.nbytes
        return array._values.copy()

    def full(self, shape, value):
        """An array made on the device: nothing crosses the bus."""
        self.launches += 1
        return DeviceArray(np.full(shape, float(value)))

    def _rows(self, views):
        return np.concatenate([np.arange(v * self.bins, (v + 1) * self.bins) for v in views])

    def forward(self, image, views):
        """The projection of `image` along the rows of the views `views`, one row per view."""
        self.launches += 1
        rows = self._rows(views)
        return DeviceArray((self._a[rows] @ image._values).reshape(len(views), self.bins))

    def back(self, sino, views):
        """The backprojection of `sino`, whose row k belongs to view views[k]."""
        self.launches += 1
        rows = self._rows(views)
        return DeviceArray(self._a[rows].T @ sino._values.reshape(-1))

    def rows(self, sino, views):
        """The rows of a sinogram on the device that belong to `views`, on the device."""
        self.launches += 1
        return DeviceArray(sino._values[list(views)])

    def ratio(self, measured, estimate, eps=1e-12):
        """measured / estimate where the estimate is above eps, else 0."""
        self.launches += 1
        e = estimate._values
        return DeviceArray(np.where(e > eps, measured._values / np.maximum(e, eps), 0.0))

    def update(self, image, correction, sensitivity, eps=1e-12):
        """image * correction / sensitivity where the sensitivity is above eps, else 0."""
        self.launches += 1
        s = sensitivity._values
        return DeviceArray(np.where(s > eps, image._values * correction._values / np.maximum(s, eps),
                                    0.0))
