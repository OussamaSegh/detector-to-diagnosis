# SPDX-License-Identifier: MIT
"""Exercise 45.1 starter: the provenance of an agent's change."""
import re


def trailers(message):
    # TODO: only the last paragraph, and only if all of it is trailers
    return re.findall(r"^([A-Za-z-]+): (.*)$", message, re.M)


def problems(message, base):
    found = dict(trailers(message))
    if "Co-Authored-By" not in found:
        return []
    out = []
    if not re.search(r"CR-\d{4}|MDQ-PR-\d{3}", found.get("Implements", "")):
        out.append("reference")
    if "Tests" not in found:
        out.append("tests")
    if "Gate" not in found:
        out.append("gate")  # TODO: PASS, and the base the gate judged
    return out
