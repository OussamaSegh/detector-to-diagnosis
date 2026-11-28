#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Checks the slash commands in .claude/commands/ (roadmap 3.0.0, Theme P; Chapter 44).

A command is a prompt that a person starts by name, so it is an agent file: it is versioned,
owned and checked like the subagent and the skill (tools/check_agent_files.py), with the same
functions. Until the agent files' policy has a kind for commands (proposed to the integration
of 3.0.0), the rules for that kind are here:

- frontmatter with description, allowed-tools, version and owner; the version is the last row
  of the document history;
- `disable-model-invocation: true`: a command that writes a record runs only when a person asks;
- allowed-tools within Read, Grep, Glob, read-only git and `Bash(python3 tools/NAME.py *)`, where
  NAME.py exists and a CTest test runs it or its test_NAME.py: a command is a thin wrapper over a
  tested tool;
- every path and test it names exists, and it holds nothing private.
"""
import pathlib
import re
import sys
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import check_agent_files as caf  # noqa: E402

COMMANDS = ROOT / ".claude/commands"
REQUIRED = ("description", "allowed-tools", "version", "owner")
PLAIN = {"Read", "Grep", "Glob", "Bash(git status *)", "Bash(git diff *)", "Bash(git log *)"}
WRAPPED = re.compile(r"Bash\(python3 (tools/[\w-]+\.py) \*\)")


def tested(script):
    """True if a CTest test runs the script or its test_*.py."""
    test = script.replace("tools/", "tools/test_")
    for cm in ROOT.rglob("CMakeLists.txt"):
        if "build" in cm.parts or ".deps" in cm.parts:
            continue
        text = cm.read_text(errors="replace")
        for m in re.finditer(r"add_test\(NAME[^)]*\)", text, re.S):
            if script in m.group(0) or test in m.group(0):
                return True
    return False


def problems(rel, text):
    fm = caf.frontmatter(text)
    if fm is None:
        return [f"{rel}: no frontmatter"]
    out = [f"{rel}: frontmatter lacks '{f}'" for f in REQUIRED if not fm.get(f)]
    if fm.get("disable-model-invocation") != "true":
        out.append(f"{rel}: a command that writes records sets disable-model-invocation: true")
    version = fm.get("version", "")
    if not version.isdigit() or caf.history_version(text) != int(version):
        out.append(f"{rel}: version {version!r} is not the last row of its document history")
    for tool in caf.tools_of(fm.get("allowed-tools", "")):
        m = WRAPPED.fullmatch(tool)
        if tool in PLAIN:
            continue
        if not m:
            out.append(f"{rel}: allows {tool}, which a command may not")
        elif not (ROOT / m.group(1)).is_file():
            out.append(f"{rel}: allows {m.group(1)}, which does not exist")
        elif not tested(m.group(1)):
            out.append(f"{rel}: wraps {m.group(1)}, which no CTest test runs")
    files = caf.tracked(ROOT)
    tests = {n for f in files if f.endswith("CMakeLists.txt") and (ROOT / f).is_file()
             for n in caf.ADD_TEST.findall((ROOT / f).read_text(errors="replace"))}
    out += caf.check_references(rel, text, ROOT, files, tests)
    out += caf.check_private(rel, text)
    return out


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
