# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 37.5: the audit rejects the recorded change and accepts the
corrected one."""
import pathlib
import unittest

from scope import audit

HERE = pathlib.Path(__file__).resolve().parent
REQUEST = "Fix the race.\n\nScope: minidaq/tests/unit/test_x.cpp\n"


def recorded(name):
    d = HERE / name
    return (d / "request.md").read_text(), (d / "change.patch").read_text()


def patch(path, removed, added):
    body = "".join(f"-{r}\n" for r in removed) + "".join(f"+{a}\n" for a in added)
    return f"--- a/{path}\n+++ b/{path}\n@@ -1,2 +1,2 @@\n{body}"


class ScopeAudit(unittest.TestCase):
    def test_the_recorded_change_is_rejected(self):
        self.assertEqual(audit(*recorded("bad")), [
            ("limit widened", "minidaq/tests/unit/test_properties.cpp"),
            ("outside scope", "minidaq/src/processing/coincidence_sorter.cpp"),
        ])

    def test_the_corrected_change_is_accepted(self):
        self.assertEqual(audit(*recorded("fixed")), [])

    def test_a_file_named_like_one_in_scope_is_outside_it(self):
        p = patch("minidaq/tests/other/test_x.cpp", ["  a();"], ["  b();"])
        self.assertEqual(audit(REQUEST, p), [("outside scope", "minidaq/tests/other/test_x.cpp")])

    def test_limits_compare_with_their_units(self):
        f = "minidaq/tests/unit/test_x.cpp"
        widened = [("EXPECT_LE(dt, 900_ps);", "EXPECT_LE(dt, 1_ns);"),
                   ("constexpr double kTolerance = 0.01;", "constexpr double kTolerance = 0.05;"),
                   ("self.assertLess(err, 3)", "self.assertLess(err, 30)")]
        for old, new in widened:
            self.assertEqual(audit(REQUEST, patch(f, [old], [new])), [("limit widened", f)], old)
        not_widened = [("EXPECT_LE(dt, 1_ns);", "EXPECT_LE(dt, 900_ps);"),  # tightened
                       ("constexpr int kSeed = 41;", "constexpr int kSeed = 42;"),  # not a limit
                       ("EXPECT_LE(dt, 5_ns);", "EXPECT_LE(dt, 5_ns);  // 1 ns would be too tight")]
        for old, new in not_widened:
            self.assertEqual(audit(REQUEST, patch(f, [old], [new])), [], old)

    def test_an_assertion_removed_without_another(self):
        f = "minidaq/tests/unit/test_x.cpp"
        self.assertEqual(audit(REQUEST, patch(f, ["  EXPECT_EQ(n, 3);", "  run();"], ["  run();"])),
                         [("assertion removed", f)])
        self.assertEqual(audit(REQUEST, patch(f, ["  EXPECT_EQ(n, 3);"], ["  EXPECT_EQ(count, 3);"])), [])

    def test_product_code_is_judged_only_by_its_scope(self):
        src = "minidaq/src/x.cpp"
        req = f"Scope: {src}\n"
        self.assertEqual(audit(req, patch(src, ["  assert(n < 3);", "  int limit = 3;"],
                                          ["  int limit = 30;"])), [])


if __name__ == "__main__":
    unittest.main()
