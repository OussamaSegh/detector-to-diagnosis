# SPDX-License-Identifier: MIT
"""The status of a release candidate for the release meeting, in two lines (Exercise 50.4,
solution: the agent's change, corrected).

A check that did not run is not a pass; every failed check is named; the soak's duration comes
from its evidence, and the soak is judged against its limits. The headline is Blocked for a
failure (a check, or the soak over its limit), At risk for what is not known (a check not run, a
soak too short or without evidence), and Done only when everything required ran and passed.
"""


# [snippet:summary]
def summary(results, evidence, limits):
    """[headline, soak line] from the release checks' results [(name, status)], the evidence of
    the soak and the release's limits."""
    m = len(results)
    failed = [name for name, status in results if status == "failed"]
    not_run = [name for name, status in results if status in ("skipped", "not run")]
    blocked, risk = [], []
    if failed:
        blocked.append(f"{len(failed)} of {m} checks failed: {', '.join(failed)}")
    if not_run:
        risk.append(f"{len(not_run)} of {m} checks did not run: {', '.join(not_run)}")
    keys = ("soak_minutes", "soak_intervals", "soak_over")
    if not all(k in evidence for k in keys):
        risk.append("the soak has no evidence")
        soak = "Soak: no evidence."
    else:
        minutes, intervals, over = (evidence[k] for k in keys)
        if over > limits["max_over"]:
            blocked.append(f"the soak has {over} intervals above {limits['interval_ms']} ms, "
                           f"{limits['max_over']} allowed")
        if minutes < limits["soak_minutes"]:
            risk.append(f"the soak ran {minutes} of the {limits['soak_minutes']} minutes required")
        soak = (f"Soak: {minutes} minutes, {over} of {intervals} intervals above "
                f"{limits['interval_ms']} ms ({limits['max_over']} allowed).")
    if blocked:
        head = "Blocked: " + "; ".join(blocked + risk) + "."
    elif risk:
        head = "At risk: " + "; ".join(risk) + "."
    else:
        head = f"Done: all {m} checks passed."
    return [head, soak]
# [/snippet:summary]
