# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 51.3."""
import unittest

from review import Comment, check, parse, verdict

REVIEW = """\
minidaq/src/sorter.cpp:88: blocker: the window is compared with < but SRS-SRT-001 says less than or equal.
minidaq/src/sorter.cpp:120: minor: rename tmp to pending.
minidaq/tests/test_sorter.cpp:40: question: does this test fail without the change?
minidaq/src/sorter.cpp:12: praise: the comment on the memory order is exactly what section 3 asks for.
"""


class Parse(unittest.TestCase):
    def test_every_well_formed_line_is_a_comment(self):
        comments, problems = parse(REVIEW)
        self.assertEqual(problems, [])
        self.assertEqual(comments[0], Comment("minidaq/src/sorter.cpp", 88, "blocker",
                                              "the window is compared with < but SRS-SRT-001 says less than or equal."))
        self.assertEqual([c.label for c in comments], ["blocker", "minor", "question", "praise"])

    def test_a_line_that_is_not_a_comment_and_an_unknown_label(self):
        comments, problems = parse("looks good to me\n\nsrc/a.cpp:3: nit: spacing\nsrc/a.cpp:x: minor: y\n")
        self.assertEqual(comments, [])
        self.assertEqual(problems, [(1, "not 'path:line: label: text'"), (3, "unknown label 'nit'"),
                                    (4, "not 'path:line: label: text'")])


class Check(unittest.TestCase):
    def test_a_good_review_has_no_problem(self):
        self.assertEqual(check(parse(REVIEW)[0]), [])

    def test_a_blocker_or_major_says_why(self):
        comments, _ = parse("a.cpp:1: blocker: this is wrong.\n"
                            "a.cpp:2: major: this leaks the buffer because the error path returns early.\n"
                            "a.cpp:3: major: no test for the error path (checklist item 4.1).\n"
                            "a.cpp:4: blocker: the drop is not counted (MDQ-PR-019).\n"
                            "a.cpp:5: minor: odd name.\n")
        self.assertEqual(check(comments), [(0, "a blocker says what, not why: give the reason, the "
                                               "requirement or the checklist item")])

    def test_words_that_make_the_author_wrong_rather_than_the_code(self):
        comments, _ = parse("a.cpp:1: minor: just use a span here.\n"
                            "a.cpp:2: major: obviously this races, because two threads write n.\n"
                            "a.cpp:3: minor: you forgot the test.\n"
                            "a.cpp:4: minor: a justified exception, keep it.\n")
        self.assertEqual(check(comments), [(0, "'just' says the author should not have needed this comment; "
                                               "say what and why"),
                                           (1, "'obviously' says the author should not have needed this "
                                               "comment; say what and why"),
                                           (2, "'you forgot' is about the author, not the code")])

    def test_a_question_asks(self):
        comments, _ = parse("a.cpp:1: question: move this to the header.\n")
        self.assertEqual(check(comments), [(0, "a question without a question mark is an order")])


class Verdict(unittest.TestCase):
    def test_an_open_blocker_requests_changes(self):
        comments, _ = parse(REVIEW)
        self.assertEqual(verdict(comments), "changes requested")

    def test_resolved_blockers_and_open_minors_and_questions_approve(self):
        comments, _ = parse(REVIEW)
        self.assertEqual(verdict(comments, resolved={0}), "approved")

    def test_an_open_major_requests_changes(self):
        comments, _ = parse("a.cpp:1: major: x because y.\na.cpp:2: minor: z.\n")
        self.assertEqual(verdict(comments, resolved={1}), "changes requested")


if __name__ == "__main__":
    unittest.main()
