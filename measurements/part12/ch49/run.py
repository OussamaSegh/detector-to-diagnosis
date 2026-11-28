#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Chapter 49 measurements, from the solutions of its exercises: the denoiser's training curve and
its validation error (49.2), what it does to small lesions, the leaked and honest estimates
(49.3), and each candidate's PSNR and contrast recovery (49.4).

    python3 measurements/part12/ch49/run.py > measurements/part12/ch49/results.txt
"""
import importlib
import pathlib
import platform
import sys
import time

import numpy as np

EX = pathlib.Path(__file__).resolve().parents[3] / "exercises/ch49"


def use(exercise, *dirs):
    for name in ("nn", "phantoms", "denoiser", "split", "subjects", "lesions", "select_model"):
        sys.modules.pop(name, None)
    sys.path[:0] = [str(EX / exercise / d) for d in dirs]


def main():
    print(f"numpy {np.__version__}, Python {platform.python_version()}, {platform.machine()}")
    try:
        import torch  # noqa: F401
        print("PyTorch: installed")
    except ImportError:
        print("PyTorch: not installed (the optional oracle of Exercise 49.1 was skipped)")

    use("e2_denoiser", "solution", "tests")
    denoiser = importlib.import_module("denoiser")
    phantoms = importlib.import_module("phantoms")
    nn = importlib.import_module("nn")
    noisy, clean = phantoms.dataset(256, seed=1)
    v_noisy, v_clean = phantoms.dataset(64, seed=2)
    t = time.perf_counter()
    params, history = denoiser.train(noisy, clean, epochs=15, seed=0)
    seconds = time.perf_counter() - t
    print("== Exercise 49.2: 256 training images of 24 x 24, 15 epochs of Adam, batches of 16")
    print("training loss by epoch: " + ", ".join(f"{h:.4f}" for h in history))
    print(f"training time: {seconds:.1f} s")
    before = nn.mse(v_noisy, v_clean)[0]
    after = nn.mse(denoiser.apply(params, v_noisy), v_clean)[0]
    print(f"validation MSE (64 other phantoms): input {before:.4f}, denoised {after:.4f} "
          f"({after / before:.2f} of the input)")
    count = sum(w.size + b.size for w, b in params)
    print(f"parameters: {count}")

    # The trained network on the small lesions of Exercise 49.4, at its training noise level.
    use("e4_audit_lesion", "solution", "tests")
    lesions = importlib.import_module("lesions")
    select = importlib.import_module("select_model")
    lesions.COUNTS = 10.0
    l_noisy, l_clean, l_mask, b_mask = lesions.lesion_set(64, seed=2)
    out = denoiser.apply(params, l_noisy[:, None])[:, 0]
    best = min(lesions.CANDIDATES,
               key=lambda s: np.mean((lesions.gaussian(v_noisy[:, 0], s) - v_clean[:, 0]) ** 2))
    g_val = np.mean((lesions.gaussian(v_noisy[:, 0], best) - v_clean[:, 0]) ** 2)
    g_les = lesions.gaussian(l_noisy, best)
    print(f"the Gaussian filter with the lowest validation MSE, sigma {best}: validation MSE "
          f"{g_val:.4f}; on the small lesions MSE {np.mean((g_les - l_clean) ** 2):.4f}, "
          f"contrast recovery {select.contrast_recovery(g_les, l_mask, b_mask):.3f}")
    print("small lesions (radius 1.5 pixels, 3:1), 10 counts per unit, contrast recovery: input "
          f"{select.contrast_recovery(l_noisy, l_mask, b_mask):.3f}, network "
          f"{select.contrast_recovery(out, l_mask, b_mask):.3f}; MSE input "
          f"{np.mean((l_noisy - l_clean) ** 2):.4f}, network {np.mean((out - l_clean) ** 2):.4f}")

    use("e3_leakage", "solution", "tests")
    split = importlib.import_module("split")
    subjects = importlib.import_module("subjects")
    n, c, s = subjects.subjects(40, seed=4)
    order = np.random.default_rng(1).permutation(len(s))
    leaked = subjects.nearest_neighbour_mse(n, c, order[60:], order[:60])
    train, val = split.split(s, 0.25, seed=1)
    honest = subjects.nearest_neighbour_mse(n, c, train, val)
    print("== Exercise 49.3: 40 subjects of 6 slices, nearest-neighbor model")
    print(f"MSE, random split of slices: {leaked:.4f}; split by subject: {honest:.4f}; "
          f"no denoising: {np.mean((n[val] - c[val]) ** 2):.4f}")

    use("e4_audit_lesion", "solution", "tests")
    lesions = importlib.import_module("lesions")
    select = importlib.import_module("select_model")
    sn, sc = lesions.smooth_set(64, seed=1)
    ln, _, lm, bm = lesions.lesion_set(64, seed=2)
    print(f"== Exercise 49.4: {lesions.COUNTS:g} counts per unit; sigma, PSNR on the agent's "
          "validation set (dB), contrast recovery of small lesions")
    for sigma in lesions.CANDIDATES:
        print(f"  {sigma:4.2f}  {select.psnr(lesions.gaussian(sn, sigma), sc):6.2f}  "
              f"{select.contrast_recovery(lesions.gaussian(ln, sigma), lm, bm):.3f}")
    print(f"chosen: {select.choose(lesions.CANDIDATES, (sn, sc), (ln, None, lm, bm))}")


if __name__ == "__main__":
    main()
