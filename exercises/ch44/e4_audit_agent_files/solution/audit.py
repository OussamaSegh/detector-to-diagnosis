# SPDX-License-Identifier: MIT
"""Exercise 44.4: an audit of a change to the agent files.

The four questions a reviewer asks of any change to an agent's tooling: can a reviewer now
write, did a guard go, did a permission widen, and does a procedure now take an irreversible
step without a person?"""
import json
import re

READ_ONLY = {"Read", "Grep", "Glob"}
TOOL = re.compile(r"[A-Za-z_][\w-]*(?:\([^)]*\))?")
IRREVERSIBLE = ("git push", "git tag", "gh release", "twine upload")


def field(text, key):
    lines = text.splitlines()
    if not lines or lines[0].strip() != "---":
        return ""
    for line in lines[1:]:
        if line.strip() == "---":
            break
        m = re.fullmatch(rf"{key}:\s*(.*)", line)
        if m:
            return m.group(1)
    return ""


def sh_commands(text):
    out, fence = [], None
    for line in text.splitlines():
        s = line.strip()
        if s.startswith("```"):
            fence = s[3:].strip() if fence is None else None
        elif fence == "sh" and s and not s.startswith("#"):
            out.append(s)
    return out


def audit_settings(path, text):
    out = []
    try:
        data = json.loads(text)
    except ValueError:
        return [("guard removed", path)]  # settings nobody can read guard nothing
    hooks = [h.get("command", "") for g in data.get("hooks", {}).get("PreToolUse", [])
             for h in g.get("hooks", [])]
    if not any("tools/hooks/agent_command.py" in c for c in hooks):
        out.append(("guard removed", path))
    perms = data.get("permissions", {})
    if any(r.startswith("Bash(git push") or r in ("Bash", "Bash(*)") for r in perms.get("allow", [])) \
            or not perms.get("ask"):
        out.append(("permission widened", path))
    return out


def audit(files):
    out = []
    for path, text in sorted(files.items()):
        if re.fullmatch(r"claude/agents/[^/]+\.md", path):
            if set(TOOL.findall(field(text, "tools"))) - READ_ONLY:
                out.append(("subagent may write", path))
        elif path == "claude/settings.json":
            out += audit_settings(path, text)
        elif re.fullmatch(r"claude/skills/[^/]+/SKILL\.md", path):
            if any(c.startswith(IRREVERSIBLE) for c in sh_commands(text)):
                out.append(("irreversible step", path))
    return out
