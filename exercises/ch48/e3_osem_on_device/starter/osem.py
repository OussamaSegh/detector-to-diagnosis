# SPDX-License-Identifier: MIT
"""Exercise 48.3, the starter: OSEM that projects on the device and computes the rest on the host,
as a first port often does. Its image is right; every subset copies the image to the device and
the projections back.

TODO: keep the measured sinogram, the image and the sensitivities on the device (Device.upload
once, Device.full, Device.rows, Device.ratio, Device.update), and download the image once.
"""
import numpy as np


def subsets_of(views, subsets):
    return [list(range(m, views, subsets)) for m in range(subsets)]


def osem(device, sino, n_pixels, subsets, iterations):
    image = np.ones(n_pixels)
    for _ in range(iterations):
        for g in subsets_of(sino.shape[0], subsets):
            d_image = device.upload(image)
            estimate = device.download(device.forward(d_image, g)).reshape(-1)
            m = sino[g].reshape(-1)
            r = np.where(estimate > 1e-12, m / np.maximum(estimate, 1e-12), 0.0)
            correction = device.download(device.back(device.upload(r), g))
            s = device.download(device.back(device.upload(np.ones(r.size)), g))
            image = np.where(s > 1e-12, image * correction / np.maximum(s, 1e-12), 0.0)
    return image


def osem_host(system, bins, sino, n_pixels, subsets, iterations):
    a = np.asarray(system, dtype=np.float64)
    image = np.ones(n_pixels)
    for _ in range(iterations):
        for g in subsets_of(sino.shape[0], subsets):
            rows = np.concatenate([np.arange(v * bins, (v + 1) * bins) for v in g])
            sub = a[rows]
            estimate = sub @ image
            m = sino[g].reshape(-1)
            r = np.where(estimate > 1e-12, m / np.maximum(estimate, 1e-12), 0.0)
            s = sub.T @ np.ones(len(rows))
            image = np.where(s > 1e-12, image * (sub.T @ r) / np.maximum(s, 1e-12), 0.0)
    return image
