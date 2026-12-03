# SPDX-License-Identifier: MIT
"""Review comments an author can act on (Exercise 51.3, solution).

A comment is one line, "path:line: label: text", with the labels of the code review checklist's
section 7 (blocker, major, minor, question) and praise. A blocker or a major finding says why; no
comment tells the author they should not have needed it; a question asks. The verdict is
"changes requested" while a blocker or a major finding is unresolved.
"""
import re
from typing import NamedTuple

LABELS = ("blocker", "major", "minor", "question", "praise")
BLOCKING = ("blocker", "major")
LINE = re.compile(r"(\S+):(\d+):\s*([a-z]+):\s*(.+)")
REASON = re.compile(r"\bbecause\b|\bso that\b|\bsection \d|\bitem \d+\.\d+|§\s*\d|"
                    r"\b(?:SRS|ACC|RC)-[A-Z]*-?\d+|\bH-\d+\b|\bMDQ-PR-\d{3}\b", re.I)
BELITTLING = ("just", "simply", "obviously", "clearly", "of course", "trivially")
BELITTLING_RE = re.compile(r"(?<![\w-])(" + "|".join(re.escape(w) for w in BELITTLING) + r")(?![\w-])", re.I)
PERSONAL = re.compile(r"\byou (always|never|forgot|didn't|did not|should have)\b", re.I)


class Comment(NamedTuple):
    path: str
    line: int
    label: str
    text: str


def parse(text):
    """(comments, problems): problems are (line number, message)."""
    comments, problems = [], []
    for n, raw in enumerate(text.splitlines(), 1):
        if not raw.strip():
            continue
        m = LINE.fullmatch(raw.strip())
        if not m:
            problems.append((n, "not 'path:line: label: text'"))
        elif m.group(3) not in LABELS:
            problems.append((n, f"unknown label '{m.group(3)}'"))
        else:
            comments.append(Comment(m.group(1), int(m.group(2)), m.group(3), m.group(4)))
    return comments, problems


# [snippet:check]
def check(comments):
    """[(index of the comment, message)]."""
    problems = []
    for i, c in enumerate(comments):
        if c.label in BLOCKING and not REASON.search(c.text):
            problems.append((i, f"a {c.label} says what, not why: give the reason, the requirement "
                                "or the checklist item"))
        for m in BELITTLING_RE.finditer(c.text):
            problems.append((i, f"'{m.group(1).lower()}' says the author should not have needed this "
                                "comment; say what and why"))
        for m in PERSONAL.finditer(c.text):
            problems.append((i, f"'{m.group(0).lower()}' is about the author, not the code"))
        if c.label == "question" and "?" not in c.text:
            problems.append((i, "a question without a question mark is an order"))
    return problems
# [/snippet:check]


def verdict(comments, resolved=()):
    """'changes requested' while a blocker or a major finding is not resolved, else 'approved'."""
    open_ = [i for i, c in enumerate(comments) if c.label in BLOCKING and i not in resolved]
    return "changes requested" if open_ else "approved"
