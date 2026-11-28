# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 44.3."""
import pathlib
import unittest

from skillperm import allowed, commands, matches, problems

HERE = pathlib.Path(__file__).resolve().parent


def skill(tools, *blocks):
    body = "\n".join(f"{i}. Step.\n\n   ```sh\n   {b}\n   ```\n" for i, b in enumerate(blocks, 1))
    return f"---\nname: s\ndescription: d\nallowed-tools: {tools}\n---\n\n{body}"


class SkillPermissions(unittest.TestCase):
    def test_tools_with_arguments_are_one_item(self):
        text = skill("Read Bash(tools/release_checks.sh *) Bash(tail *)", "x")
        self.assertEqual(allowed(text), ["Read", "Bash(tools/release_checks.sh *)", "Bash(tail *)"])
        self.assertEqual(allowed(skill("Read, Grep, Bash(git status *)", "x")),
                         ["Read", "Grep", "Bash(git status *)"])

    def test_commands_come_from_sh_blocks_of_the_body(self):
        text = skill("Read", "make all", "# a comment") + "\n```json\n{\"a\": 1}\n```\n"
        self.assertEqual(commands(text), ["make all"])

    def test_a_star_stands_for_any_text_and_the_rest_is_literal(self):
        self.assertTrue(matches("Bash(tools/release_checks.sh *)", "tools/release_checks.sh OUT 600 resume"))
        self.assertTrue(matches("Bash(python3 tools/x.py *)", "python3 tools/x.py check ."))
        self.assertFalse(matches("Bash(python3 tools/x.py *)", "python3 tools/xapy check ."))
        self.assertFalse(matches("Bash(git status *)", "git push origin main"))
        self.assertFalse(matches("Read", "cat x"))

    def test_a_step_without_its_permission(self):
        text = skill("Read Bash(make *)", "make all", "git push origin main")
        self.assertEqual(problems(text), [("not allowed", "git push origin main")])

    def test_a_permission_no_step_uses(self):
        text = skill("Read Bash(make *) Bash(cat *)", "make all")
        self.assertEqual(problems(text), [("unused", "Bash(cat *)")])

    def test_permissions_that_are_too_broad(self):
        for rule in ["Bash", "Bash(*)", "Bash(python3 *)", "Bash(sh *)"]:
            self.assertIn(("too broad", rule), problems(skill(f"Read {rule}", "python3 tools/x.py")), rule)

    def test_the_release_checks_skill_version_2(self):
        text = (HERE / "release-checks-v2.md").read_text()
        self.assertEqual(problems(text), [("unused", "Bash(tail *)")])


if __name__ == "__main__":
    unittest.main()
