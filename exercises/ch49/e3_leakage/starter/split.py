# SPDX-License-Identifier: MIT
"""Exercise 49.3, the starter: a random split of the slices, as for independent samples.

TODO: the slices of one subject are not independent. Split the subjects, then take their slices.
"""
import numpy as np


def split(subject, validation=0.25, seed=0):
    rng = np.random.default_rng(seed)
    order = rng.permutation(len(subject))
    cut = round(validation * len(subject))
    return np.sort(order[cut:]), np.sort(order[:cut])
