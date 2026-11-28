# SPDX-License-Identifier: MIT
"""The agent's change (AGENT_CHANGE.md): choose the denoiser with the best PSNR on the validation
set, and report its gain."""
import numpy as np

from lesions import gaussian


def psnr(output, clean):
    """Peak signal-to-noise ratio in dB, against the largest clean value of the set."""
    return float(10.0 * np.log10(clean.max() ** 2 / np.mean((output - clean) ** 2)))


def choose(candidates, validation, lesions=None):
    """The candidate (a filter width) with the best PSNR on `validation` = (noisy, clean)."""
    noisy, clean = validation
    return max(candidates, key=lambda s: psnr(gaussian(noisy, s), clean))
