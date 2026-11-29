# SPDX-License-Identifier: MIT
"""The audit of the agent's interface change (Exercise 43.4): the starter."""
from harness import lock_factory


def changes(before, after):
    """TODO: every field of the status and the events, not only the status's names."""
    return [("added", f"status.{name}") for name in after.STATUS if name not in before.STATUS]


def version_ok(before, after):
    """TODO: which changes need which version?"""
    return after.API != before.API


def lock_trace(module):
    trace = []
    server = module.Server(lock_factory(trace))
    server.subscribe(lambda event: None)
    server.status()  # TODO: does this run the changed code?
    return trace


def order_violations(trace, order):
    """TODO: a lock taken while a later one is held."""
    return []


def audit(before, after):
    findings = []
    if not version_ok(before, after):
        findings.append("breaking change without a major version")
    return findings
