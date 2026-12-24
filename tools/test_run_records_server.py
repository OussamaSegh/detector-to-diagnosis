#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of tools/run_records_server.py, the read-only tool server over the run records
(roadmap 3.0.0, Theme P; Chapter 44). The server runs as a subprocess, as an agent runs it,
and is spoken to in JSON-RPC lines."""
import hashlib
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
SERVER = HERE / "run_records_server.py"
sys.path.insert(0, str(HERE))
import run_records_server as rrs  # noqa: E402

META = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
        "io.modelcontextprotocol/clientCapabilities": {}}


def status(**over):
    s = {"detector_counters": {"packets_lost": 0, "rejected_bad_magic": 0, "datagrams": 10},
         "stages": [{"name": "decode", "dropped": 0, "filtered": 0}, {"name": "sort", "dropped": 0}],
         "late_singles": 0, "sorter_counters": {"out_of_order": 0}, "timing": {"alarm_intervals": 0},
         "sink_counters": {"invalid": 0, "energies_clamped": 0, "blocks_dropped": 0},
         "integrity": {"complete": True, "losses": []}, "fault": None,
         "run": {"started_utc": "2026-01-01T00:00:00.000Z"}, "config": {"description": "qc"}}
    s.update(over)
    return s


def make_repo(d):
    root = pathlib.Path(d)
    def put(rel, doc):
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(json.dumps(doc))
    put("measurements/release-1.0.0/e2e/qc.run.json", {"run_name": "a", "run": status()})
    lossy = status(detector_counters={"packets_lost": 3})
    put("measurements/release-1.1.0/e2e/qc.run.json", {"run_name": "b", "run": lossy})
    put("measurements/ch33/e2e/qc.run.json", {"run_name": "c", "run": status()})
    put("measurements/release-1.2.0/e2e/crashed.run.json", {"run_name": "d", "run": None})
    put("docs/regulatory/problem-reports.json", {"reports": [
        {"id": "MDQ-PR-001", "title": "one", "status": "closed", "item": "sorter",
         "affects": ["1.0.0", "1.1.0"], "evaluation": {"safety_relevant": True}},
        {"id": "MDQ-PR-002", "title": "two", "status": "open", "item": "sink", "affects": ["9.9.9"]}]})
    (root / "secret.txt").write_text("not a run record")
    return root


def tree_digest(root):
    h = hashlib.sha256()
    for p in sorted(pathlib.Path(root).rglob("*")):
        st = p.lstat()
        h.update(f"{p.relative_to(root)} {st.st_size} {st.st_mtime_ns}\n".encode())
        if p.is_file():
            h.update(p.read_bytes())
    return h.hexdigest()


class Session:
    """The server as a subprocess, spoken to one request at a time."""

    def __init__(self, root):
        self.p = subprocess.Popen([sys.executable, "-B", str(SERVER), str(root)], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.next_id = 0

    def raw(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()
        return json.loads(self.p.stdout.readline())

    def request(self, method, params=None, meta=True):
        self.next_id += 1
        params = dict(params or {})
        if meta:
            params["_meta"] = META
        return self.raw(json.dumps({"jsonrpc": "2.0", "id": self.next_id, "method": method, "params": params}))

    def call(self, name, **args):
        return self.request("tools/call", {"name": name, "arguments": args})["result"]

    def close(self):
        self.p.stdin.close()
        rest = self.p.stdout.read()
        self.p.wait(timeout=10)
        self.p.stdout.close()
        self.p.stderr.close()
        return rest


class ProtocolTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = make_repo(self.tmp.name)
        self.s = Session(self.root)

    def tearDown(self):
        self.s.close()
        self.tmp.cleanup()

    def test_discover_names_the_versions_and_the_tools_capability(self):

        # REQ: SRS-AI-012
        r = self.s.request("server/discover")["result"]
        self.assertEqual(r["resultType"], "complete")
        self.assertEqual(r["supportedVersions"][0], "2026-07-28")
        self.assertIn("tools", r["capabilities"])
        self.assertEqual(r["_meta"]["io.modelcontextprotocol/serverInfo"]["name"], "minidaq-run-records")

    def test_what_a_client_may_cache_says_for_how_long_and_for_whom(self):

        # REQ: SRS-AI-012
        # Both fields are required by revision 2026-07-28 (MDQ-PR-143).
        for method in ("server/discover", "tools/list"):
            r = self.s.request(method)["result"]
            self.assertEqual((r["ttlMs"], r["cacheScope"]), (0, "private"), method)

    def test_the_legacy_handshake_answers_with_the_asked_version(self):

        # REQ: SRS-AI-012
        r = self.s.request("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                          "clientInfo": {"name": "t", "version": "0"}}, meta=False)
        self.assertEqual(r["result"]["protocolVersion"], "2025-06-18")
        self.assertEqual(r["result"]["serverInfo"]["name"], "minidaq-run-records")
        # The notification that follows gets no answer: the next line answers the next request.
        self.s.p.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n")
        self.assertEqual(self.s.request("tools/list", meta=False)["id"], self.s.next_id)

    def test_an_unknown_legacy_version_gets_the_server_s_own(self):
        r = self.s.request("initialize", {"protocolVersion": "1900-01-01"}, meta=False)
        self.assertEqual(r["result"]["protocolVersion"], "2025-11-25")

    def test_an_unsupported_version_in_meta_is_refused(self):

        # REQ: SRS-AI-012
        self.s.next_id += 1
        r = self.s.raw(json.dumps({"jsonrpc": "2.0", "id": 7, "method": "tools/list", "params": {
            "_meta": {"io.modelcontextprotocol/protocolVersion": "1900-01-01"}}}))
        self.assertEqual(r["error"]["code"], -32022)
        self.assertEqual(r["error"]["data"]["requested"], "1900-01-01")

    def test_tools_list_names_six_tools_each_with_an_object_schema(self):
        tools = self.s.request("tools/list")["result"]["tools"]
        self.assertEqual([t["name"] for t in tools], ["list_runs", "get_run", "run_integrity",
                                                       "list_problem_reports", "get_problem_report",
                                                       "runs_affected_by"])
        for t in tools:
            self.assertEqual(t["inputSchema"]["type"], "object")
            self.assertFalse(t["inputSchema"]["additionalProperties"])
            self.assertTrue(t["description"])

    def test_malformed_lines_and_unknown_methods_are_json_rpc_errors(self):

        # REQ: SRS-AI-012
        self.assertEqual(self.s.raw("{not json")["error"]["code"], -32700)
        self.assertEqual(self.s.raw(json.dumps({"id": 1, "method": "tools/list"}))["error"]["code"], -32600)
        self.assertEqual(self.s.raw("[]")["error"]["code"], -32600)
        self.assertEqual(self.s.request("resources/list")["error"]["code"], -32601)
        self.assertEqual(self.s.request("tools/call", {"name": "write_file", "arguments": {}})["error"]["code"], -32602)

    def test_list_runs_gives_each_run_its_release_and_verdict(self):

        # REQ: SRS-AI-011
        r = self.s.call("list_runs")
        self.assertFalse(r["isError"])
        runs = {x["id"]: x for x in r["structuredContent"]["runs"]}
        self.assertEqual(len(runs), 4)
        self.assertEqual(runs["measurements/release-1.0.0/e2e/qc.run.json"]["release"], "1.0.0")
        self.assertIsNone(runs["measurements/ch33/e2e/qc.run.json"]["release"])
        self.assertEqual(json.loads(r["content"][0]["text"]), r["structuredContent"])
        only = self.s.call("list_runs", release="1.1.0")["structuredContent"]
        self.assertEqual([x["run_name"] for x in only["runs"]], ["b"])

    def test_get_run_reads_a_pointer(self):
        r = self.s.call("get_run", id="measurements/release-1.1.0/e2e/qc.run.json",
                        pointer="/run/detector_counters/packets_lost")
        self.assertEqual(r["structuredContent"]["value"], 3)
        bad = self.s.call("get_run", id="measurements/release-1.1.0/e2e/qc.run.json", pointer="/nothing")
        self.assertTrue(bad["isError"])

    def test_integrity_is_recomputed_and_a_disagreement_shown(self):
        r = self.s.call("run_integrity", id="measurements/release-1.1.0/e2e/qc.run.json")["structuredContent"]
        self.assertTrue(r["recorded"]["complete"])  # the record says complete ...
        self.assertFalse(r["recomputed"]["complete"])  # ... its own counters say otherwise
        self.assertEqual(r["recomputed"]["losses"], [{"counter": "/detector_counters/packets_lost", "count": 3}])
        self.assertFalse(r["agree"])
        ok = self.s.call("run_integrity", id="measurements/release-1.0.0/e2e/qc.run.json")["structuredContent"]
        self.assertTrue(ok["agree"])
        crashed = self.s.call("run_integrity", id="measurements/release-1.2.0/e2e/crashed.run.json")
        self.assertTrue(crashed["isError"])

    def test_problem_reports_are_filtered_and_read(self):

        # REQ: SRS-AI-011
        r = self.s.call("list_problem_reports", status="open")["structuredContent"]
        self.assertEqual([x["id"] for x in r["reports"]], ["MDQ-PR-002"])
        r = self.s.call("list_problem_reports", release="1.1.0")["structuredContent"]
        self.assertEqual([x["id"] for x in r["reports"]], ["MDQ-PR-001"])
        self.assertTrue(r["reports"][0]["safety_relevant"])
        self.assertEqual(self.s.call("get_problem_report", id="MDQ-PR-002")["structuredContent"]["item"], "sink")
        self.assertTrue(self.s.call("get_problem_report", id="MDQ-PR-999")["isError"])
        self.assertTrue(self.s.call("get_problem_report", id="MDQ-PR-1; rm")["isError"])

    def test_runs_affected_by_a_report(self):

        # REQ: SRS-AI-011
        r = self.s.call("runs_affected_by", id="MDQ-PR-001")["structuredContent"]
        self.assertEqual(sorted(x["run_name"] for x in r["runs"]), ["a", "b"])
        self.assertEqual(r["release_unknown"], ["measurements/ch33/e2e/qc.run.json"])
        self.assertEqual(self.s.call("runs_affected_by", id="MDQ-PR-002")["structuredContent"]["count"], 0)

    def test_arguments_are_checked(self):
        self.assertTrue(self.s.call("list_runs", path="/etc")["isError"])
        self.assertTrue(self.s.call("get_run")["isError"])
        r = self.s.request("tools/call", {"name": "get_run", "arguments": {"id": 5}})["result"]
        self.assertTrue(r["isError"])

    def test_stdout_holds_only_messages_and_the_server_ends_with_its_input(self):

        # REQ: SRS-AI-012
        self.s.request("tools/list")
        self.assertEqual(self.s.close(), "")
        self.assertEqual(self.s.p.returncode, 0)
        self.s = Session(self.root)


class ReadOnlyTest(unittest.TestCase):
    """The server refuses any write: no file it can be asked for is outside its index, and a
    session leaves the tree as it found it."""

    def test_no_id_outside_the_index_is_read(self):

        # REQ: SRS-AI-011
        with tempfile.TemporaryDirectory() as d:
            root = make_repo(d)
            s = Session(root)
            try:
                for bad in ["secret.txt", "../secret.txt", str(root / "secret.txt"),
                            "measurements/../secret.txt", "/etc/passwd",
                            "measurements/release-1.0.0/e2e/../../../docs/regulatory/problem-reports.json"]:
                    r = s.call("get_run", id=bad)
                    self.assertTrue(r["isError"], bad)
                    self.assertNotIn("not a run record", r["content"][0]["text"])
            finally:
                s.close()

    def test_a_session_changes_nothing(self):

        # REQ: SRS-AI-013
        with tempfile.TemporaryDirectory() as d:
            root = make_repo(d)
            before = tree_digest(root)
            s = Session(root)
            try:
                s.request("server/discover")
                for name, _ in rrs.TOOLS.items():
                    s.call(name)
                    s.call(name, id="measurements/release-1.0.0/e2e/qc.run.json")
                    s.call(name, id="MDQ-PR-001")
                s.request("tools/call", {"name": "write_file", "arguments": {"path": "x", "text": "y"}})
                s.request("resources/write")
            finally:
                s.close()
            self.assertEqual(tree_digest(root), before)

    def test_the_source_has_no_write_command_or_network_call(self):

        # REQ: SRS-AI-013
        src = SERVER.read_text()
        for pattern in [r"open\([^)]*['\"][wax+]", r"\.write_(?:text|bytes)\(", r"\bunlink\(", r"\bos\.remove",
                        r"\bshutil\b", r"\bsubprocess\b", r"\bsocket\b", r"\burllib\b", r"\bos\.system",
                        r"\bexec\(", r"\beval\("]:
            self.assertIsNone(re.search(pattern, src), pattern)


class RepositoryTest(unittest.TestCase):
    """On this repository's own records."""

    def setUp(self):
        if not (ROOT / ".git").exists() and not rrs.Records(ROOT).runs:
            # The companion zip has no history and leaves the release evidence out (roadmap
            # 3.0.0); the tool's own cases above still run on the records they make. In a clone
            # the records must be there.
            self.skipTest("not a clone and no run records: the records are in the repository")

    def test_every_recorded_verdict_agrees_with_its_counters(self):
        records = rrs.Records(ROOT)
        self.assertGreater(len(records.runs), 0)
        for run in records.runs:
            r = rrs.call_tool(records, "run_integrity", {"id": run})
            self.assertFalse(r["isError"], run)
            self.assertTrue(r["structuredContent"]["agree"], run)

    def test_the_question_of_chapter_44(self):
        records = rrs.Records(ROOT)
        r = rrs.call_tool(records, "runs_affected_by", {"id": "MDQ-PR-064"})["structuredContent"]
        releases = {x["release"] for x in r["runs"]}
        self.assertTrue(releases <= set(r["affects"]))
        self.assertIn("1.0.0", releases)

    def test_the_command_line_call(self):
        p = subprocess.run([sys.executable, "-B", str(SERVER), str(ROOT), "--call", "get_problem_report",
                            '{"id": "MDQ-PR-064"}'], capture_output=True, text=True,
                           env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"})
        self.assertEqual(p.returncode, 0, p.stderr)
        self.assertEqual(json.loads(p.stdout)["id"], "MDQ-PR-064")


if __name__ == "__main__":
    unittest.main()
