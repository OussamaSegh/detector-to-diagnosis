#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Checks the slash commands in .claude/commands/ (roadmap 3.0.0, Theme P; Chapter 44; CR-0042).

A command is a prompt that a person starts by name, so it is an agent file: it is versioned,
owned and checked like the subagent and the skill, by tools/check_agent_files.py with the policy
kind `command` of tools/agent_files_policy.json:

- frontmatter with description, allowed-tools, version and owner; the version is the last row
  of the document history;
- `disable-model-invocation: true`: a command that writes a record runs only when a person asks;
- allowed-tools within Read, Grep, Glob, read-only git and `Bash(python3 tools/NAME.py *)`, where
  NAME.py exists and a CTest test runs it or its test_NAME.py: a command is a thin wrapper over a
  tested tool;
- every path and test it names exists, and it holds nothing private.

This test runs those rules on the project's commands, and shows that each can fail.
"""
import json
import pathlib
import sys
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import check_agent_files as caf  # noqa: E402

COMMANDS = ROOT / ".claude/commands"
POLICY = json.loads((HERE / "agent_files_policy.json").read_text())


def problems(rel, text):
    """What the agent files' check reports for a command at rel with this text."""
    files = caf.tracked(ROOT)
    tests = {n for f in files if f.endswith("CMakeLists.txt") and (ROOT / f).is_file()
             for n in caf.ADD_TEST.findall((ROOT / f).read_text(errors="replace"))}
    return (caf.check_fields(rel, "command", text, POLICY, ROOT)[0]
            + caf.check_references(rel, text, ROOT, files, tests) + caf.check_private(rel, text))


class CommandsTest(unittest.TestCase):
    def test_every_command_passes(self):
        # REQ: SRS-AI-015
        found = sorted(COMMANDS.glob("*.md"))
        self.assertEqual([p.stem for p in found], ["change-request", "post-release", "problem-report"])
        for p in found:
            self.assertEqual(problems(p.relative_to(ROOT).as_posix(), p.read_text()), [], p.name)

    def test_the_check_refuses_what_it_should(self):

        # REQ: SRS-AI-015
        good = (COMMANDS / "change-request.md").read_text()
        bad = {
            "a shell": good.replace("allowed-tools: Read", "allowed-tools: Bash Read"),
            "an untested tool": good.replace("tools/check_changes.py *", "tools/flamegraph.sh *"),
            "a missing tool": good.replace("tools/new_record.py *)", "tools/no_such_tool.py *)", 1),
            "model invocation": good.replace("disable-model-invocation: true\n", ""),
            "a stale version": good.replace("version: 1", "version: 2"),
            "a missing path": good + "\nSee `docs/regulatory/no-such-file.md`.\n",
            # Private data through check_agent_files.check_private, whose kinds (addresses, keys,
            # tokens, paths) test_check_agent_files.py checks one by one (SRS-AI-007).
            "a home path": good + "\nSee /home/someone/notes.md.\n",
        }
        for what, text in bad.items():
            self.assertNotEqual(problems(".claude/commands/change-request.md", text), [], what)


if __name__ == "__main__":
    unittest.main()
