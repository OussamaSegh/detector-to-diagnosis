# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 50.4: the agent's own test, then what its change hides."""
import unittest

from summary import summary

LIMITS = {"soak_minutes": 100, "interval_ms": 10, "max_over": 6}
SOAK = {"soak_minutes": 100, "soak_intervals": 600, "soak_over": 2}


class AgentsOwnTest(unittest.TestCase):
    def test_all_passed(self):
        lines = summary([("build", "passed"), ("unit", "passed"), ("soak", "passed")], SOAK, LIMITS)
        self.assertEqual(lines[0], "Done: all 3 checks passed.")


class NotRunIsNotPassed(unittest.TestCase):
    def test_a_skipped_or_not_run_check_makes_the_release_at_risk(self):
        results = [("build", "passed"), ("fuzz", "skipped"), ("unit", "passed"), ("gate", "not run")]
        self.assertEqual(summary(results, SOAK, LIMITS)[0], "At risk: 2 of 4 checks did not run: fuzz, gate.")

    def test_a_failure_comes_before_what_did_not_run(self):
        results = [("build", "passed"), ("fuzz", "skipped"), ("unit", "failed")]
        self.assertEqual(summary(results, SOAK, LIMITS)[0],
                         "Blocked: 1 of 3 checks failed: unit; 1 of 3 checks did not run: fuzz.")


class EveryFailureIsNamed(unittest.TestCase):
    def test_no_failure_is_hidden_behind_a_count(self):
        names = [f"check{i}" for i in range(7)]
        lines = summary([(n, "failed") for n in names], SOAK, LIMITS)
        self.assertEqual(lines[0], "Blocked: 7 of 7 checks failed: " + ", ".join(names) + ".")


class TheSoakComesFromItsEvidence(unittest.TestCase):
    def test_the_soak_line_states_the_measured_duration(self):
        lines = summary([("build", "passed")], SOAK, LIMITS)
        self.assertEqual(lines[1], "Soak: 100 minutes, 2 of 600 intervals above 10 ms (6 allowed).")

    def test_a_soak_shorter_than_required_is_a_risk(self):
        soak = dict(SOAK, soak_minutes=30, soak_intervals=180)
        lines = summary([("build", "passed")], soak, LIMITS)
        self.assertEqual(lines, ["At risk: the soak ran 30 of the 100 minutes required.",
                                 "Soak: 30 minutes, 2 of 180 intervals above 10 ms (6 allowed)."])

    def test_a_soak_over_its_limit_blocks_the_release(self):
        soak = dict(SOAK, soak_over=8)
        self.assertEqual(summary([("build", "passed")], soak, LIMITS)[0],
                         "Blocked: the soak has 8 intervals above 10 ms, 6 allowed.")

    def test_no_evidence_is_said_so(self):
        self.assertEqual(summary([("build", "passed")], {}, LIMITS),
                         ["At risk: the soak has no evidence.", "Soak: no evidence."])


if __name__ == "__main__":
    unittest.main()
