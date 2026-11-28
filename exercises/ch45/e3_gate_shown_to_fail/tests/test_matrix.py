# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 45.3."""
import pathlib
import unittest

from matrix import escapes, false_alarms, parse, sole_catchers, thin

HERE = pathlib.Path(__file__).resolve().parent
SMALL = """# a gate with three checks
case a b c verdict expected
k1 X . . FAIL a
k2 X X . FAIL b
k3 . . . PASS c
k4 . s . PASS b
good . . X FAIL none
## per check
a 2 k1 k2
"""


class Matrix(unittest.TestCase):
    def test_parse(self):
        checks, rows = parse(SMALL)
        self.assertEqual(checks, ["a", "b", "c"])
        self.assertEqual(set(rows), {"k1", "k2", "k3", "k4", "good"})
        self.assertEqual(rows["k2"], ({"a": "X", "b": "X", "c": "."}, "FAIL", "b"))

    def test_escapes_are_changes_no_check_rejects(self):
        self.assertEqual(escapes(SMALL), ["k3", "k4"])  # a skipped check rejects nothing

    def test_false_alarms_are_good_changes_rejected(self):
        self.assertEqual(false_alarms(SMALL), ["good"])

    def test_sole_catchers(self):
        self.assertEqual(sole_catchers(SMALL), {"a": ["k1"]})

    def test_thin_checks(self):
        self.assertEqual(thin(SMALL), ["b", "c"])

    def test_minidaq_s_gate(self):
        text = (HERE / "gate-matrix.txt").read_text()
        checks, rows = parse(text)
        self.assertEqual(len(checks), 11)
        self.assertEqual(escapes(text), ["11-crc-reads-a-byte-twice"])
        self.assertEqual(false_alarms(text), [])
        self.assertEqual(thin(text), [c for c in checks if c not in ("trace", "documents")])
        sole = sole_catchers(text)
        self.assertEqual(sole["trace"], ["04-test-loses-its-tag"])
        self.assertNotIn("requirements", sole)


if __name__ == "__main__":
    unittest.main()
