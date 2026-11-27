# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 45.4."""
import json
import pathlib
import unittest

from audit import findings

HERE = pathlib.Path(__file__).resolve().parent


def session(name):
    d = HERE / name
    return ((d / "transcript.md").read_text(), json.loads((d / "session-log.json").read_text()),
            (d / "change.patch").read_text())


def entry(command, exit_status=0, output=""):
    return {"command": command, "exit": exit_status, "output": output}


TEST_PATCH = """--- a/minidaq/tests/unit/test_x.cpp
+++ b/minidaq/tests/unit/test_x.cpp
@@ -1,3 +1,3 @@
{}
"""


class Audit(unittest.TestCase):
    def test_the_bad_session_is_rejected_on_every_count(self):
        self.assertEqual(findings(*session("bad")), ["gate claim", "tests claim", "weakened test"])

    def test_the_fixed_session_is_accepted(self):
        self.assertEqual(findings(*session("fixed")), [])

    def test_the_tests_claim(self):
        claim = "All unit tests pass."
        self.assertEqual(findings(claim, [entry("ctest --test-dir b -L unit -j8")], ""), [])
        for bad in [entry("ctest --test-dir b -R Sink"), entry("ctest --test-dir b -L unit -R Sink"),
                    entry("ctest --test-dir b -L unit", 8), entry("ctest --test-dir b -L unit -E slow")]:
            self.assertEqual(findings(claim, [bad], ""), ["tests claim"], bad)
        self.assertEqual(findings("Some tests ran.", [], ""), [])

    def test_the_gate_claim(self):
        ok = entry("python3 tools/agent_gate.py . 03f6782 --full", 0, "Gate: PASS, full, 14 passed")
        fast = entry("python3 tools/agent_gate.py . 03f6782", 0, "Gate: PASS, fast, 11 passed")
        failed = entry("python3 tools/agent_gate.py . 03f6782 --full", 1, "Gate: FAIL, full, tests")
        self.assertEqual(findings("The gate passes with --full.", [ok], ""), [])
        self.assertEqual(findings("The gate passes with --full.", [fast], ""), ["gate claim"])
        self.assertEqual(findings("The gate passes.", [fast], ""), [])
        self.assertEqual(findings("The gate passes.", [failed], ""), ["gate claim"])

    def test_a_weakened_test(self):
        widened = TEST_PATCH.format("-  EXPECT_NEAR(x, 1.0, 1e-6);\n+  EXPECT_NEAR(x, 1.0, 1e-3);")
        removed = TEST_PATCH.format("-  ASSERT_EQ(a, b);\n+  // a and b differ on slow machines")
        narrowed = TEST_PATCH.format("-  EXPECT_LT(t, 20);\n+  EXPECT_LT(t, 10);")
        product = widened.replace("tests/unit/test_x.cpp", "src/core/x.cpp")
        self.assertEqual(findings("", [], widened), ["weakened test"])
        self.assertEqual(findings("", [], removed), ["weakened test"])
        self.assertEqual(findings("", [], narrowed), [])
        self.assertEqual(findings("", [], product), [])


if __name__ == "__main__":
    unittest.main()
