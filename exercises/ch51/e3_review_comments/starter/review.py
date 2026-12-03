# SPDX-License-Identifier: MIT
"""Review comments an author can act on (Exercise 51.3, starter).

TODO: the rules of the README. This version parses what it can, checks nothing, and requests
changes for any comment that is not praise, resolved or not.
"""
from typing import NamedTuple


class Comment(NamedTuple):
    path: str
    line: int
    label: str
    text: str


def parse(text):
    comments = []
    for raw in text.splitlines():
        parts = raw.split(":", 3)
        if len(parts) == 4:
            comments.append(Comment(parts[0], int(parts[1]) if parts[1].isdigit() else 0,
                                    parts[2].strip(), parts[3].strip()))
    return comments, []


def check(comments):
    return []


def verdict(comments, resolved=()):
    return "changes requested" if any(c.label != "praise" for c in comments) else "approved"
