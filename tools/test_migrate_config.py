#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of tools/migrate_config.py and tools/check_interfaces.py (CR-0030, CR-0045), run by
CTest as tools.migrate_config.

tools/testdata/migrate_config/ holds every 2.x acquisition configuration that the repository and
the book showed before 3.0: the shipped configurations, the fuzz corpus, the book's listings and
the configurations that the system tests and tools wrote, a file of schema 2.2 with readout nodes
and comments, one with nodes and no offsets, and a UDP file of schema 2.1. Each must convert into
a document that validates against schema 3.0 and gives the run the same settings: every value of
the old file at its new place, nothing else added but the version and the topology that 2.x
assumed. The repository's own files must be the converted ones, and no 1.x or 2.x configuration
may remain among them. A 1.x file is refused with the way to convert it (the 1.x path was
removed in 3.0).

    python3 tools/test_migrate_config.py
"""
import contextlib
import io
import json
import pathlib
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import check_interfaces  # noqa: E402
import migrate_config as mc  # noqa: E402

FIXTURES = HERE / "testdata/migrate_config"
# Fixture -> the repository file that is its conversion.
CONVERTED = {
    "configs-default.json": "minidaq/configs/default.json",
    "configs-short-run.json": "minidaq/configs/short-run.json",
    "configs-udp-loopback.json": "minidaq/configs/udp-loopback.json",
    "fuzz-default.json": "fuzz/corpus/config/default.json",
    "fuzz-edge.json": "fuzz/corpus/config/edge.json",
    "fuzz-short-run.json": "fuzz/corpus/config/short-run.json",
}
MOVED = {("source", "udp", "address"): ("topology", "nodes", 0, "udp", "address"),
         ("source", "udp", "port"): ("topology", "nodes", 0, "udp", "port")}


def load(path):
    return json.loads(mc.strip_comments(path.read_text())[0])


def leaves(doc, at=()):
    """{path: value} of every value that is not an object or a list of objects."""
    if isinstance(doc, dict) and doc:
        out = {}
        for k, v in doc.items():
            out.update(leaves(v, at + (k,)))
        return out
    if isinstance(doc, list) and doc and all(isinstance(v, dict) for v in doc):
        out = {}
        for i, v in enumerate(doc):
            out.update(leaves(v, at + (i,)))
        return out
    return {at: doc}


def node_of_block(doc):
    """[the index of the node that reads block b] of a 3.0 document's topology."""
    owner = [None] * mc.BLOCKS
    for i, node in enumerate(doc["topology"]["nodes"]):
        for item in node["blocks"]:
            first, last = item if isinstance(item, list) else (item, item)
            for b in range(first, last + 1):
                owner[b] = i
    return owner


class Conversion(unittest.TestCase):
    def fixtures(self):
        found = sorted(FIXTURES.glob("*.json"))
        self.assertGreaterEqual(len(found), 12)
        return found

    def test_every_2x_configuration_converts_into_a_valid_3_0_document(self):
        # REQ: SRS-CFG-015
        for path in self.fixtures():
            with self.subTest(path.name):
                old = load(path)
                self.assertTrue(old["schema_version"].startswith("2."))
                new, changes = mc.migrate(old)
                self.assertEqual(mc.validate(new), [])
                self.assertEqual(new["schema_version"], "3.0")
                self.assertIsNone(node_of_block(new).count(None) or None, "every block is read")
                self.assertTrue(changes)

    def test_the_converted_document_keeps_every_setting(self):
        # REQ: SRS-CFG-015
        for path in self.fixtures():
            with self.subTest(path.name):
                old = load(path)
                new, _ = mc.migrate(old)
                expected = {MOVED.get(p, p): v for p, v in leaves(old).items()
                            if p != ("schema_version",) and p[:2] != ("source", "nodes")}
                got = leaves(new)
                self.assertEqual(got.pop(("schema_version",)), "3.0")
                topology = {p: got.pop(p) for p in list(got) if p[0] == "topology" and p not in expected}
                self.assertEqual(got, expected)
                # The topology: one node per 2.2 node, the blocks 2.2 gave them, their offsets.
                nodes = old["source"].get("nodes", {"count": 1})
                count = nodes.get("count", 1)
                offsets = nodes.get("clock_offsets_ps", [0] * count)
                self.assertEqual(len(new["topology"]["nodes"]), count)
                self.assertEqual(node_of_block(new), [b * count // mc.BLOCKS for b in range(mc.BLOCKS)])
                for i, node in enumerate(new["topology"]["nodes"]):
                    self.assertEqual(node["name"], f"node-{i}")
                    self.assertEqual(node.get("clock_offset_ps", 0), offsets[i])
                self.assertTrue(all(p[0] == "topology" for p in topology))

    def test_the_repository_holds_the_converted_files(self):
        for fixture, target in CONVERTED.items():
            with self.subTest(target):
                new, _ = mc.migrate(load(FIXTURES / fixture))
                self.assertEqual(load(ROOT / target), new)

    def test_no_older_configuration_is_left_in_the_repository(self):
        tracked = subprocess.run(["git", "-C", str(ROOT), "ls-files", "*.json"], capture_output=True,
                                 text=True, check=False).stdout.split()
        if not tracked:
            self.skipTest("not a git checkout")
        for name in tracked:
            if name.startswith("tools/testdata/migrate_config/"):
                continue
            try:
                doc = load(ROOT / name)
            except (json.JSONDecodeError, UnicodeDecodeError, FileNotFoundError):
                continue
            if mc.is_acquisition_config(doc) and isinstance(doc["schema_version"], str) \
                    and doc["schema_version"].split(".")[0] in ("1", "2"):
                self.fail(f"{name} is a {doc['schema_version']} acquisition configuration")

    def test_what_is_not_a_2x_acquisition_configuration_is_refused(self):
        # REQ: SRS-CFG-015
        for doc, why in (
                ({"schema_version": "3.0", "source": {"type": "udp"}}, "not 2.x"),
                ({"schema_version": "1.4", "source": {}}, "1.x"),
                ({"schema_version": "1.1", "backend": "simulated", "boards": [{}]}, "hardware description"),
                ({"schema_version": "1.0", "crystals": 288, "coefficients": []}, "calibration table"),
                ({"source": {}}, "no schema_version"),
                ({"schema_version": "2", "source": {}}, "MAJOR.MINOR"),
                ({"schema_version": "2.0", "source": 3}, "not an object"),
                ({"schema_version": "2.2", "source": {"type": "synthetic", "nodes": {"count": 9}}}, "count"),
                ({"schema_version": "2.0", "source": {"type": "udp"}, "topology": {}}, "mixes")):
            with self.subTest(why), self.assertRaises(mc.MigrationError) as e:
                mc.migrate(doc)
            if why == "1.x":
                self.assertIn("MiniDAQ 2.x", str(e.exception), "the 1.x path is removed; the message says where it is")
            if why == "mixes":
                self.assertIn("mixes 2.x and 3.0", str(e.exception))

    def test_the_validator_sees_what_the_reader_refuses(self):
        good, _ = mc.migrate({"schema_version": "2.0", "source": {"type": "synthetic"}})
        self.assertEqual(mc.validate(good), [])
        for change, path in (
                (lambda d: d.pop("source"), "/source: is required"),
                (lambda d: d.pop("topology"), "/topology: is required"),
                (lambda d: d["source"].pop("type"), "/source/type: is required"),
                (lambda d: d["source"].update(nodes={"count": 2}), "/source/nodes: unknown key"),
                (lambda d: d["source"].update(udp={"port": 1}), "/source/udp/port: unknown key"),
                (lambda d: d["source"].update(rate_hz=0), "/source/rate_hz: below"),
                (lambda d: d["topology"]["nodes"][0].update(name="node-0\n"), "/topology/nodes/0/name: does not match"),
                (lambda d: d["topology"]["nodes"][0].update(blocks=[[0, 72]]), "/topology/nodes/0/blocks/0: matches none"),
                (lambda d: d["topology"].update(nodes=[]), "/topology/nodes: has 0 items"),
                (lambda d: d.update(sorter={"window_ps": 1.5}), "/sorter/window_ps: must be an integer"),
                (lambda d: d.update(sorter={"window_ps": True}), "/sorter/window_ps: must be an integer"),
                (lambda d: d.update(schema_version="3"), "/schema_version: does not match")):
            doc = json.loads(json.dumps(good))
            change(doc)
            with self.subTest(path):
                self.assertTrue(any(e.startswith(path) for e in mc.validate(doc)), mc.validate(doc))

    def test_the_paths_a_server_would_refuse_are_named_for_a_data_root(self):
        # CR-0048: --data-root names what the server would refuse; it changes nothing.
        with tempfile.TemporaryDirectory() as d:
            root = pathlib.Path(d) / "root"
            root.mkdir()
            doc = {"output": {"directory": "/elsewhere/runs"}, "calibration": {"file": "../cal.json"},
                   "rt_profile_file": "profiles/rt.conf"}
            found = mc.outside_root(doc, root)
            self.assertEqual(len(found), 2, found)
            self.assertTrue(found[0].startswith("/output/directory: '/elsewhere/runs' is outside"))
            self.assertIn("'..'", found[1])
            self.assertEqual(mc.outside_root({"output": {"directory": str(root / "runs")}}, root), [])

    def test_comments_are_removed_but_not_inside_strings(self):
        text, found = mc.strip_comments('// a\n{"a": "x//y", /* b */ "c": "/*z*/"}\n')
        self.assertTrue(found)
        self.assertEqual(json.loads(text), {"a": "x//y", "c": "/*z*/"})
        self.assertEqual(mc.strip_comments('{"a": "q\\"//"}')[0], '{"a": "q\\"//"}')


class CommandLine(unittest.TestCase):
    def run_tool(self, *args):
        err = io.StringIO()
        out = io.StringIO()
        with contextlib.redirect_stderr(err), contextlib.redirect_stdout(out):
            code = mc.main([str(a) for a in args])
        return code, out.getvalue(), err.getvalue()

    def test_convert_write_and_check(self):
        with tempfile.TemporaryDirectory() as tmp:
            old = pathlib.Path(tmp) / "old.json"
            old.write_text((FIXTURES / "commented.json").read_text())
            self.assertEqual(self.run_tool(old, "--check")[0], 1, "a 2.x file does not validate as 3.0")
            code, out, err = self.run_tool(old)
            self.assertEqual(code, 0, err)
            self.assertEqual(json.loads(out)["sorter"]["window_ps"], 3000)
            self.assertEqual(len(json.loads(out)["topology"]["nodes"]), 3)
            self.assertIn("comments removed", err)
            self.assertIn("/source/nodes -> /topology/nodes", err)
            new = pathlib.Path(tmp) / "new.json"
            self.assertEqual(self.run_tool(old, "-o", new)[0], 0)
            self.assertEqual(self.run_tool(new, "--check")[0], 0)
            self.assertEqual(self.run_tool(new)[0], 1, "a 3.0 file is not converted again")
            self.assertEqual(self.run_tool(old, "--in-place")[0], 0)
            self.assertEqual(json.loads(old.read_text()), json.loads(new.read_text()))

    def test_not_json_is_an_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad = pathlib.Path(tmp) / "bad.json"
            bad.write_text("{")
            self.assertEqual(self.run_tool(bad)[0], 2)


class Interfaces(unittest.TestCase):
    def problems(self, name, text):
        return check_interfaces.problems_in(pathlib.PurePath(name), text)

    def test_the_book_and_the_exercises_show_only_the_current_interfaces(self):
        err = io.StringIO()
        with contextlib.redirect_stdout(err):
            code = check_interfaces.main(["check_interfaces.py", str(ROOT)])
        self.assertEqual(code, 0, err.getvalue())

    def test_old_requests_and_configurations_are_found(self):
        page = "\n".join([
            "Text with {\"api\": \"2.0\"} outside a block is prose.", "```text",
            '-> {"api": "2.5", "id": 1, "cmd": "status"}',
            '-> {"id": 2, "cmd": "status"}',
            '-> {"api": "4.0", "id": 3, "cmd": "configure", "config": {"schema_version": "1.4",',
            '   "source": {"type": "udp"}}}',
            '-> {"api": "4.0", "id": 4, "cmd": "configure", "config": {"schema_version": "3.0",',
            '   "source": {"type": "udp"}}}', "```", "```json",
            '{"schema_version": "1.1", "backend": "simulated", "boards": [{}]}', "```",
            "```{.text .old-interface}", '-> {"api": "2.0", "cmd": "status"}', "```"])
        self.assertEqual([line for line, _ in self.problems("p.md", page)], [3, 4, 5])
        found = dict(self.problems("p.md", page))
        self.assertIn("API 2.x", found[3])
        self.assertIn('without "api"', found[4])
        self.assertIn("schema 1.x", found[5])
        self.assertEqual(self.problems("t.py", 'cfg = {"schema_version": "1.3", "source": {}}')[0][0], 1)
        self.assertIn("schema 2.x", self.problems("t.py", 'cfg = {"schema_version": "2.2", "source": {}}')[0][1])
        self.assertEqual(self.problems("t.py", 'cfg = {"schema_version": "3.0", "source": {}}'), [])


if __name__ == "__main__":
    unittest.main()
