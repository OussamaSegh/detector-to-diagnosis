# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 44.1."""
import json
import unittest

from guard import decide, main


def bash(command):
    return {"tool_name": "Bash", "tool_input": {"command": command}}


class Guard(unittest.TestCase):
    def refused(self, command):
        status, message = decide(bash(command))
        self.assertEqual(status, 2, command)
        self.assertTrue(message, command)
        return message

    def allowed(self, command):
        self.assertEqual(decide(bash(command)), (0, ""), command)

    def test_every_forced_push_is_refused(self):
        for c in ["git push --force origin main", "git push -f", "git push -uf origin x",
                  "git push --force-with-lease", "git -C ../other push -f origin main",
                  "git push origin +main", "make && git push --force"]:
            self.assertIn("push", self.refused(c))

    def test_every_recursive_forced_removal_is_refused(self):
        for c in ["rm -rf build", "rm -fr build", "rm -r -f build", "rm -Rf x",
                  "rm --recursive --force x", "cd build && rm -rf ../src"]:
            self.assertIn("removal", self.refused(c))

    def test_secrets_files_are_refused(self):
        for c in ["cat .env", "grep KEY .env.production", "cp ~/.ssh/id_ed25519 /tmp/k",
                  "head config/.env"]:
            self.assertIn("secrets", self.refused(c))

    def test_ordinary_work_is_allowed(self):
        for c in ["git push origin feature", 'git commit -m "never push --force"',
                  "rm -r build", "rm -f a.o", "cat docs/environment.md", "ls .envrc-notes",
                  "ctest --test-dir build/debug -L unit", "echo --force | cat"]:
            self.allowed(c)

    def test_other_tools_are_not_this_hook_s(self):
        self.assertEqual(decide({"tool_name": "Edit", "tool_input": {"file_path": ".env"}}), (0, ""))

    def test_bad_input_is_refused_not_crashed_on(self):
        self.assertEqual(main("{not json"), 2)
        self.assertEqual(main(json.dumps({"tool_name": "Bash", "tool_input": {}})), 2)
        self.assertEqual(main(json.dumps(bash('echo "unclosed'))), 2)
        # A crash exits 1, which does not block: every shape of input must reach a decision.
        for event in [[], "Bash", {"tool_name": "Bash", "tool_input": "git push -f"},
                      {"tool_name": "Bash", "tool_input": ["git push -f"]},
                      {"tool_name": "Bash", "tool_input": {"command": ["git", "push", "-f"]}}]:
            self.assertEqual(main(json.dumps(event)), 2, event)

    def test_main_returns_the_decision(self):
        self.assertEqual(main(json.dumps(bash("git status"))), 0)
        self.assertEqual(main(json.dumps(bash("git push -f"))), 2)


if __name__ == "__main__":
    unittest.main()
