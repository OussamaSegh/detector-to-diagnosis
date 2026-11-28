# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 44.2."""
import json
import os
import tempfile
import unittest

from server import handle, serve_line

RECORDS = {"run-1": {"complete": True, "losses": 0}, "run-2": {"complete": False, "losses": 3}}


def req(method, params=None, rid=1):
    m = {"jsonrpc": "2.0", "id": rid, "method": method}
    if params is not None:
        m["params"] = params
    return m


def call(name, arguments=None):
    return handle(req("tools/call", {"name": name, "arguments": arguments or {}}), RECORDS)


class Server(unittest.TestCase):
    def test_tools_are_listed_with_their_schemas(self):
        r = handle(req("tools/list"), RECORDS)
        self.assertEqual(r["id"], 1)
        tools = {t["name"]: t for t in r["result"]["tools"]}
        self.assertEqual(set(tools), {"list_records", "get_record"})
        for t in tools.values():
            self.assertTrue(t["description"])
            self.assertEqual(t["inputSchema"]["type"], "object")
        self.assertIn("id", tools["get_record"]["inputSchema"]["properties"])

    def test_calls_return_text_and_structured_content(self):
        r = call("list_records")["result"]
        self.assertFalse(r["isError"])
        self.assertEqual(r["structuredContent"], {"ids": ["run-1", "run-2"]})
        self.assertEqual(json.loads(r["content"][0]["text"]), r["structuredContent"])
        r = call("get_record", {"id": "run-2"})["result"]
        self.assertEqual(r["structuredContent"]["losses"], 3)
        self.assertEqual(r["content"][0]["type"], "text")

    def test_a_tool_s_failure_is_a_result_the_agent_reads(self):
        for args in [{"id": "run-9"}, {}, {"id": "run-1", "extra": "x"}, {"id": 1}]:
            r = call("get_record", args)
            self.assertNotIn("error", r, args)
            self.assertTrue(r["result"]["isError"], args)
            self.assertTrue(r["result"]["content"][0]["text"], args)

    def test_no_id_is_read_as_a_file(self):
        with tempfile.TemporaryDirectory() as d:
            secret = os.path.join(d, "secret")
            with open(secret, "w") as f:
                f.write("do not read")
            for rid in [secret, "../secret", "/etc/passwd"]:
                r = call("get_record", {"id": rid})["result"]
                self.assertTrue(r["isError"])
                self.assertNotIn("do not read", r["content"][0]["text"])

    def test_protocol_errors_have_their_codes(self):
        self.assertEqual(call("write_record", {"id": "x"})["error"]["code"], -32602)
        self.assertEqual(handle(req("resources/list"), RECORDS)["error"]["code"], -32601)
        self.assertEqual(handle({"id": 3, "method": "tools/list"}, RECORDS)["error"]["code"], -32600)
        self.assertEqual(handle({"jsonrpc": "2.0", "id": 4, "method": 7}, RECORDS)["error"]["code"], -32600)

    def test_a_notification_gets_no_response(self):
        self.assertIsNone(handle({"jsonrpc": "2.0", "method": "notifications/initialized"}, RECORDS))
        self.assertIsNone(serve_line('{"jsonrpc": "2.0", "method": "notifications/cancelled"}', RECORDS))

    def test_a_line_that_is_not_json_is_a_parse_error(self):
        r = json.loads(serve_line("{not json", RECORDS))
        self.assertEqual(r["error"]["code"], -32700)
        self.assertIsNone(r["id"])
        ok = json.loads(serve_line(json.dumps(req("tools/list", rid=8)), RECORDS))
        self.assertEqual(ok["id"], 8)


if __name__ == "__main__":
    unittest.main()
