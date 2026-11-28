# SPDX-License-Identifier: MIT
"""Exercise 49.4, the corrected selection: a denoiser must first keep the small lesions it is
given (contrast recovery of at least MIN_RECOVERY on the lesion set), and among those the best PSNR
wins. PSNR alone rewards smoothing, and smoothing erases what a reader looks for."""
import numpy as np

from lesions import gaussian

MIN_RECOVERY = 0.8


def psnr(output, clean):
    return float(10.0 * np.log10(clean.max() ** 2 / np.mean((output - clean) ** 2)))


# [snippet:select]
def contrast_recovery(images, lesion, background, true_ratio=3.0):
    """Mean over images of (lesion mean / background mean - 1) / (true ratio - 1): 1 when the
    lesion keeps its contrast, 0 when it has vanished into the background."""
    r = [(im[le].mean() / im[bg].mean() - 1.0) / (true_ratio - 1.0)
         for im, le, bg in zip(images, lesion, background)]
    return float(np.mean(r))


def choose(candidates, validation, lesions):
    """The best PSNR on `validation` among the candidates that recover MIN_RECOVERY of the
    contrast of the lesions = (noisy, clean, lesion masks, background masks)."""
    noisy, clean = validation
    l_noisy, _, l_mask, b_mask = lesions
    keep = [s for s in candidates
            if contrast_recovery(gaussian(l_noisy, s), l_mask, b_mask) >= MIN_RECOVERY]
    if not keep:
        raise ValueError("no candidate keeps the lesions' contrast")
    return max(keep, key=lambda s: psnr(gaussian(noisy, s), clean))
# [/snippet:select]
