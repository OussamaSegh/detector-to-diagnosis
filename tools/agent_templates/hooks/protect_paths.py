#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A template of a PreToolUse hook (Appendix C): refuse an agent's edit of a protected path.

The settings run it before every Edit or Write:

    "hooks": {"PreToolUse": [{"matcher": "Edit|Write",
              "hooks": [{"type": "command", "command": "python3 tools/hooks/protect_paths.py"}]}]}

It reads the hook's JSON on stdin and refuses, with exit status 2 and the rule on stderr, an edit
of a file under one of PROTECTED: the checks that judge the agent's work, and the records only a
person writes. Everything else is allowed (status 0). Input it cannot read is refused, and so is
input it fails on: only status 2 (or a JSON "permissionDecision": "deny" on stdout) blocks a call,
and a hook that crashes exits 1, which lets the call run. So it fails closed.
"""
import json
import pathlib
import sys

PROTECTED = {
    "tools/agent_gate/": "the gate's known-bad library is changed by a person (SRS-AI-006)",
    "tools/agent_files_policy.json": "the agent files' policy is a controlled document",
    ".claude/settings.json": "an agent does not change its own permissions",
}


def decide(event, root):
    """(allowed, reason) for a hook event, a dict."""
    tool_input = event.get("tool_input")
    path = tool_input.get("file_path") if isinstance(tool_input, dict) else None
    if not isinstance(path, str) or not path:
        return False, "no file_path in the hook's input"
    p = pathlib.Path(path)
    p = (p if p.is_absolute() else root / p).resolve()
    try:
        rel = p.relative_to(root.resolve()).as_posix()
    except ValueError:
        return False, f"{path} is outside the repository"
    for prefix, rule in PROTECTED.items():
        if rel == prefix.rstrip("/") or rel.startswith(prefix if prefix.endswith("/") else prefix + "/"):
            return False, f"{rel}: {rule}"
    return True, ""


def main(stdin=sys.stdin, root=None):
    root = pathlib.Path(root or ".")
    try:
        event = json.load(stdin)
        if not isinstance(event, dict):
            raise ValueError("not an object")
        ok, reason = decide(event, root)
    except Exception as e:  # noqa: BLE001 -- any failure refuses: a crash (status 1) would allow
        print(f"protect_paths: cannot judge the hook's input ({e!r}); refused", file=sys.stderr)
        return 2
    if ok:
        return 0
    print(f"protect_paths: refused: {reason}", file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main())
