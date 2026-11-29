# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 42.2."""
import unittest

from verdict import cut, verdict

WINDOW, DELAY = 4_000, 100_000


def node(name, state="delivering", foreign=0, t_last=None):
    n = {"name": name, "state": state, "foreign_singles": foreign}
    if t_last is not None:
        n["t_last_ps"] = t_last
    return n


class Verdict(unittest.TestCase):
    def test_a_clean_run_is_complete(self):
        for nodes in [None, [node("a"), node("b", "ended")]]:
            v = verdict({"fault": None, "nodes": nodes}, WINDOW, DELAY)
            self.assertEqual(v, {"complete": True, "losses": []})

    def test_each_loss_alone(self):
        v = verdict({"fault": None, "nodes": [node("a"), node("b", "lost", t_last=5_000_000)]},
                    WINDOW, DELAY)
        self.assertFalse(v["complete"])
        self.assertEqual(v["losses"], [{"counter": "/nodes/1/lost", "count": 1}])
        self.assertEqual(v["lost_nodes"], [{"node": 1, "name": "b", "t_last_ps": 5_000_000,
                                            "complete_until_ps": 4_896_000}])
        v = verdict({"fault": None, "nodes": [node("a", foreign=3), node("b")]}, WINDOW, DELAY)
        self.assertEqual(v, {"complete": False,
                             "losses": [{"counter": "/nodes/0/foreign_singles", "count": 3}]})
        v = verdict({"fault": "detector: link down", "nodes": [node("a"), node("b")]},
                    WINDOW, DELAY)
        self.assertEqual(v, {"complete": False, "losses": []})
        v = verdict({"fault": None, "nodes": [node("a"), node("b", "lost")]}, WINDOW, DELAY)
        self.assertIsNone(v["lost_nodes"][0]["complete_until_ps"], "it delivered nothing")

    def test_the_earlier_loss_governs_the_cut(self):
        v = verdict({"fault": None, "nodes": [node("a", "lost", t_last=9_000_000), node("b"),
                                              node("c", "lost", t_last=2_000_000)]}, WINDOW, DELAY)
        coincidences = [((t, 1), (t + 1_000, 2)) for t in range(0, 10_000_000, 500_000)]
        kept = cut(coincidences, v)
        self.assertEqual(kept[-1][0][0], 1_500_000)
        self.assertEqual(len(kept), 4)
        self.assertEqual(cut(coincidences, verdict({"fault": None, "nodes": None}, WINDOW, DELAY)),
                         coincidences)
        nothing = verdict({"fault": None, "nodes": [node("a"), node("b", "lost")]}, WINDOW, DELAY)
        self.assertEqual(cut(coincidences, nothing), [])

    def test_the_cut_counts_the_delayed_window(self):
        v = verdict({"fault": None, "nodes": [node("a"), node("b", "lost", t_last=1_000_000)]},
                    WINDOW, DELAY)
        # A delayed coincidence pairs a single with one about DELAY later: one that starts at
        # 900_000 needs singles up to 1_004_000, after the lost node's last time.
        delayed_ok = ((895_000, 1), (995_500, 2))
        delayed_lost = ((900_500, 1), (1_000_600, 2))
        self.assertEqual(cut([delayed_ok, delayed_lost], v), [delayed_ok])


if __name__ == "__main__":
    unittest.main()
