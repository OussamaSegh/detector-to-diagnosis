# SPDX-License-Identifier: MIT
"""The audit of the agent's loss detection (Exercise 42.4): the starter."""

MS = 1_000_000


def detection_time_ms(module, timeout_ms=200, period_ms=1):
    """TODO: measure the time from a node's stop to its declared loss, in ms."""
    return timeout_ms


def resumes_with_a_loss(module, timeout_ms=200):
    """TODO: every node silent for 5 s, then one resumes: is a node lost at once?"""
    return False


def differential(module, reference, cases=500, seed=0):
    """TODO: random traces through both; the first on which they differ, or None."""
    return None


def audit(module, timeout_ms=200):
    findings = []
    if module.complete_until(1_000_000, 4_000, 100_000) != 1_000_000 - 4_000:
        findings.append("complete-until without the delay")  # TODO: which value is right?
    return findings
