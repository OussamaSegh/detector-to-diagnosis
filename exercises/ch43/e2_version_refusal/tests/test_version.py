# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 43.2."""
import unittest

from version import negotiate


class Version(unittest.TestCase):
    def test_four_and_its_minor_versions_are_served(self):
        for api in ["4.0", "4.1", "4.12"]:
            self.assertIsNone(negotiate({"api": api, "id": 1, "cmd": "status"}), api)

    def test_every_other_form_is_refused_with_the_migration_note(self):
        for api in ["3.1", "3.0", "40.0", "4", "4.0 ", " 4.0", "4.01", "4.0.1", "4.x", "",
                    4.0, 4, None, ["4.0"]]:
            r = negotiate({"api": api, "id": 7, "cmd": "status"})
            self.assertIsNotNone(r, repr(api))
            self.assertEqual(r["ok"], False)
            self.assertEqual(r["id"], 7, "the client can match the refusal to its request")
            self.assertEqual(r["error"]["code"], "unsupported_api")
            self.assertIn("4.0", r["error"]["message"])
            self.assertIn("docs/migration-3.0.md", r["error"]["message"])

    def test_a_request_without_api_or_id(self):
        r = negotiate({"cmd": "status"})
        self.assertEqual((r["id"], r["error"]["code"]), (None, "unsupported_api"))


if __name__ == "__main__":
    unittest.main()
