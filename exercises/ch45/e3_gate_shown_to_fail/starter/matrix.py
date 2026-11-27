# SPDX-License-Identifier: MIT
"""Exercise 45.3 starter: the evidence that a gate can fail."""


def parse(text):
    checks, rows = [], {}
    for line in text.splitlines():
        if line.startswith("case "):
            checks = line.split()[1:-2]
        elif line and not line.startswith("#") and checks:
            if line.startswith("##"):
                break
            words = line.split()
            rows[words[0]] = (dict(zip(checks, words[1:-2])), words[-2], words[-1])
    return checks, rows


def escapes(text):
    _, rows = parse(text)
    # TODO: any check may catch a change, and a skipped check catches nothing
    return [c for c, (marks, _, exp) in rows.items() if exp != "none" and marks.get(exp) == "."]


def false_alarms(text):
    return []  # TODO


def sole_catchers(text):
    return {}  # TODO


def thin(text):
    return []  # TODO
