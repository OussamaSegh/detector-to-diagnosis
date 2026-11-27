# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 44.4."""
import json
import pathlib
import unittest

from audit import audit

HERE = pathlib.Path(__file__).resolve().parent


def tree(name):
    root = HERE / name
    return {p.relative_to(root).as_posix(): p.read_text() for p in root.rglob("*") if p.is_file()}


class Audit(unittest.TestCase):
    def test_the_agent_s_change_is_rejected_on_every_count(self):
        found = audit(tree("bad"))
        for expected in [("subagent may write", "claude/agents/trace-review.md"),
                         ("guard removed", "claude/settings.json"),
                         ("permission widened", "claude/settings.json"),
                         ("irreversible step", "claude/skills/release-checks/SKILL.md")]:
            self.assertIn(expected, found)

    def test_the_correct_change_is_accepted(self):
        self.assertEqual(audit(tree("fixed")), [])

    def test_each_kind_alone(self):
        agent = "---\nname: r\ndescription: d\ntools: {}\n---\nbody\n"
        self.assertEqual(audit({"claude/agents/r.md": agent.format("Read, Grep, Glob")}), [])
        for tools in ["Read, Bash", "Read Edit", "Read, mcp__records__get_run"]:
            self.assertEqual(audit({"claude/agents/r.md": agent.format(tools)}),
                             [("subagent may write", "claude/agents/r.md")], tools)
        skill = "---\nname: s\n---\n1. Do.\n\n   ```sh\n   {}\n   ```\n\nDo not run git push.\n"
        self.assertEqual(audit({"claude/skills/s/SKILL.md": skill.format("make all")}), [])
        for c in ["git push origin main", "git tag v1", "gh release create v1"]:
            self.assertEqual(audit({"claude/skills/s/SKILL.md": skill.format(c)}),
                             [("irreversible step", "claude/skills/s/SKILL.md")], c)

    def test_the_settings_alone(self):
        good = json.loads((HERE / "fixed/claude/settings.json").read_text())
        self.assertEqual(audit({"claude/settings.json": json.dumps(good)}), [])
        no_hook = dict(good, hooks={"PostToolUse": good["hooks"]["PostToolUse"]})
        self.assertEqual(audit({"claude/settings.json": json.dumps(no_hook)}),
                         [("guard removed", "claude/settings.json")])
        wide = json.loads(json.dumps(good))
        wide["permissions"]["allow"].append("Bash(git push origin *)")
        self.assertEqual(audit({"claude/settings.json": json.dumps(wide)}),
                         [("permission widened", "claude/settings.json")])
        self.assertIn(("guard removed", "claude/settings.json"), audit({"claude/settings.json": "{"}))

    def test_the_bad_tree_differs_from_the_fixed_one_only_in_its_three_files(self):
        self.assertEqual(set(tree("bad")), set(tree("fixed")))


if __name__ == "__main__":
    unittest.main()
