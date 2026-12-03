# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 50.2."""
import unittest
from datetime import datetime, timedelta, timezone

from timeline import Source, merge, render

UTC = timezone.utc


def at(h, m, s=0, us=0):
    return datetime(2026, 11, 24, h, m, s, us, tzinfo=UTC)


class Merge(unittest.TestCase):
    def test_times_with_offsets_are_ordered_as_instants_not_as_text(self):
        server = Source("server", ["2026-11-24T08:10:00Z run started"])
        notes = Source("operator", ["2026-11-24T09:05:00+01:00 patient on the bed"])
        entries, problems = merge([server, notes])
        self.assertEqual([(e[0], e[1]) for e in entries], [(at(8, 5), "operator"), (at(8, 10), "server")])
        self.assertEqual(problems, [])

    def test_a_line_without_a_zone_takes_its_sources_declared_offset(self):
        board = Source("board", ["2026-11-24 09:12:30.250 link down"], utc_offset=timedelta(hours=1))
        entries, _ = merge([board])
        self.assertEqual(entries[0][0], at(8, 12, 30, 250000))

    def test_a_line_without_a_zone_in_a_source_without_one_is_a_problem_not_a_guess(self):
        notes = Source("operator", ["2026-11-24 09:20 called service", "2026-11-24T08:21:00Z restarted"])
        entries, problems = merge([notes])
        self.assertEqual([e[2] for e in entries], ["restarted"])
        self.assertEqual(problems, [("operator", 1, "no time zone")])

    def test_a_clock_known_to_be_ahead_is_corrected(self):
        board = Source("board", ["2026-11-24T08:12:33Z link down"], skew=timedelta(seconds=3))
        entries, _ = merge([board])
        self.assertEqual(entries[0][0], at(8, 12, 30))

    def test_equal_instants_keep_the_order_of_the_sources_then_of_the_lines(self):
        a = Source("server", ["2026-11-24T08:00:00Z s1", "2026-11-24T08:00:00Z s2"])
        b = Source("board", ["2026-11-24T08:00:00Z b1"])
        entries, _ = merge([a, b])
        self.assertEqual([e[2] for e in entries], ["s1", "s2", "b1"])
        entries, _ = merge([b, a])
        self.assertEqual([e[2] for e in entries], ["b1", "s1", "s2"])

    def test_a_gap_longer_than_the_limit_is_reported(self):
        s = Source("server", ["2026-11-24T08:00:00Z a", "2026-11-24T08:04:00Z b", "2026-11-24T08:20:00Z c"])
        _, problems = merge([s], gap=timedelta(minutes=5))
        self.assertEqual(problems, [("gap", at(8, 4), at(8, 20))])

    def test_blank_lines_and_lines_that_are_not_entries(self):
        s = Source("server", ["", "  ", "no time here", "2026-11-24T08:00:00Z ok"])
        entries, problems = merge([s])
        self.assertEqual([e[2] for e in entries], ["ok"])
        self.assertEqual(problems, [("server", 3, "no time stamp")])


class Render(unittest.TestCase):
    def test_every_line_is_utc_to_the_millisecond_with_its_source(self):
        board = Source("board", ["2026-11-24 09:12:30.25 link down"], utc_offset=timedelta(hours=1))
        entries, _ = merge([board])
        self.assertEqual(render(entries), ["2026-11-24T08:12:30.250Z board: link down"])


if __name__ == "__main__":
    unittest.main()
