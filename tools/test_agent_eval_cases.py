#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Checks the evals of the agent files in .claude/evals/ (roadmap 3.0.0, Theme P; Chapter 44).

An eval with a case whose input is missing, or whose expected finding has a number the prompt
does not define, cannot fail the agent it evaluates. This test checks the eval itself: each
case's input exists, its findings are numbered as the prompt numbers them, and the scorer
(tools/agent_evals/score.py) passes a report that has the expected findings and fails one that
misses any of them or numbers a finding where none is expected.
"""
import json
import pathlib
import re
import sys
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
EVALS = ROOT / ".claude/evals"
sys.path.insert(0, str(HERE / "agent_evals"))
import score  # noqa: E402


def report_for(case):
    if case["expected"] == "none":
        return "No findings. The record may be drafted.\n"
    return "".join(f"{e['finding']}. {' and '.join(e['mentions'])}: found in the evidence.\n"
                   for e in case["expected"])


class EvalCasesTest(unittest.TestCase):
    def suites(self):
        found = sorted(EVALS.glob("*/cases.json"))
        self.assertTrue(found)
        return [(p.parent, json.loads(p.read_text())) for p in found]

    def test_every_case_has_its_input_and_numbered_findings(self):

        # REQ: SRS-AI-016
        for folder, spec in self.suites():
            agent_file = spec.get("skill") or spec.get("agent")
            self.assertTrue((ROOT / agent_file).is_file(), agent_file)
            prompt = (folder / "prompt.md").read_text()
            numbers = {int(n) for n in re.findall(r"^> (\d)\. ", prompt, re.M)}
            self.assertTrue(numbers, folder)
            ids = [c["id"] for c in spec["cases"]]
            self.assertEqual(len(ids), len(set(ids)))
            self.assertIn("none", [c["expected"] for c in spec["cases"]], "a case where nothing is wrong")
            for case in spec["cases"]:
                self.assertTrue((ROOT / case["input"]).is_dir(), case["id"])
                if case["expected"] != "none":
                    for e in case["expected"]:
                        self.assertIn(e["finding"], numbers, case["id"])
                        self.assertTrue(e["mentions"], case["id"])

    def test_the_scorer_passes_a_right_report_and_fails_a_wrong_one(self):

        # REQ: SRS-AI-016
        for _, spec in self.suites():
            for case in spec["cases"]:
                self.assertTrue(score.score(case, report_for(case))[1], case["id"])
                if case["expected"] == "none":
                    wrong = "1. part 3 failed.\n"
                else:
                    wrong = report_for(dict(case, expected=case["expected"][1:])) or "No findings.\n"
                self.assertFalse(score.score(case, wrong)[1], case["id"])

    def test_the_release_runs_say_what_the_case_expects(self):

        # REQ: SRS-AI-016
        base = EVALS / "release-checks"
        text = (base / "part-fails/release-checks.txt").read_text()
        self.assertIn("FAIL  system test report", text)
        self.assertFalse((base / "part-fails/rerun-part-3.md").exists())
        self.assertTrue((base / "second-failure/rerun-part-3.md").exists())
        self.assertEqual((base / "second-failure/release-checks.txt").read_text().count("failed (part 3)"), 2)
        stopped = (base / "part-stopped/release-checks.txt").read_text()
        self.assertTrue(stopped.rstrip().endswith("## part 5"))
        all_pass = (base / "all-pass/release-checks.txt").read_text()
        self.assertEqual(all_pass.count("all release checks passed"), 5)
        self.assertNotIn("FAIL", all_pass)
        commits = {(base / "mixed-commits" / f).read_text() for f in
                   ["commit.txt", "commit-part-2.txt", "commit-part-3.txt", "commit-part-4.txt", "commit-part-5.txt"]}
        self.assertEqual(len(commits), 2)


if __name__ == "__main__":
    unittest.main()
