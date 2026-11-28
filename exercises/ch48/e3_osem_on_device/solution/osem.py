# SPDX-License-Identifier: MIT
"""Exercise 48.3, a solution: OSEM with every array on the device from the first iteration to the
last. The sinogram crosses the bus once, the image once, back; the sensitivity of each subset is
computed on the device too."""
import numpy as np


def subsets_of(views, subsets):
    """The views of subset m: m, m + subsets, m + 2 subsets, ..."""
    return [list(range(m, views, subsets)) for m in range(subsets)]


# [snippet:osem]
def osem(device, sino, n_pixels, subsets, iterations):
    views = sino.shape[0]
    groups = subsets_of(views, subsets)
    measured = device.upload(sino)                       # the only copy to the device
    image = device.full((n_pixels,), 1.0)                # made on the device
    ones = device.full((views, device.bins), 1.0)
    sensitivity = [device.back(device.rows(ones, g), g) for g in groups]
    for _ in range(iterations):
        for g, s in zip(groups, sensitivity):
            estimate = device.forward(image, g)
            correction = device.back(device.ratio(device.rows(measured, g), estimate), g)
            image = device.update(image, correction, s)
    return device.download(image)                        # the only copy back
# [/snippet:osem]


def osem_host(system, bins, sino, n_pixels, subsets, iterations):
    """The same algorithm in numpy on the host: the oracle."""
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
