# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 51.2."""
import unittest
from datetime import date

from decisions import check, in_force

FIRST = """\
# 2026-11-17 Design review: several readout nodes
- DECISION D-7: Continue the run without a lost node. Because: most of the ring still counts.
- ACTION A-30: Measure the loss with one node off. Owner: test engineer. Due: 2026-11-20.
- NOTE: the physics lead was absent.
"""

SECOND = """\
# 2026-11-24 Design review: node loss
- DECISION D-12: Stop the run when a node is lost. Because: a partial ring biases the image. Supersedes: D-7.
- ACTION A-31: Write the change request for the stop path. Owner: software lead. Due: 2026-11-28.
- DONE A-30
"""

TODAY = date(2026, 11, 25)


class Check(unittest.TestCase):
    def test_a_clean_log_has_no_problem(self):
        self.assertEqual(check([FIRST, SECOND], TODAY), [])

    def test_the_order_of_the_files_does_not_matter(self):
        self.assertEqual(check([SECOND, FIRST], TODAY), [])

    def test_a_decision_without_a_reason(self):
        text = "# 2026-11-24 Review\n- DECISION D-1: Use UDP.\n"
        self.assertEqual(check([text], TODAY), [("2026-11-24", "D-1 has no reason")])

    def test_a_decision_taken_again_under_its_own_id(self):
        again = "# 2026-11-30 Review\n- DECISION D-7: Continue after all. Because: the bias is small.\n"
        self.assertEqual(check([FIRST, again], TODAY),
                         [("2026-11-17", "A-30 is overdue since 2026-11-20"),
                          ("2026-11-30", "D-7 decided again (first on 2026-11-17); supersede it under a new ID")])

    def test_superseding_a_decision_that_does_not_exist(self):
        text = "# 2026-11-24 Review\n- DECISION D-2: Use TCP. Because: loss. Supersedes: D-99.\n"
        self.assertEqual(check([text], TODAY), [("2026-11-24", "D-2 supersedes D-99, which was never decided")])

    def test_an_action_needs_an_owner_and_a_date(self):
        text = ("# 2026-11-24 Review\n- ACTION A-1: Ask the firmware team. Owner: ?. Due: 2026-11-30.\n"
                "- ACTION A-2: Book the bench. Owner: test engineer.\n- ACTION A-3: Read the log.\n")
        self.assertEqual(check([text], TODAY), [("2026-11-24", "A-1 has no owner"),
                                                ("2026-11-24", "A-2 has no due date"),
                                                ("2026-11-24", "A-3 has no owner"),
                                                ("2026-11-24", "A-3 has no due date")])

    def test_an_open_action_past_its_date_is_overdue_and_a_done_one_is_not(self):
        self.assertEqual(check([FIRST], TODAY), [("2026-11-17", "A-30 is overdue since 2026-11-20")])
        self.assertEqual(check([FIRST, SECOND], date(2026, 11, 29)),
                         [("2026-11-24", "A-31 is overdue since 2026-11-28")])

    def test_done_for_an_action_never_assigned(self):
        text = "# 2026-11-24 Review\n- DONE A-77\n"
        self.assertEqual(check([text], TODAY), [("2026-11-24", "DONE A-77, which was never assigned")])

    def test_notes_without_a_dated_heading(self):
        self.assertEqual(check(["- DECISION D-1: x. Because: y.\n"], TODAY),
                         [("?", "a meeting without a heading '# YYYY-MM-DD title'")])


class InForce(unittest.TestCase):
    def test_a_superseded_decision_is_no_longer_in_force(self):
        self.assertEqual(in_force([SECOND, FIRST]), {"D-12": "Stop the run when a node is lost."})

    def test_decisions_in_the_order_they_were_taken(self):
        third = "# 2026-12-01 Review\n- DECISION D-13: Keep MDQ-L2. Because: readers exist.\n"
        self.assertEqual(list(in_force([third, FIRST, SECOND])), ["D-12", "D-13"])


if __name__ == "__main__":
    unittest.main()
