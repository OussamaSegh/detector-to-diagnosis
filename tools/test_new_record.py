#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of tools/new_record.py, the tool behind the /change-request and /problem-report
commands (roadmap 3.0.0, Theme P; Chapter 44)."""
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
TOOL = HERE / "new_record.py"


def run(root, *args):
    return subprocess.run([sys.executable, "-B", str(TOOL), str(root), *args], capture_output=True, text=True)


class NewRecordTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.tmp.name)
        changes = self.root / "docs/regulatory/changes"
        changes.mkdir(parents=True)
        shutil.copy(ROOT / "docs/regulatory/changes/template.md", changes)
        (changes / "CR-0007-old.md").write_text("# CR-0007: Old change\n")
        (changes / "CR-0003-older.md").write_text("# CR-0003: Older change\n")
        shutil.copy(ROOT / "docs/regulatory/problem-reports.json", self.root / "docs/regulatory/")
        self.reports_before = (self.root / "docs/regulatory/problem-reports.json").read_text()

    def tearDown(self):
        self.tmp.cleanup()

    def test_a_change_request_takes_the_next_number_and_the_template(self):

        # REQ: SRS-AI-014
        p = run(self.root, "cr", "Read-only tool server", "--source", "improvement: roadmap 3.0.0",
                "--date", "2026-11-27")
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(p.stdout.strip(), "docs/regulatory/changes/CR-0008-read-only-tool-server.md")
        text = (self.root / p.stdout.strip()).read_text()
        self.assertTrue(text.startswith("# CR-0008: Read-only tool server\n"))
        self.assertIn("| Status | proposed |", text)
        self.assertIn("| Requested | 2026-11-27, by software lead |", text)
        self.assertIn("| Source | improvement: roadmap 3.0.0 |", text)
        self.assertIn("| Decision | pending |", text)
        self.assertIn("## Impact analysis", text)

    def test_a_title_used_before_is_refused(self):

        # REQ: SRS-AI-014
        p = run(self.root, "cr", "old change")
        self.assertEqual(p.returncode, 1)
        self.assertIn("CR-0007", p.stderr)
        self.assertEqual(len(list((self.root / "docs/regulatory/changes").glob("CR-*.md"))), 2)

    def test_a_problem_report_is_appended_open_and_unevaluated(self):

        # REQ: SRS-AI-014
        p = run(self.root, "pr", "The sorter drops a pair at the wrap", "--item", "sorter",
                "--found", "review of a recorded agent change", "--date", "2026-11-27")
        self.assertEqual(p.returncode, 0, p.stderr)
        before = json.loads(self.reports_before)["reports"]
        after = json.loads((self.root / "docs/regulatory/problem-reports.json").read_text())["reports"]
        self.assertEqual(after[:-1], before)  # nothing else changed
        new = after[-1]
        last = max(int(r["id"][-3:]) for r in before)
        self.assertEqual(new["id"], f"MDQ-PR-{last + 1:03d}")
        self.assertEqual(p.stdout.strip(), new["id"])
        self.assertEqual(new["status"], "open")
        self.assertEqual(new["found"], "2026-11-27, review of a recorded agent change")
        self.assertIsNone(new["evaluation"]["safety_relevant"])  # a person evaluates it
        # The file keeps its layout: the diff is the new report and one comma.
        text = (self.root / "docs/regulatory/problem-reports.json").read_text()
        self.assertTrue(text.startswith(self.reports_before.rstrip()[:-len("]\n}")].rstrip()))

    def test_a_found_text_that_starts_with_a_date_is_not_dated_twice(self):

        # REQ: SRS-AI-014
        run(self.root, "pr", "Dated once", "--item", "tools",
            "--found", "2026-11-26, the gate's first run", "--date", "2026-11-27")
        new = json.loads((self.root / "docs/regulatory/problem-reports.json").read_text())["reports"][-1]
        self.assertEqual(new["found"], "2026-11-26, the gate's first run")

    def test_the_new_report_fails_the_anomalies_check_until_evaluated(self):

        # REQ: SRS-AI-014
        run(self.root, "pr", "Something", "--item", "tools", "--found", "a run")
        shutil.copy(ROOT / "CHANGELOG.md", self.root)
        p = subprocess.run([sys.executable, "-B", str(HERE / "anomalies.py"), str(self.root), "--check"],
                           capture_output=True, text=True)
        self.assertNotEqual(p.returncode, 0)
        self.assertIn("safety_relevant", p.stdout + p.stderr)

    def test_a_report_without_item_or_title_is_refused(self):
        self.assertEqual(run(self.root, "pr", "x", "--found", "y").returncode, 1)
        self.assertEqual(run(self.root, "pr", " ", "--item", "a", "--found", "y").returncode, 1)
        self.assertEqual((self.root / "docs/regulatory/problem-reports.json").read_text(), self.reports_before)

    def test_usage_errors(self):
        self.assertEqual(run(self.root, "capa", "x").returncode, 2)
        self.assertEqual(run(self.root, "cr", "x", "--date", "27.11.2026").returncode, 2)


if __name__ == "__main__":
    unittest.main()
