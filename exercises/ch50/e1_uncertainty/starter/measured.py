# SPDX-License-Identifier: MIT
"""A measured number as a reader can trust it (Exercise 50.1, starter).

TODO: round the uncertainty by the Particle Data Group's rule, the value to the same decimal
place half away from zero, and compare two measurements with their uncertainties added in
quadrature. This version rounds the value to three significant digits whatever its uncertainty,
keeps one digit of the uncertainty, and adds uncertainties as they come.
"""


def round_uncertainty(sigma):
    """(text, decimals) of an uncertainty."""
    text = f"{sigma:.1g}"
    decimals = len(text.split(".")[1]) if "." in text else 0
    return text, decimals


def state(value, sigma, unit=""):
    """'value ± sigma unit'."""
    s, _ = round_uncertainty(sigma)
    return f"{value:.3g} ± {s} {unit}".rstrip()


def compare(a, sigma_a, b, sigma_b, k=2):
    """(difference b - a with its sign, its uncertainty, verdict)."""
    diff = b - a
    sigma = sigma_a + sigma_b
    s, decimals = round_uncertainty(sigma)
    d = f"{diff:+.{decimals}f}"
    verdict = "higher" if diff > sigma else "lower" if diff < -sigma else "not distinguishable"
    return d, s, verdict
