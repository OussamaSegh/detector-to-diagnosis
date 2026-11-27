# SPDX-License-Identifier: MIT
"""Exercise 45.3: the evidence that a gate can fail, read from its matrix of checks against
known-bad changes."""


def parse(text):
    checks, rows = [], {}
    for line in text.splitlines():
        if line.startswith("##"):
            break
        if not line.strip() or line.startswith("#"):
            continue
        words = line.split()
        if words[0] == "case":
            checks = words[1:-2]
            continue
        if len(words) != len(checks) + 3:
            raise ValueError(f"a row with {len(words)} fields: {line}")
        rows[words[0]] = (dict(zip(checks, words[1:-2])), words[-2], words[-1])
    return checks, rows


def rejecting(marks):
    return [c for c, m in marks.items() if m == "X"]


def escapes(text):
    _, rows = parse(text)
    return [case for case, (marks, _, exp) in rows.items() if exp != "none" and not rejecting(marks)]


def false_alarms(text):
    _, rows = parse(text)
    return [case for case, (marks, _, exp) in rows.items() if exp == "none" and rejecting(marks)]


def sole_catchers(text):
    _, rows = parse(text)
    out = {}
    for case, (marks, _, exp) in rows.items():
        r = rejecting(marks)
        if exp != "none" and len(r) == 1:
            out.setdefault(r[0], []).append(case)
    return out


def thin(text):
    checks, rows = parse(text)
    count = {c: 0 for c in checks}
    for case, (marks, _, exp) in rows.items():
        if exp != "none":
            for c in rejecting(marks):
                count[c] += 1
    return [c for c in checks if count[c] < 2]
