# SPDX-License-Identifier: MIT
"""Exercise 49.3: a dataset of subjects with several slices each, and a model that memorizes.
Given, not to change.

Each subject is one phantom; its slices are that phantom with the lesions a little larger or
smaller from slice to slice, as neighboring slices of one scan are, each with its own noise. The
model is the nearest neighbor: it returns the clean image of the training image closest to its
input. It learns nothing general, and it is very good at images it has nearly seen.
"""
import numpy as np

from phantoms import low_count, phantom

SLICES = 6


def subjects(n, seed):
    """noisy, clean (each (n SLICES, 24, 24)) and the subject of each slice."""
    rng = np.random.default_rng(seed)
    noisy, clean, subject = [], [], []
    for s in range(n):
        state = rng.integers(1 << 30)
        for k in range(SLICES):
            image = phantom(np.random.default_rng(state))
            image = np.where(image > 1.0, image * (1.0 + 0.02 * (k - SLICES / 2)), image)
            clean.append(image)
            noisy.append(low_count(rng, image))
            subject.append(s)
    return np.array(noisy), np.array(clean), np.array(subject)


def nearest_neighbour_mse(noisy, clean, train, test):
    """The MSE of the nearest-neighbor model trained on `train` and evaluated on `test`."""
    a = noisy[train].reshape(len(train), -1)
    errors = []
    for i in test:
        j = train[np.argmin(((a - noisy[i].reshape(-1)) ** 2).sum(axis=1))]
        errors.append(np.mean((clean[j] - clean[i]) ** 2))
    return float(np.mean(errors))
