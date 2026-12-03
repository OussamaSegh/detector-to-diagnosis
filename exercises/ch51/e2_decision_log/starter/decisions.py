# SPDX-License-Identifier: MIT
"""Decisions and actions that survive the meeting (Exercise 51.2, starter).

TODO: the rules of the README. This version reports only an action whose line has no "Owner:",
and treats every decision ever written down as in force.
"""
import re

HEADING = re.compile(r"#\s+(\d{4}-\d{2}-\d{2})\s+(.*)")


def check(texts, today):
    problems = []
    for text in texts:
        lines = text.splitlines()
        m = HEADING.fullmatch(lines[0]) if lines else None
        day = m.group(1) if m else "?"
        for line in lines:
            if "ACTION" in line and "Owner:" not in line:
                aid = line.split()[2].rstrip(":")
                problems.append((day, f"{aid} has no owner"))
    return problems


def in_force(texts):
    out = {}
    for text in texts:
        for line in text.splitlines():
            if line.startswith("- DECISION "):
                did, rest = line[len("- DECISION "):].split(":", 1)
                out[did] = rest.split(" Because:")[0].strip()
    return out
