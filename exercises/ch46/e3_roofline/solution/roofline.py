# SPDX-License-Identifier: MIT
"""Exercise 46.3: a roofline of the backprojector.

The roofline model bounds a kernel's speed by the machine's peak arithmetic and by the memory
bandwidth times the kernel's arithmetic intensity (flops per byte moved). The counts below are
the model of README.md for MiniDAQ's backprojector (recon/src/joseph.cpp): what one step of a
line costs, and what moves between the cores and memory.
"""

FLOPS_PER_STEP = 8  # the position across the line (2), then per pixel: weight, product, sum (2 x 3)
PIXELS_PER_STEP = 2


def intensity(flops, nbytes):
    """Arithmetic intensity, in flops per byte."""
    return flops / nbytes


def attainable(peak_gflops, bandwidth_gbs, ai):
    """The roofline: the highest speed, in GFLOP/s, of a kernel of intensity ai."""
    return min(peak_gflops, ai * bandwidth_gbs)


def ridge(peak_gflops, bandwidth_gbs):
    """The intensity at which the two roofs meet: below it a kernel is memory-bound."""
    return peak_gflops / bandwidth_gbs


def bound(peak_gflops, bandwidth_gbs, ai):
    """'memory' or 'compute': which roof limits a kernel of intensity ai."""
    return "memory" if ai < ridge(peak_gflops, bandwidth_gbs) else "compute"


def back_counts(n, lines, word=8):
    """(flops, bytes) of backprojecting `lines` lines of n steps when every pixel it touches is
    read and written in memory: each step reads and writes its two pixels."""
    steps = n * lines
    return FLOPS_PER_STEP * steps, steps * PIXELS_PER_STEP * 2 * word


def back_counts_cached(n, lines, threads, word=8):
    """(flops, bytes) when each thread's image stays in its cache while it works: memory sees the
    sinogram read once, each thread's image written once and read once by the sum, and the
    result written once."""
    flops = FLOPS_PER_STEP * n * lines
    image = n * n * word
    return flops, lines * word + threads * image * 2 + image


def gflops(flops, seconds):
    """A measured speed, in GFLOP/s."""
    return flops / seconds / 1e9
