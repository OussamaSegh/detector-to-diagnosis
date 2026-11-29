# SPDX-License-Identifier: MIT
"""A check of a client's event stream against ADR 0047's guarantees (Exercise 43.1)."""


def check(lines):
    problems = []
    last_seq = 0       # the greatest seq seen, of an event or an events_lost line
    answered = 0       # the greatest seq of a response read so far
    verdicts = set()   # the run ids whose integrity event has arrived
    for i, line in enumerate(lines):
        kind = line.get("event")
        if kind == "events_lost":
            if line.get("last_seq", 0) <= last_seq:
                problems.append((i, "lost"))
            last_seq = max(last_seq, line.get("last_seq", 0))
            continue
        if kind is not None:
            seq = line.get("seq", 0)
            if seq <= last_seq:
                problems.append((i, "sequence"))
            if seq <= answered:
                problems.append((i, "after response"))
            last_seq = max(last_seq, seq)
            if kind == "integrity":
                verdicts.add(line.get("run_id"))
            if kind == "state" and line.get("from") == "stopping" \
                    and line.get("run_id") not in verdicts:
                problems.append((i, "integrity first"))
            continue
        if "id" in line and "seq" in line:
            answered = max(answered, line["seq"])
    return problems
