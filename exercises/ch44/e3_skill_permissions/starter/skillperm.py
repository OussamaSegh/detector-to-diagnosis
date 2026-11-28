# SPDX-License-Identifier: MIT
"""Exercise 44.3 starter: a skill's steps against its permissions."""
import fnmatch


def allowed(text):
    for line in text.splitlines():
        if line.startswith("allowed-tools:"):
            return line.split(":", 1)[1].split()  # TODO: a tool with arguments is one item
    return []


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
