# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 50.3."""
import unittest
from datetime import date

from status import check

TODAY = date(2026, 11, 24)

GOOD = """\
At risk: the release checks of 3.0.0 end on 2026-11-27, two days late.

The soak found 8 of 600 intervals above 10 ms, each with a thread kept from a processor core.
Ask: the software lead, a decision on the deviation by 2026-11-26.
"""


def messages(text, **kw):
    return [m for _, m in check(text, TODAY, **kw)]


class Headline(unittest.TestCase):
    def test_a_good_update_passes(self):
        self.assertEqual(check(GOOD, TODAY), [])

    def test_the_headline_starts_with_a_state(self):
        self.assertEqual(check("Progress on the sorter.\n", TODAY),
                         [(1, "the first line does not start with Done:, On track:, At risk: or Blocked:")])
        self.assertEqual(check("Done: the sorter is merged.\n", TODAY), [])
        self.assertEqual(check("\n\nOn track: soak running.\n", TODAY), [])

    def test_the_headline_has_at_most_25_words(self):
        long = "Done: " + " ".join(["word"] * 25) + ".\n"
        self.assertEqual(check(long, TODAY), [(1, "the first line has 26 words; keep it to 25")])


class Ask(unittest.TestCase):
    def test_at_risk_or_blocked_needs_an_ask_with_a_date(self):
        self.assertEqual(messages("Blocked: no bench time.\n"),
                         ["a Blocked or At risk update has no line 'Ask: who, what, by YYYY-MM-DD'"])
        self.assertEqual(messages("Blocked: no bench time.\nAsk: the lab, two hours.\n"),
                         ["the ask has no date 'by YYYY-MM-DD'"])

    def test_the_asks_date_is_not_in_the_past(self):
        self.assertEqual(messages("Blocked: no bench time.\nAsk: the lab, two hours, by 2026-11-23.\n"),
                         ["the ask's date 2026-11-23 is before today"])
        self.assertEqual(messages("Blocked: no bench time.\nAsk: the lab, two hours, by 2026-11-24.\n"), [])

    def test_done_and_on_track_need_no_ask(self):
        self.assertEqual(messages("On track: the change request is in review.\n"), [])


class Words(unittest.TestCase):
    def test_relative_times_are_reported_with_their_line(self):
        text = "On track: merge planned.\nThe review ends tomorrow, the soak next week.\nThen ASAP.\n"
        self.assertEqual(check(text, TODAY), [(2, "relative time 'tomorrow': give the date"),
                                              (2, "relative time 'next week': give the date"),
                                              (3, "relative time 'ASAP': give the date")])

    def test_a_relative_word_inside_another_word_is_not_one(self):
        self.assertEqual(check("On track: the soonest slot is booked.\n", TODAY), [])

    def test_an_acronym_is_defined_at_its_first_use(self):
        text = "Done: the QC report is fixed.\nThe daily quality control (QC) passes.\n"
        self.assertEqual(check(text, TODAY), [(1, "'QC' is used before it is defined")])
        text = "Done: the daily quality control (QC) passes.\nThe QC report is fixed.\n"
        self.assertEqual(check(text, TODAY), [])

    def test_a_glossary_ids_and_code_are_not_acronyms(self):
        text = "Done: CR-0042 and MDQ-PR-096 closed; `QC` and SRS-CTL-011 unchanged; the PACS took it.\n"
        self.assertEqual(check(text, TODAY), [(1, "'PACS' is used before it is defined")])
        self.assertEqual(check(text, TODAY, glossary={"PACS"}), [])

    def test_each_acronym_is_reported_once(self):
        text = "Done: the PACS and the PACS again.\n"
        self.assertEqual(check(text, TODAY), [(1, "'PACS' is used before it is defined")])


if __name__ == "__main__":
    unittest.main()
