# SPDX-License-Identifier: MIT
"""Decisions and actions that survive the meeting (Exercise 51.2, solution).

Meeting notes are Markdown, one file per meeting:

    # 2026-11-24 Design review: node loss
    - DECISION D-12: Stop the run when a node is lost. Because: ... Supersedes: D-7.
    - ACTION A-31: Write the change request. Owner: software lead. Due: 2026-11-28.
    - DONE A-30
    - NOTE: anything else

A decision has a reason and an ID that is never reused: a decision changed is a new decision that
supersedes the old one. An action has an owner and a due date, and stays open until a DONE line.
"""
import re
from datetime import date

HEADING = re.compile(r"#\s+(\d{4}-\d{2}-\d{2})\s+(.*)")
DECISION = re.compile(r"-\s+DECISION\s+(D-\d+):\s*(.*)")
ACTION = re.compile(r"-\s+ACTION\s+(A-\d+):\s*(.*)")
DONE = re.compile(r"-\s+DONE\s+(A-\d+)\b")
FIELD = re.compile(r"\b(Because|Supersedes|Owner|Due):\s*")


def fields(text):
    """(statement, {field: value}) of 'Statement. Because: x. Owner: y.'"""
    parts = FIELD.split(text)
    out = {parts[i]: parts[i + 1].strip().rstrip(".").strip() for i in range(1, len(parts) - 1, 2)}
    return parts[0].strip(), out


def meetings(texts):
    """[(date or None, [lines])], in the order of the dates; notes without a date come first."""
    out = []
    for text in texts:
        lines = [line.strip() for line in text.splitlines() if line.strip()]
        m = HEADING.fullmatch(lines[0]) if lines else None
        out.append((m.group(1) if m else None, lines[1:] if m else lines))
    return sorted(out, key=lambda m: m[0] or "")


# [snippet:check]
def check(texts, today):
    """[(meeting date, message)] in the order of the meetings, then of their lines."""
    problems, decided, assigned, done = [], {}, {}, set()
    for day, lines in meetings(texts):
        if day is None:
            problems.append(("?", "a meeting without a heading '# YYYY-MM-DD title'"))
            continue
        for line in lines:
            if m := DECISION.fullmatch(line):
                did, (statement, f) = m.group(1), fields(m.group(2))
                if not f.get("Because"):
                    problems.append((day, f"{did} has no reason"))
                if did in decided:
                    problems.append((day, f"{did} decided again (first on {decided[did]}); "
                                          "supersede it under a new ID"))
                    continue
                old = f.get("Supersedes")
                if old and old not in decided:
                    problems.append((day, f"{did} supersedes {old}, which was never decided"))
                decided[did] = day
            elif m := ACTION.fullmatch(line):
                aid, (statement, f) = m.group(1), fields(m.group(2))
                if f.get("Owner", "?") in ("", "?"):
                    problems.append((day, f"{aid} has no owner"))
                if not f.get("Due"):
                    problems.append((day, f"{aid} has no due date"))
                assigned[aid] = (day, f.get("Due"))
            elif m := DONE.match(line):
                if m.group(1) not in assigned:
                    problems.append((day, f"DONE {m.group(1)}, which was never assigned"))
                done.add(m.group(1))
    for aid, (day, due) in assigned.items():
        if due and aid not in done and date.fromisoformat(due) < today:
            problems.append((day, f"{aid} is overdue since {due}"))
    order = {day: i for i, (day, _) in enumerate(meetings(texts))}
    return sorted(problems, key=lambda p: order.get(p[0], -1) if p[0] != "?" else -1)
# [/snippet:check]


def in_force(texts):
    """{decision ID: statement} of the decisions not superseded, in the order they were taken."""
    decisions, superseded = {}, set()
    for day, lines in meetings(texts):
        for line in lines:
            if m := DECISION.fullmatch(line):
                statement, f = fields(m.group(2))
                decisions.setdefault(m.group(1), statement)
                if f.get("Supersedes"):
                    superseded.add(f["Supersedes"])
    return {d: s for d, s in decisions.items() if d not in superseded}
