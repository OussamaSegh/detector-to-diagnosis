# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 42.3."""
import pathlib
import unittest

import suites
from mutants import mutants, survivors

SOURCE = (pathlib.Path(__file__).resolve().parent / "target.py").read_text()
CHANGED = {i for i, line in enumerate(SOURCE.splitlines(), start=1) if line.endswith("# changed")}


class Mutants(unittest.TestCase):
    def test_only_the_changed_lines_are_mutated(self):
        found = mutants(SOURCE, CHANGED)
        self.assertEqual({r for r, *_ in found}, CHANGED)
        self.assertEqual(sorted((o, n) for _, _, o, n, _ in found),
                         sorted([("!=", "=="), (">=", ">"), ("-", "+"), ("and", "or"),
                                 ("not", ""), ("not", "")]))
        for r, c, o, n, s in found:
            self.assertEqual(s.splitlines()[r - 1][c:c + len(n)], n)
            self.assertNotEqual(s, SOURCE)
            compile(s, "<mutant>", "exec")  # every mutant is a program
            self.assertEqual(len(s.splitlines()), len(SOURCE.splitlines()))
        self.assertEqual(mutants('x = "a < b"  # 1 < 2\n', {1}), [], "strings and comments stay")

    def test_the_weak_suite_leaves_the_boundary_and_the_idle_rule_alive(self):
        alive = {(o, n) for _, _, o, n in survivors(SOURCE, CHANGED, suites.weak)}
        self.assertIn((">=", ">"), alive, "no test at exactly the timeout")
        self.assertIn(("and", "or"), alive, "no test of an idle run")

    def test_the_strong_suite_kills_every_mutant(self):
        self.assertEqual(survivors(SOURCE, CHANGED, suites.strong), [])


if __name__ == "__main__":
    unittest.main()
