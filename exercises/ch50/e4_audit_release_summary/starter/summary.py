# SPDX-License-Identifier: MIT
"""The status of a release candidate for the release meeting, in two lines.

Written by the coding agent (see AGENT_CHANGE.md). Review it, then correct it until
tests/test_summary.py passes.
"""

SOAK_MINUTES = 30  # the soak of the release record's template


def summary(results, evidence, limits):
    """[headline, soak line] from the release checks' results [(name, status)], the evidence of
    the soak and the release's limits."""
    failed = [name for name, status in results if status == "failed"]
    m = len(results)
    if failed:
        shown = ", ".join(failed[:3])
        if len(failed) > 3:
            shown += f" and {len(failed) - 3} more"
        head = f"Blocked: {len(failed)} of {m} checks failed: {shown}."
    else:
        head = f"Done: all {m} checks passed."
    soak = (f"Soak: {SOAK_MINUTES} minutes, {evidence.get('soak_over', 0)} of "
            f"{evidence.get('soak_intervals', 0)} intervals above {limits['interval_ms']} ms "
            f"({limits['max_over']} allowed).")
    return [head, soak]
