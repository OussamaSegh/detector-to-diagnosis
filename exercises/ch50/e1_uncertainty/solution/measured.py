# SPDX-License-Identifier: MIT
"""A measured number as a reader can trust it (Exercise 50.1, solution).

The uncertainty is rounded by the Particle Data Group's rule, and the value is rounded to the same
decimal place, half away from zero. A difference of two measurements has the uncertainty of both,
added in quadrature, and is called a change only beyond k of it.
"""
import math
from decimal import ROUND_HALF_UP, Decimal


# [snippet:round]
def round_uncertainty(sigma):
    """(text, decimals) of an uncertainty: two significant digits if its leading three digits are
    100 to 354, one if 355 to 949, and 950 to 999 go up to 1000 with two."""
    if not math.isfinite(sigma) or sigma <= 0:
        raise ValueError("a measured value needs a positive, finite uncertainty")
    d = Decimal(repr(sigma))
    exponent = d.adjusted()  # the power of ten of the leading digit
    lead = int(d.scaleb(2 - exponent).to_integral_value(ROUND_HALF_UP))  # three digits
    if lead >= 1000:  # 999.5 and above rounded up a digit
        exponent, lead = exponent + 1, 100
    if lead <= 354:
        digits = 2
    elif lead <= 949:
        digits = 1
    else:
        exponent, digits = exponent + 1, 2
    decimals = digits - 1 - exponent
    return _fixed(d, decimals), decimals
# [/snippet:round]


def _fixed(d, decimals):
    """d rounded half away from zero to `decimals` places (negative: tens, hundreds...), as text."""
    q = Decimal(1).scaleb(-decimals)
    r = d.quantize(q, rounding=ROUND_HALF_UP) if decimals >= 0 else (d / q).quantize(
        Decimal(1), rounding=ROUND_HALF_UP) * q
    if decimals <= 0:
        return str(int(r))
    return f"{r:.{decimals}f}"


def state(value, sigma, unit=""):
    """'value ± sigma unit', both rounded to the place the uncertainty allows."""
    s, decimals = round_uncertainty(sigma)
    v = _fixed(Decimal(repr(value)), decimals)
    return f"{v} ± {s} {unit}".rstrip()


# [snippet:compare]
def compare(a, sigma_a, b, sigma_b, k=2):
    """(difference b - a with its sign, its uncertainty, verdict) of two independent measurements.

    The verdict is 'higher' or 'lower' only if the difference is more than k times its
    uncertainty; otherwise the two cannot be told apart, which is a result too."""
    diff = b - a
    sigma = math.hypot(sigma_a, sigma_b)
    s, decimals = round_uncertainty(sigma)
    d = _fixed(Decimal(repr(diff)), decimals)
    if not d.startswith("-"):
        d = "+" + d
    if abs(diff) > k * sigma:
        verdict = "higher" if diff > 0 else "lower"
    else:
        verdict = "not distinguishable"
    return d, s, verdict
# [/snippet:compare]
