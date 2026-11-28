# SPDX-License-Identifier: MIT
"""Chapter 49's images: small phantoms and their low-count versions. Given, not to change.

A phantom is a uniform background of activity 1 in a disc, with a few hot discs of activity 2 to
4 and radius 1.5 to 4 pixels. Its low-count image has the noise of a short scan: Poisson counts at
`counts` per unit of activity per pixel, divided back to activity. (A real low-count image is a
reconstruction, whose noise is correlated between pixels; independent noise keeps the exercises
fast and the lesson the same.)
"""
import numpy as np

SIZE = 24


def phantom(rng, size=SIZE, lesions=None):
    y, x = np.mgrid[:size, :size] - (size - 1) / 2.0
    image = np.where(x * x + y * y < (size / 2.0 - 1) ** 2, 1.0, 0.0)
    for _ in range(rng.integers(1, 4) if lesions is None else lesions):
        cx, cy = rng.uniform(-size / 4, size / 4, 2)
        r = rng.uniform(1.5, 4.0)
        image[(x - cx) ** 2 + (y - cy) ** 2 < r * r] = rng.uniform(2.0, 4.0)
    return image


def low_count(rng, image, counts=10.0):
    return rng.poisson(image * counts) / counts


def dataset(n, seed, counts=10.0, size=SIZE):
    """(noisy, clean), each (n, 1, size, size)."""
    rng = np.random.default_rng(seed)
    clean = np.stack([phantom(rng, size) for _ in range(n)])[:, None]
    noisy = np.stack([low_count(rng, c[0], counts) for c in clean])[:, None]
    return noisy, clean
