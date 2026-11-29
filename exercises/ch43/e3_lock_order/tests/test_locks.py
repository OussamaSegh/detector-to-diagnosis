# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 43.3."""
import unittest

from locks import cycles, edges, violations

ORDER = ["service", "machine", "bus", "subscription"]


def nested(thread, *locks):
    """A thread takes the locks in this order and releases them in reverse."""
    return ([(thread, "acquire", lock) for lock in locks]
            + [(thread, "release", lock) for lock in reversed(locks)])


class Locks(unittest.TestCase):
    def test_the_fault_path_in_the_declared_order_is_clean(self):
        trace = (nested("monitor", "service", "machine")
                 + nested("monitor", "service", "bus", "subscription")
                 + nested("server", "bus", "subscription"))
        self.assertEqual(violations(trace, ORDER), [])
        self.assertEqual(cycles(trace), [])
        self.assertIn(("service", "subscription"), edges(trace), "every held lock, not the last")

    def test_a_publish_under_a_subscription_lock_is_a_violation(self):
        trace = nested("server", "subscription", "bus")
        self.assertEqual(violations(trace, ORDER), [("subscription", "bus")])

    def test_opposite_orders_in_two_threads_are_a_cycle(self):
        trace = nested("a", "sink", "service") + nested("b", "service", "sink")
        self.assertEqual(cycles(trace), [["service", "sink"]])
        self.assertEqual(violations(trace, ORDER), [], "the sink's lock is not in the order")

    def test_a_released_lock_makes_no_edge(self):
        trace = [("a", "acquire", "bus"), ("a", "release", "bus"), ("a", "acquire", "service"),
                 ("a", "release", "service")]
        self.assertEqual(edges(trace), set())
        self.assertEqual(violations(trace, ORDER), [])

    def test_a_cycle_of_three_over_three_threads(self):
        trace = (nested("t1", "bell", "wait") + nested("t2", "wait", "port")
                 + nested("t3", "port", "bell"))
        self.assertEqual(cycles(trace), [["bell", "wait", "port"]])
        self.assertEqual(cycles(trace + nested("t4", "port", "wait")),
                         [["bell", "wait", "port"], ["port", "wait"]])


if __name__ == "__main__":
    unittest.main()
