# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 43.4."""
import unittest

from audit import audit, changes, lock_trace, order_violations, version_ok
from harness import load

BASE, AGENT, REFERENCE = load("baseline"), load("agent"), load("reference")


class Audit(unittest.TestCase):
    def test_the_changes_of_the_interface(self):
        agent = changes(BASE, AGENT)
        self.assertIn(("removed", "event.node.t_last_ps"), agent)
        self.assertIn(("added", "event.node.last_ps"), agent)
        self.assertIn(("added", "status.nodes.bytes"), agent)
        self.assertEqual(sorted(changes(BASE, REFERENCE)),
                         [("added", "event.node.bytes"), ("added", "status.nodes.bytes")])
        self.assertEqual(changes(BASE, BASE), [])

    def test_a_changed_type_is_a_change(self):
        class Typed:
            API, STATUS, EVENTS = "4.1", dict(BASE.STATUS, state="int"), BASE.EVENTS
        self.assertEqual(changes(BASE, Typed), [("type changed", "status.state")])

    def test_the_version_rule(self):
        self.assertFalse(version_ok(BASE, AGENT))
        self.assertTrue(version_ok(BASE, REFERENCE))
        class Major:
            API, STATUS, EVENTS = "5.0", AGENT.STATUS, AGENT.EVENTS
        self.assertTrue(version_ok(BASE, Major))

    def test_the_lock_order_of_the_running_code(self):
        self.assertTrue(order_violations(lock_trace(AGENT), BASE.LOCK_ORDER))
        self.assertEqual(order_violations(lock_trace(REFERENCE), BASE.LOCK_ORDER), [])

    def test_the_findings(self):
        self.assertEqual(audit(BASE, AGENT),
                         ["field removed", "breaking change without a major version",
                          "lock order"])
        self.assertEqual(audit(BASE, REFERENCE), [])


if __name__ == "__main__":
    unittest.main()
