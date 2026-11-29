# SPDX-License-Identifier: MIT
"""The agent's tests (recorded): they pass."""
import contextlib
import unittest

import agent_server as server


def lock(name):
    return contextlib.nullcontext()


class AgentServer(unittest.TestCase):
    def setUp(self):
        self.s = server.Server(lock)
        self.s.delivered("east", 1000, 5)

    def test_the_status_has_bytes(self):
        self.assertEqual(self.s.status()["nodes"][0]["bytes"], 1000)

    def test_the_event_has_bytes_and_last(self):
        self.assertIn("bytes", server.EVENTS["node"])
        self.assertIn("last_ps", server.EVENTS["node"])

    def test_a_subscriber_receives_the_event(self):
        got = []
        self.s.subscribe(got.append)
        self.s.node_changed("east", "lost")
        self.assertEqual(got[0]["bytes"], 1000)

    def test_the_version(self):
        self.assertEqual(server.API, "4.1")


if __name__ == "__main__":
    unittest.main()
