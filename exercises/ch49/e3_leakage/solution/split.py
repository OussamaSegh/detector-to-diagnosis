# SPDX-License-Identifier: MIT
"""Exercise 49.3, a solution: a split by subject. Every slice of a subject goes to the same side,
so the validation set holds only subjects the model has never seen, as a new patient is."""
import numpy as np


# [snippet:split]
def split(subject, validation=0.25, seed=0):
    """Indices (train, validation) of the slices, with whole subjects on each side."""
    ids = np.unique(subject)
    rng = np.random.default_rng(seed)
    held = set(rng.permutation(ids)[: max(1, round(validation * len(ids)))].tolist())
    is_validation = np.array([s in held for s in subject])
    return np.flatnonzero(~is_validation), np.flatnonzero(is_validation)
# [/snippet:split]
