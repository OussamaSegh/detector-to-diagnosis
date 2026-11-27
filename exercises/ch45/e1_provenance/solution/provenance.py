# SPDX-License-Identifier: MIT
"""Exercise 45.1: the provenance of an agent's change, in trailers git reads."""
import re

TOKEN = re.compile(r"([A-Za-z0-9][A-Za-z0-9-]*):\s?(.*)")
ASSISTANT = re.compile(r"noreply@anthropic\.com|\bclaude\b", re.I)
REFERENCE = re.compile(r"\b(?:CR-\d{4}|MDQ-PR-\d{3})\b")
SINCE = re.compile(r"\bsince ([0-9a-f]{7,40})\s*$")


def trailers(message):
    lines = message.rstrip("\n").split("\n")
    while lines and not lines[-1].strip():
        lines.pop()
    start = len(lines)
    while start > 0 and lines[start - 1].strip():
        start -= 1
    title_end = next((i for i, line in enumerate(lines) if not line.strip()), len(lines))
    if start <= title_end:
        return []  # the last paragraph is the subject
    found = []
    for line in lines[start:]:
        m = TOKEN.fullmatch(line)
        if line[:1].isspace() and found:
            key, value = found[-1]
            found[-1] = (key, f"{value} {line.strip()}")
        elif m:
            found.append((m.group(1), m.group(2).strip()))
        else:
            return []  # one line that is not a trailer: the paragraph is body text
    return found


def problems(message, base):
    found = trailers(message)
    values = lambda key: [v for k, v in found if k.lower() == key.lower()]  # noqa: E731
    if not any(ASSISTANT.search(v) for v in values("Co-Authored-By")):
        return []
    out = []
    if not any(REFERENCE.search(v) for v in values("Implements")):
        out.append("reference")
    if not values("Tests"):
        out.append("tests")
    gates = values("Gate")
    if len(gates) != 1 or not gates[0].startswith("PASS"):
        out.append("gate")
    else:
        m = SINCE.search(gates[0])
        if not m or not base.startswith(m.group(1)):
            out.append("gate base")
    return out
