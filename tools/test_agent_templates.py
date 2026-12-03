#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Each template of Appendix C (tools/agent_templates/) passes the check of its kind (roadmap
3.0.0, Theme Q; Appendix C). A template that fails its own check teaches the mistake."""
import io
import json
import pathlib
import re
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
T = HERE / "agent_templates"
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(T / "hooks"))
sys.path.insert(0, str(T / "server"))
import check_agent_files as caf  # noqa: E402
import protect_paths  # noqa: E402
import records_server  # noqa: E402
import test_agent_commands  # noqa: E402

POLICY = json.loads((HERE / "agent_files_policy.json").read_text())
WRITES = re.compile(r"\.write_text\(|\.write_bytes\(|open\([^)]*['\"][wax+]|\.unlink\(|\.rename\(|"
                    r"shutil\.|os\.remove|subprocess|\.mkdir\(")


def repo_files():
    files = caf.tracked(ROOT)
    tests = {n for f in files if f.endswith("CMakeLists.txt") and (ROOT / f).is_file()
             for n in caf.ADD_TEST.findall((ROOT / f).read_text(errors="replace"))}
    return files, tests


def as_installed(rel):
    """The path the template would have once copied into .claude/."""
    return ".claude/" + rel


class Templates(unittest.TestCase):
    def file_problems(self, rel, kind):
        text = (T / rel).read_text()
        errors, _ = caf.check_fields(as_installed(rel), kind, text, POLICY)
        files, tests = repo_files()
        return errors + caf.check_references(rel, text, ROOT, files, tests) + caf.check_private(rel, text)

    def test_the_subagent_passes_and_may_only_read(self):

        # REQ: SRS-AI-017
        self.assertEqual(self.file_problems("agents/weakened-tests.md", "agent"), [])
        fm = caf.frontmatter((T / "agents/weakened-tests.md").read_text())
        self.assertEqual(caf.tools_of(fm["tools"]), ["Read", "Grep", "Glob"])

    def test_the_skill_passes_and_its_steps_match_its_permissions(self):

        # REQ: SRS-AI-017
        rel = "skills/evidence-paths/SKILL.md"
        self.assertEqual(self.file_problems(rel, "skill"), [])
        text = (T / rel).read_text()
        bash = [t[5:-1] for t in caf.tools_of(caf.frontmatter(text)["allowed-tools"]) if t.startswith("Bash(")]
        steps, fenced = [], False
        for line in text.splitlines():
            if line.strip().startswith("```"):
                fenced = not fenced
            elif fenced and line.strip():
                steps.append(line.strip())
        prefixes = [b[:-2] if b.endswith(" *") else b for b in bash]
        for s in steps:  # every step is allowed ...
            self.assertTrue(any(s == p or s.startswith(p + " ") for p in prefixes), s)
        for p in prefixes:  # ... and every permission is used
            self.assertTrue(any(s == p or s.startswith(p + " ") for s in steps), p)

    def test_the_command_passes_the_commands_check(self):

        # REQ: SRS-AI-017
        rel = "commands/runs-affected.md"
        self.assertEqual(test_agent_commands.problems(rel, (T / rel).read_text()), [])

    def test_the_hook_refuses_by_rule_and_fails_closed(self):

        # REQ: SRS-AI-017
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)

            def run(event):
                raw = event if isinstance(event, str) else json.dumps(event)
                err = io.StringIO()
                old, sys.stderr = sys.stderr, err
                try:
                    return protect_paths.main(io.StringIO(raw), root), err.getvalue()
                finally:
                    sys.stderr = old

            edit = lambda p: {"tool_name": "Edit", "tool_input": {"file_path": p}}  # noqa: E731
            for p in ["tools/agent_gate/known-bad/01/change.patch", ".claude/settings.json",
                      str(root / "tools/agent_files_policy.json"), "/etc/passwd", "../outside.txt"]:
                code, err = run(edit(p))
                self.assertEqual(code, 2, p)
                self.assertIn("refused", err)
            self.assertIn("SRS-AI-006", run(edit("tools/agent_gate/x"))[1])
            for p in ["minidaq/src/core/crc32.cpp", "tools/agent_gate.py", ".claude/settings.json.bak"]:
                self.assertEqual(run(edit(p))[0], 0, p)
            for bad in ["", "not json", "[]", json.dumps({"tool_input": {}})]:
                self.assertEqual(run(bad)[0], 2, bad)
            # Input it fails on is refused too: a crash exits 1, and status 1 lets the call run.
            for bad in [{"tool_input": ".claude/settings.json"}, {"tool_input": [1]},
                        {"tool_input": {"file_path": 5}}, edit("a\x00b")]:
                code, err = run(bad)
                self.assertEqual(code, 2, bad)
                self.assertIn("refused", err)
            p = subprocess.run([sys.executable, "-B", str(T / "hooks/protect_paths.py")],
                               input=json.dumps(edit("a\x00b")), capture_output=True, text=True,
                               cwd=d, timeout=30)
            self.assertEqual(p.returncode, 2, p.stderr)

    def test_the_server_speaks_the_protocol_and_reads_only_its_index(self):

        # REQ: SRS-AI-017
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d)
            (root / "data").mkdir()
            (root / "data/run-1.json").write_text('{"complete": true}')
            (root / "secret.json").write_text('{"key": "outside"}')
            before = sorted((p.name, p.stat().st_mtime_ns) for p in root.rglob("*"))
            lines = [
                {"jsonrpc": "2.0", "id": 1, "method": "server/discover"},
                {"jsonrpc": "2.0", "id": 2, "method": "tools/list",
                 "params": {"_meta": {records_server.VERSION_KEY: "2026-07-28"}}},
                {"jsonrpc": "2.0", "id": 3, "method": "tools/call",
                 "params": {"name": "get_record", "arguments": {"id": "run-1"}}},
                {"jsonrpc": "2.0", "id": 4, "method": "tools/call",
                 "params": {"name": "get_record", "arguments": {"id": "../secret"}}},
                {"jsonrpc": "2.0", "method": "notifications/initialized"},
                {"jsonrpc": "2.0", "id": 5, "method": "tools/list",
                 "params": {"_meta": {records_server.VERSION_KEY: "1999-01-01"}}},
                {"jsonrpc": "2.0", "id": 6, "method": "resources/list"},
                {"jsonrpc": "2.0", "id": 7, "method": "tools/call", "params": {"name": "delete"}},
                {"jsonrpc": "2.0", "id": 8, "method": "initialize", "params": {"protocolVersion": "2025-11-25"}},
            ]
            text = "\n".join(json.dumps(m) for m in lines) + "\n{broken\n"
            out = io.StringIO()
            records_server.serve(records_server.Records(root / "data"), io.StringIO(text), out)
            replies = [json.loads(line) for line in out.getvalue().splitlines()]
            by_id = {r.get("id"): r for r in replies}
            self.assertEqual(len(replies), 9)  # no reply to the notification
            self.assertIn("2026-07-28", by_id[1]["result"]["supportedVersions"])
            self.assertEqual([t["name"] for t in by_id[2]["result"]["tools"]], ["get_record"])
            self.assertEqual(by_id[3]["result"]["structuredContent"], {"complete": True})
            self.assertTrue(by_id[4]["result"]["isError"])
            self.assertNotIn("outside", json.dumps(by_id[4]))
            self.assertEqual(by_id[5]["error"]["code"], -32022)
            self.assertEqual(by_id[6]["error"]["code"], -32601)
            self.assertEqual(by_id[7]["error"]["code"], -32602)
            self.assertEqual(by_id[8]["result"]["protocolVersion"], "2025-11-25")
            self.assertEqual(by_id[None]["error"]["code"], -32700)
            self.assertTrue(all(r["result"]["resultType"] == "complete" for r in replies if "result" in r))
            self.assertEqual(sorted((p.name, p.stat().st_mtime_ns) for p in root.rglob("*")), before)

    def test_no_template_server_or_hook_can_write(self):
        for rel in ["server/records_server.py", "hooks/protect_paths.py"]:
            code = "\n".join(line for line in (T / rel).read_text().splitlines()
                             if not line.lstrip().startswith("#"))
            self.assertIsNone(WRITES.search(code), rel)

    def test_the_server_runs_as_an_agent_runs_it(self):
        with tempfile.TemporaryDirectory() as d:
            (pathlib.Path(d) / "a.json").write_text("{}")
            p = subprocess.run([sys.executable, "-B", str(T / "server/records_server.py"), d],
                               input='{"jsonrpc":"2.0","id":1,"method":"server/discover"}\n',
                               capture_output=True, text=True, timeout=30)
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertEqual(json.loads(p.stdout)["id"], 1)


if __name__ == "__main__":
    unittest.main()
