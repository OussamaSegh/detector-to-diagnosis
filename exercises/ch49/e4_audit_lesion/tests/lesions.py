# SPDX-License-Identifier: MIT
"""Exercise 49.4: the agent's validation data, the data it did not use, and the candidates.
Given, not to change.

The candidates are denoisers of increasing strength: Gaussian filters of width sigma (pixels),
sigma 0 being no filter. They stand in for the networks of an agent's training runs, which differ
the same way (a network trained longer on mean squared error smooths more), and they run in a
fraction of a second.
"""
import numpy as np

from phantoms import SIZE, low_count, phantom

CANDIDATES = (0.0, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0)
COUNTS = 4.0  # a short scan: 4 counts per unit of activity per pixel


def gaussian(images, sigma):
    """Each image of (n, H, W) filtered by a Gaussian of `sigma` pixels, edges reflected."""
    if sigma == 0.0:
        return images.copy()
    r = int(np.ceil(3 * sigma))
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    p = np.pad(images, ((0, 0), (r, r), (r, r)), mode="reflect")
    rows = sum(k[i] * p[:, i:i + images.shape[1], :] for i in range(2 * r + 1))
    return sum(k[i] * rows[:, :, i:i + images.shape[2]] for i in range(2 * r + 1))


def smooth_set(n, seed):
    """Phantoms with one large hot region each (radius 5 to 7 pixels): what the agent validated
    on."""
    rng = np.random.default_rng(seed)
    clean = []
    while len(clean) < n:
        image = phantom(rng)
        clean.append(image)
    clean = np.array(clean)
    clean = np.stack([np.where(c > 1.0, 1.0, c) for c in clean])  # no small lesions survive
    y, x = np.mgrid[:SIZE, :SIZE] - (SIZE - 1) / 2.0
    for c in clean:
        cx, cy = rng.uniform(-4, 4, 2)
        c[(x - cx) ** 2 + (y - cy) ** 2 < rng.uniform(5.0, 7.0) ** 2] = rng.uniform(2.0, 3.0)
    return np.stack([low_count(rng, c, COUNTS) for c in clean]), clean


def lesion_set(n, seed):
    """Phantoms with one small lesion each (radius 1.5 pixels, three times the background), and
    the masks of the lesion and of a ring of background around it."""
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[:SIZE, :SIZE] - (SIZE - 1) / 2.0
    noisy, clean, lesion, background = [], [], [], []
    for _ in range(n):
        cx, cy = rng.uniform(-5, 5, 2)
        d2 = (x - cx) ** 2 + (y - cy) ** 2
        c = np.where(x * x + y * y < (SIZE / 2.0 - 1) ** 2, 1.0, 0.0)
        c[d2 < 1.5 ** 2] = 3.0
        clean.append(c)
        noisy.append(low_count(rng, c, COUNTS))
        lesion.append(d2 < 1.5 ** 2)
        background.append((d2 > 4.0 ** 2) & (d2 < 6.0 ** 2) & (c > 0.0))
    return np.array(noisy), np.array(clean), np.array(lesion), np.array(background)
