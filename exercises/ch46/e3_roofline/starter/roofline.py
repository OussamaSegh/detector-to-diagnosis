# SPDX-License-Identifier: MIT
"""Exercise 46.3, starter: a roofline of the backprojector. See README.md for the model."""

FLOPS_PER_STEP = 8
PIXELS_PER_STEP = 2


def intensity(flops, nbytes):
    return flops / nbytes


def attainable(peak_gflops, bandwidth_gbs, ai):
    return max(peak_gflops, ai * bandwidth_gbs)  # TODO


def ridge(peak_gflops, bandwidth_gbs):
    return peak_gflops / bandwidth_gbs


def bound(peak_gflops, bandwidth_gbs, ai):
    return "memory" if ai < ridge(peak_gflops, bandwidth_gbs) else "compute"


def back_counts(n, lines, word=8):
    steps = n * lines
    return FLOPS_PER_STEP * steps, steps * PIXELS_PER_STEP * word  # TODO: reads only


def back_counts_cached(n, lines, threads, word=8):
    flops = FLOPS_PER_STEP * n * lines
    return flops, lines * word + n * n * word  # TODO: the threads' own images


def gflops(flops, seconds):
    return flops / seconds / 1e9
