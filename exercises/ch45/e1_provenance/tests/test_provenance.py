# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 45.1."""
import unittest

from provenance import problems, trailers

BASE = "8b1eeabb7d0e18ce804f42a7388623b817e53c03"
GOOD = """Sorter: refuse a window wider than half the period

The window is checked when the configuration is loaded (CR-0041).

Implements: CR-0041
Tests: SorterConfig.RefusesAWindowWiderThanHalfThePeriod
Gate: PASS, fast, 11 passed, 1 skipped, since 8b1eeab
Review: change control checklist, items 1 to 6.
Co-Authored-By: Claude <noreply@anthropic.com>
"""


class Provenance(unittest.TestCase):
    def test_a_complete_message_passes(self):
        self.assertEqual(problems(GOOD, BASE), [])
        self.assertEqual(trailers(GOOD)[0], ("Implements", "CR-0041"))

    def test_each_missing_piece_is_named(self):
        self.assertEqual(problems(GOOD.replace("Implements: CR-0041\n", ""), BASE), ["reference"])
        self.assertEqual(problems(GOOD.replace("Implements: CR-0041", "Implements: the spec"), BASE), ["reference"])
        self.assertEqual(problems(GOOD.replace("Tests: SorterConfig.RefusesAWindowWiderThanHalfThePeriod\n", ""), BASE), ["tests"])
        self.assertEqual(problems(GOOD.replace("Gate: PASS, fast, 11 passed, 1 skipped, since 8b1eeab\n", ""), BASE), ["gate"])

    def test_a_line_in_the_body_is_not_a_trailer(self):
        msg = GOOD.replace("(CR-0041).\n", "(CR-0041).\nGate: PASS, since 8b1eeab\n").replace(
            "Gate: PASS, fast, 11 passed, 1 skipped, since 8b1eeab\n", "")
        self.assertIn("gate", problems(msg, BASE))

    def test_a_block_broken_by_a_blank_line_is_body_text(self):
        msg = GOOD.replace("Tests: Sorter", "\nTests: Sorter")
        self.assertEqual(dict(trailers(msg)).get("Implements"), None)
        self.assertIn("reference", problems(msg, BASE))
        msg = GOOD.replace("Review: change", "Reviewed by the lead.\nReview: change")
        self.assertEqual(trailers(msg), [])

    def test_the_gate_must_pass_on_the_base_it_started_from(self):
        self.assertEqual(problems(GOOD.replace("Gate: PASS", "Gate: FAIL"), BASE), ["gate"])
        self.assertEqual(problems(GOOD.replace("since 8b1eeab", "since 03f6782"), BASE), ["gate base"])
        self.assertEqual(problems(GOOD.replace(", since 8b1eeab", ""), BASE), ["gate base"])
        two = GOOD.replace("Review:", "Gate: PASS, since 8b1eeab\nReview:")
        self.assertEqual(problems(two, BASE), ["gate"])
        wrapped = GOOD.replace("1 skipped, since 8b1eeab", "1 skipped,\n  since 8b1eeab")
        self.assertEqual(problems(wrapped, BASE), [])

    def test_a_commit_without_an_assistant_needs_nothing(self):
        self.assertEqual(problems("Fix a typo\n\nReview: change control checklist, items 1 to 6.\n", BASE), [])
        self.assertEqual(problems(GOOD.replace("Co-Authored-By: Claude <noreply@anthropic.com>",
                                               "Co-Authored-By: A Person <a@example.invalid>"), BASE), [])


if __name__ == "__main__":
    unittest.main()
