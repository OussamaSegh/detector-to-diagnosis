# SPDX-License-Identifier: MIT
"""A check of a client's event stream (Exercise 43.1): the starter."""


def check(lines):
    problems = []
    last = 0
    for i, line in enumerate(lines):
        if "event" in line:  # TODO: responses, the end of a run, events_lost
            if line["seq"] <= last:
                problems.append((i, "sequence"))
            last = line["seq"]
    return problems
