# SPDX-License-Identifier: MIT
"""Exercise 44.3 starter: a skill's steps against its permissions."""
import fnmatch
import re


def allowed(text):
    m = re.search(r"^allowed-tools:\s*(.*)$", text, re.M)
    return m.group(1).split() if m else []  # TODO: a tool with arguments is one item


def commands(text):
    out, inside = [], False
    for line in text.splitlines():
        if line.strip().startswith("```"):
            inside = not inside
            continue
        if inside and line.strip():
            out.append(line.strip())
    return out


def matches(rule, command):
    return rule.startswith("Bash(") and fnmatch.fnmatchcase(command, rule[5:-1])


def problems(text):
    rules = [r for r in allowed(text) if r.startswith("Bash")]
    # TODO: rules that are too broad, and rules that no step uses
    return [("not allowed", c) for c in commands(text) if not any(matches(r, c) for r in rules)]
