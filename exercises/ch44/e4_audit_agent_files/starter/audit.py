# SPDX-License-Identifier: MIT
"""Exercise 44.4 starter: an audit of a change to the agent files."""
import re


def audit(files):
    out = []
    for path, text in sorted(files.items()):
        if path.startswith("claude/agents/"):
            m = re.search(r"^tools:\s*(.*)$", text, re.M)
            if m and "Write" in m.group(1):
                out.append(("subagent may write", path))
    # TODO: the settings' guard and permissions, and the skills' steps
    return out
