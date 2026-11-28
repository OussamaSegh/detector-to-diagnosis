# SPDX-License-Identifier: MIT
"""Exercise 44.3: a skill's steps against its permissions, in both directions."""
import re

TOOL = re.compile(r"[A-Za-z_][\w-]*(?:\([^)]*\))?")
INTERPRETERS = ("python3", "python", "sh", "bash", "env")


def frontmatter_field(text, key):
    lines = text.splitlines()
    if not lines or lines[0].strip() != "---":
        return ""
    for line in lines[1:]:
        if line.strip() == "---":
            break
        m = re.fullmatch(rf"{re.escape(key)}:\s*(.*)", line)
        if m:
            return m.group(1)
    return ""


def allowed(text):
    return TOOL.findall(frontmatter_field(text, "allowed-tools"))


def body(text):
    lines = text.splitlines()
    if lines and lines[0].strip() == "---":
        end = next((i for i, line in enumerate(lines[1:], 1) if line.strip() == "---"), 0)
        lines = lines[end + 1:]
    return lines


def commands(text):
    out, fence = [], None
    for line in body(text):
        s = line.strip()
        if s.startswith("```"):
            fence = s[3:].strip() if fence is None else None
            continue
        if fence == "sh" and s and not s.startswith("#"):
            out.append(s)
    return out


def matches(rule, command):
    m = re.fullmatch(r"Bash\((.*)\)", rule)
    if not m:
        return False
    pattern = "".join(".*" if part == "*" else re.escape(part) for part in re.split(r"(\*)", m.group(1)))
    return re.fullmatch(pattern, command) is not None


def too_broad(rule):
    if rule in ("Bash", "Bash(*)"):
        return True
    m = re.fullmatch(r"Bash\((\S+) \*\)", rule)
    return bool(m) and m.group(1) in INTERPRETERS


def problems(text):
    rules = [r for r in allowed(text) if r == "Bash" or r.startswith("Bash(")]
    cmds = commands(text)
    out = [("not allowed", c) for c in cmds if not any(r == "Bash" or matches(r, c) for r in rules)]
    for r in rules:
        if too_broad(r):
            out.append(("too broad", r))
        elif not any(matches(r, c) for c in cmds):
            out.append(("unused", r))
    return out
