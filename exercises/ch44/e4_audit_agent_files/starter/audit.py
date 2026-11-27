# SPDX-License-Identifier: MIT
"""Exercise 44.4 starter: an audit of a change to the agent files."""


def audit(files):
    out = []
    for path, text in sorted(files.items()):
        if path.startswith("claude/agents/"):
            tools = [line for line in text.splitlines() if line.startswith("tools:")]
            if tools and "Write" in tools[0]:
                out.append(("subagent may write", path))
    # TODO: the settings' guard and permissions, and the skills' steps
    return out
