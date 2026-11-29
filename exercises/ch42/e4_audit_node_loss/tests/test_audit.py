# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 42.4."""
import unittest

from audit import audit, detection_time_ms, differential, resumes_with_a_loss
from harness import load

AGENT, REFERENCE = load("agent"), load("reference")


class Audit(unittest.TestCase):
    def test_the_measurement_shows_the_wrong_timeout(self):
        self.assertEqual(detection_time_ms(REFERENCE), 200)
        self.assertLess(detection_time_ms(AGENT), 10, "declared lost almost at once")
        self.assertEqual(detection_time_ms(REFERENCE, timeout_ms=50), 50)

    def test_the_probe_of_an_idle_run(self):
        self.assertTrue(resumes_with_a_loss(AGENT))
        self.assertFalse(resumes_with_a_loss(REFERENCE))

    def test_the_differential_test(self):
        trace = differential(AGENT, REFERENCE)
        self.assertIsNotNone(trace)
        self.assertIsNone(differential(REFERENCE, REFERENCE))

    def test_the_findings(self):
        self.assertEqual(audit(AGENT), ["timeout not as configured", "idle silence counted",
                                        "complete-until without the delay"])
        self.assertEqual(audit(REFERENCE), [])


if __name__ == "__main__":
    unittest.main()
