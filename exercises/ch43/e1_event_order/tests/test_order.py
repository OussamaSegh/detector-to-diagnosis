# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 43.1."""
import copy
import unittest

from order import check

RUN = [
    {"id": 1, "ok": True, "seq": 40, "snapshot": {"state": "configured"}},
    {"event": "state", "seq": 41, "state": "running", "from": "configured", "run_id": 6},
    {"id": 2, "ok": True, "seq": 41},  # start's response, after its event
    {"event": "audit", "seq": 43, "action": "stop"},  # 42 was a kind this client did not ask for
    {"event": "state", "seq": 44, "state": "stopping", "from": "running", "run_id": 6},
    {"id": 3, "ok": True, "seq": 44},
    {"event": "integrity", "seq": 45, "run_id": 6, "integrity": {"complete": True}},
    {"event": "state", "seq": 46, "state": "configured", "from": "stopping", "run_id": 6},
]


class Order(unittest.TestCase):
    def test_a_correct_run_passes(self):
        self.assertEqual(check(RUN), [])

    def test_a_sequence_that_goes_back(self):
        lines = copy.deepcopy(RUN)
        lines[7]["seq"] = 45  # the same number as the verdict before it
        self.assertEqual(check(lines), [(7, "sequence")])

    def test_an_event_after_the_response_it_belongs_before(self):
        lines = copy.deepcopy(RUN)
        lines[1], lines[2] = lines[2], lines[1]  # start's response before its running event
        self.assertEqual(check(lines), [(2, "after response")])

    def test_the_verdict_comes_before_the_end_of_the_run(self):
        lines = copy.deepcopy(RUN)
        lines[6], lines[7] = lines[7], lines[6]
        lines[6]["seq"], lines[7]["seq"] = 45, 46
        self.assertEqual(check(lines), [(6, "integrity first")])
        other = copy.deepcopy(RUN)
        other[6]["run_id"] = 5  # the verdict of another run
        self.assertEqual(check(other), [(7, "integrity first")])

    def test_events_lost(self):
        lines = copy.deepcopy(RUN)
        lines.insert(4, {"event": "events_lost", "count": 3, "last_seq": 50})
        self.assertEqual([p for p in check(lines) if p[1] == "sequence"][0], (5, "sequence"),
                         "after a loss up to 50, an event at 44 is not new")
        good = copy.deepcopy(RUN[:4]) + [{"event": "events_lost", "count": 2, "last_seq": 45},
                                         {"event": "state", "seq": 46, "state": "configured",
                                          "from": "running", "run_id": 6}]
        self.assertEqual(check(good), [])
        bad = copy.deepcopy(RUN[:4]) + [{"event": "events_lost", "count": 1, "last_seq": 43}]
        self.assertEqual(check(bad), [(4, "lost")])


if __name__ == "__main__":
    unittest.main()
