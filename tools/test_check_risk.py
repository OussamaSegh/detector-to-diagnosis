#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of the classification rules of tools/check_risk.py (CR-0050), run by CTest as
tools.check_risk.

A risk file of one hazard and an item list of two items: the class follows the severity after
the controls outside the software; a lower severity needs external controls that name no
software risk control; a hazard that is serious after them fails unless every item it names is
class C; and the items a hazard names contribute to its preliminary hazard.
"""
import copy
import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import check_risk as cr  # noqa: E402

CRITERIA = {
    "severity": {"S1": "", "S2": "", "S3": "", "S4": ""},
    "severity_class": {"S1": "none", "S2": "non-serious", "S3": "serious", "S4": "death"},
}
HAZARD = {"id": "H-01", "preliminary": "HZ-1", "items": ["merger"], "severity": "S3",
          "severity_external": "S2", "external_controls": "Image review by a trained reader and the daily QC."}
ITEMS = {
    "hazards": [{"id": "HZ-1", "severity": "non-serious"}],
    "items": [
        {"id": "merger", "shipped": True, "class": "B", "hazards": ["HZ-1"]},
        {"id": "sim", "shipped": False, "class": None, "hazards": ["HZ-1"]},
    ],
}


def run(hazard=None, items=None):
    doc = {"criteria": CRITERIA, "hazards": [hazard or HAZARD]}
    return cr.check_classification(doc, items or ITEMS)


def changed(**fields):
    h = copy.deepcopy(HAZARD)
    h.update(fields)
    return h


class Classification(unittest.TestCase):
    def test_a_hazard_lowered_by_named_external_controls_passes_at_class_b(self):
        self.assertEqual(run(), [])

    def test_a_hazard_serious_after_external_controls_needs_class_c(self):
        errors = run(changed(severity_external="S3"))
        self.assertTrue(any("needs class C" in e and "merger is class B" in e for e in errors), errors)

    def test_the_same_hazard_passes_when_its_item_is_class_c(self):
        items = copy.deepcopy(ITEMS)
        items["items"][0]["class"] = "C"
        self.assertEqual(run(changed(severity_external="S3"), items), [])

    def test_a_lower_severity_without_external_controls_fails(self):
        errors = run(changed(external_controls=""))
        self.assertTrue(any("external_controls say which" in e for e in errors), errors)

    def test_external_controls_that_name_a_software_risk_control_fail(self):
        errors = run(changed(external_controls="The reader, and RC-59 stops the run."))
        self.assertTrue(any("RC-59" in e and "does not count" in e for e in errors), errors)

    def test_a_severity_after_external_controls_worse_than_before_fails(self):
        errors = run(changed(severity="S2", severity_external="S3"))
        self.assertTrue(any("worse than its severity" in e for e in errors), errors)

    def test_an_item_that_does_not_carry_the_preliminary_hazard_fails(self):
        errors = run(changed(preliminary="HZ-5"))
        self.assertTrue(any("does not contribute to HZ-5" in e for e in errors), errors)

    def test_a_hazard_that_names_no_item_while_an_item_carries_its_preliminary_fails(self):
        errors = run(changed(items=[]))
        self.assertTrue(any("names no item, but merger" in e for e in errors), errors)

    def test_an_item_that_is_not_shipped_is_not_classified(self):
        errors = run(changed(items=["sim"]))
        self.assertTrue(any("sim is not shipped" in e for e in errors), errors)

    def test_the_preliminary_severity_follows_the_severity_after_external_controls(self):
        doc = {"criteria": CRITERIA, "hazards": [HAZARD]}
        self.assertEqual(cr.check_items(doc, ITEMS), [])
        items = copy.deepcopy(ITEMS)
        items["hazards"][0]["severity"] = "serious"
        self.assertTrue(any("revisit the classification" in e for e in cr.check_items(doc, items)))


if __name__ == "__main__":
    unittest.main()
