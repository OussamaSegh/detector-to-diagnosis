#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A read-only tool server over MiniDAQ's run records and problem reports (roadmap 3.0.0,
Theme P; Chapter 44).

An agent that may only read the records can still answer "which runs did MDQ-PR-064 affect?"
if it is given the data, not a shell. This server speaks the Model Context Protocol (MCP):
JSON-RPC 2.0, one message per line on standard input and output, written with the standard
library only (roadmap 3.0.0, section 8, answer 4). It offers six tools, each of which reads:

  list_runs              the run records (*.run.json) under measurements/, with their release
  get_run                one run record, or the part of it a JSON pointer names
  run_integrity          a run's integrity verdict as recorded, and as recomputed from its counters
  list_problem_reports   the problem reports, filtered by status, item or affected release
  get_problem_report     one problem report
  runs_affected_by       the runs recorded by a release that a problem report affects

It writes nothing. It never opens a file for writing, runs no command and has no network
access; it reads only files inside ROOT that its index holds, and it refuses a run's id that is
not in the index (a path that leaves ROOT, an absolute path, a file that is not a run record).
A method or tool it does not know is a JSON-RPC error, so a client cannot reach anything else.

The protocol versions it speaks are 2026-07-28, which has no handshake and carries the version
in each request's _meta, and 2025-11-25 and 2025-06-18, which start with `initialize`.

    run_records_server.py ROOT            serve on standard input and output
    run_records_server.py ROOT --call TOOL [JSON]
                                          call one tool and print its result (for a person)

A project registers it for an agent in `.mcp.json` at the repository's root, as Chapter 44
shows. Exit status 0 at the end of the input; 2 on a usage error.
"""
import json
import pathlib
import re
import sys

NAME = "minidaq-run-records"
VERSION = "1"
LATEST = "2026-07-28"
LEGACY = ("2025-11-25", "2025-06-18")
# 2026-07-28 requires both on server/discover and tools/list: how long a client may keep the
# answer, and who may share it. 0 and private: ask again, and share it with nobody.
CACHE = {"ttlMs": 0, "cacheScope": "private"}
META_VERSION = "io.modelcontextprotocol/protocolVersion"
REPORTS = pathlib.Path("docs/regulatory/problem-reports.json")
RECORDS = pathlib.Path("measurements")
RELEASE_DIR = re.compile(r"release-(\d+\.\d+\.\d+)")
PR_ID = re.compile(r"MDQ-PR-\d{3}")

# JSON-RPC 2.0 error codes; -32022 is MCP's UnsupportedProtocolVersionError (2026-07-28).
PARSE_ERROR, INVALID_REQUEST, NO_METHOD, INVALID_PARAMS = -32700, -32600, -32601, -32602
UNSUPPORTED_VERSION = -32022


class ToolError(Exception):
    """A tool's own failure: reported to the agent as a result with isError, not as a protocol
    error, so that the agent can read it and correct its call."""


# [snippet:integrity]
def losses(status):
    """The loss counters of a run's final status that are not an integer 0, as
    [(JSON pointer, value)]: the same counters as minidaq/src/control/run_integrity.cpp reads,
    recomputed here so that a record whose recorded verdict disagrees with its own counters is
    seen (an independent reading, Chapter 35)."""
    out = []

    def add(pointer, value):
        if not (isinstance(value, int) and not isinstance(value, bool) and value == 0):
            out.append((pointer, value))

    det = status.get("detector_counters")
    if isinstance(det, dict):
        for name, value in det.items():
            if name in ("packets_lost", "sequence_resyncs", "socket_drops") or name.startswith("rejected_"):
                add(f"/detector_counters/{name}", value)
    stages = status.get("stages")
    if isinstance(stages, list):
        for i, stage in enumerate(stages):
            if isinstance(stage, dict):
                add(f"/stages/{i}/dropped", stage.get("dropped", 0))
                if stage.get("name") == "decode":
                    add(f"/stages/{i}/filtered", stage.get("filtered", 0))
    add("/late_singles", status.get("late_singles", 0))
    if isinstance(status.get("sorter_counters"), dict):
        add("/sorter_counters/out_of_order", status["sorter_counters"].get("out_of_order", 0))
    if isinstance(status.get("timing"), dict):
        add("/timing/alarm_intervals", status["timing"].get("alarm_intervals", 0))
    if isinstance(status.get("sink_counters"), dict):
        for name in ("invalid", "energies_clamped", "blocks_dropped"):
            add(f"/sink_counters/{name}", status["sink_counters"].get(name, 0))
    return out
# [/snippet:integrity]


def pointer_get(doc, pointer):
    """The value at an RFC 6901 JSON pointer, or ToolError."""
    if pointer == "":
        return doc
    if not pointer.startswith("/"):
        raise ToolError(f"a JSON pointer starts with '/': {pointer!r}")
    node = doc
    for raw in pointer[1:].split("/"):
        key = raw.replace("~1", "/").replace("~0", "~")
        if isinstance(node, dict) and key in node:
            node = node[key]
        elif isinstance(node, list) and re.fullmatch(r"0|[1-9]\d*", key) and int(key) < len(node):
            node = node[int(key)]
        else:
            raise ToolError(f"nothing at {pointer} in this record")
    return node


class Records:
    """The read-only data the tools serve. The index of run records is built once, from the
    files under ROOT/measurements; a run is named by its path relative to ROOT."""

    def __init__(self, root):
        self.root = pathlib.Path(root).resolve()
        base = self.root / RECORDS
        self.runs = sorted(p.relative_to(self.root).as_posix()
                           for p in base.rglob("*.run.json") if p.is_file()) if base.is_dir() else []

    # [snippet:read]
    def read_json(self, rel):
        """A JSON file inside the root, opened for reading only."""
        path = (self.root / rel).resolve()
        if not path.is_relative_to(self.root):
            raise ToolError(f"{rel} is outside the repository")
        with open(path, "r", encoding="utf-8") as f:
            return json.load(f)

    def run(self, run_id):
        """The record of a run in the index; any other id is refused, so the tool cannot be
        used to read another file."""
        if not isinstance(run_id, str) or run_id not in self.runs:
            raise ToolError(f"no run record {run_id!r}; list_runs gives the ids")
        return self.read_json(run_id)
    # [/snippet:read]

    def reports(self):
        try:
            return self.read_json(REPORTS)["reports"]
        except FileNotFoundError:
            raise ToolError(f"{REPORTS.as_posix()} does not exist") from None

    @staticmethod
    def release_of(run_id):
        m = RELEASE_DIR.search(run_id)
        return m.group(1) if m else None


def summary(records, run_id):
    doc = records.run(run_id)
    status = doc.get("run") if isinstance(doc.get("run"), dict) else {}
    integrity = status.get("integrity") if isinstance(status.get("integrity"), dict) else {}
    return {
        "id": run_id,
        "release": Records.release_of(run_id),
        "run_name": doc.get("run_name"),
        "started_utc": (status.get("run") or {}).get("started_utc") if isinstance(status.get("run"), dict) else None,
        "description": (status.get("config") or {}).get("description") if isinstance(status.get("config"), dict) else None,
        "complete": integrity.get("complete"),
        "losses": len(integrity.get("losses") or []),
        "fault": status.get("fault"),
    }


# The tools. Each is (description, input schema, function(records, arguments) -> result).
def t_list_runs(records, args):
    release = args.get("release")
    rows = [summary(records, r) for r in records.runs
            if release is None or Records.release_of(r) == release]
    return {"runs": rows, "count": len(rows)}


def t_get_run(records, args):
    doc = records.run(args.get("id"))
    return {"id": args["id"], "pointer": args.get("pointer", ""),
            "value": pointer_get(doc, args.get("pointer", ""))}


def t_run_integrity(records, args):
    doc = records.run(args.get("id"))
    status = doc.get("run") if isinstance(doc.get("run"), dict) else None
    if status is None:
        raise ToolError(f"{args['id']} holds no final status ('run'): the run did not end normally")
    recorded = status.get("integrity") if isinstance(status.get("integrity"), dict) else {}
    found = losses(status)
    rec_complete = recorded.get("complete")
    return {
        "id": args["id"],
        "recorded": {"complete": rec_complete, "losses": recorded.get("losses", [])},
        "recomputed": {"complete": not found,
                       "losses": [{"counter": p, "count": v} for p, v in found]},
        "agree": rec_complete is (not found),
    }


def t_list_problem_reports(records, args):
    rows = []
    for r in records.reports():
        if args.get("status") and r.get("status") != args["status"]:
            continue
        if args.get("item") and r.get("item") != args["item"]:
            continue
        if args.get("release") and args["release"] not in (r.get("affects") or []):
            continue
        rows.append({k: r.get(k) for k in ("id", "title", "status", "item", "affects")}
                    | {"safety_relevant": (r.get("evaluation") or {}).get("safety_relevant")})
    return {"reports": rows, "count": len(rows)}


def report(records, pr_id):
    if not isinstance(pr_id, str) or not PR_ID.fullmatch(pr_id):
        raise ToolError(f"a problem report's id is MDQ-PR-NNN, not {pr_id!r}")
    found = next((r for r in records.reports() if r.get("id") == pr_id), None)
    if found is None:
        raise ToolError(f"no problem report {pr_id}")
    return found


def t_get_problem_report(records, args):
    return report(records, args.get("id"))


# [snippet:affected]
def t_runs_affected_by(records, args):
    """The runs recorded by a release that the report lists in 'affects'. A run's release is
    the release-X.Y.Z folder it is stored in; a run outside one is listed apart, since nothing
    in the record says which release made it."""
    r = report(records, args.get("id"))
    affects = set(r.get("affects") or [])
    runs = [summary(records, x) for x in records.runs if Records.release_of(x) in affects]
    unknown = [x for x in records.runs if Records.release_of(x) is None]
    return {"id": r["id"], "title": r.get("title"), "affects": sorted(affects),
            "runs": runs, "count": len(runs), "release_unknown": unknown}
# [/snippet:affected]


STRING = {"type": "string"}
RUN_ID = {"type": "string", "description": "a run's id from list_runs: its path in the repository"}
TOOLS = {
    "list_runs": ("List the run records kept under measurements/, with each run's release, "
                  "start, completeness and number of losses.",
                  {"type": "object", "properties": {"release": {"type": "string", "description": "only runs of this release, X.Y.Z"}},
                   "additionalProperties": False}, t_list_runs),
    "get_run": ("Read one run record, or the part of it that a JSON pointer names (such as "
                "/run/detector_counters).",
                {"type": "object", "properties": {"id": RUN_ID, "pointer": STRING},
                 "required": ["id"], "additionalProperties": False}, t_get_run),
    "run_integrity": ("A run's integrity verdict as recorded, and as recomputed from its loss "
                      "counters; 'agree' is false when the two differ.",
                      {"type": "object", "properties": {"id": RUN_ID}, "required": ["id"],
                       "additionalProperties": False}, t_run_integrity),
    "list_problem_reports": ("List the problem reports, optionally only those with a status, an "
                             "item or an affected release.",
                             {"type": "object", "properties": {"status": STRING, "item": STRING, "release": STRING},
                              "additionalProperties": False}, t_list_problem_reports),
    "get_problem_report": ("Read one problem report, MDQ-PR-NNN, with its evaluation, decision, "
                           "resolution and root cause.",
                           {"type": "object", "properties": {"id": STRING}, "required": ["id"],
                            "additionalProperties": False}, t_get_problem_report),
    "runs_affected_by": ("The runs recorded by the releases a problem report affects; runs whose "
                         "release is not known are listed apart.",
                         {"type": "object", "properties": {"id": STRING}, "required": ["id"],
                          "additionalProperties": False}, t_runs_affected_by),
}


def check_arguments(schema, args):
    """The few JSON Schema rules the tools' schemas use: an object, known properties of type
    string, the required ones present."""
    if not isinstance(args, dict):
        raise ToolError("arguments must be an object")
    props = schema.get("properties", {})
    for key, value in args.items():
        if key not in props:
            raise ToolError(f"unknown argument {key!r}; this tool takes {', '.join(props) or 'none'}")
        if not isinstance(value, str):
            raise ToolError(f"argument {key!r} must be a string")
    for key in schema.get("required", []):
        if key not in args:
            raise ToolError(f"argument {key!r} is required")


def call_tool(records, name, args):
    """The MCP result of a tool call; an unknown tool is a protocol error (ValueError)."""
    if name not in TOOLS:
        raise ValueError(f"Unknown tool: {name}")
    _, schema, fn = TOOLS[name]
    try:
        check_arguments(schema, args if args is not None else {})
        value = fn(records, args or {})
    except ToolError as e:
        return {"content": [{"type": "text", "text": str(e)}], "isError": True}
    return {"content": [{"type": "text", "text": json.dumps(value, indent=1, sort_keys=True)}],
            "structuredContent": value, "isError": False}


def server_info():
    return {"name": NAME, "version": VERSION}


INSTRUCTIONS = ("Read-only access to MiniDAQ's run records and problem reports. Ids of runs "
                "come from list_runs; ids of problem reports are MDQ-PR-NNN.")


# [snippet:dispatch]
def handle(records, msg, session):
    """The response to one JSON-RPC message, or None for a notification."""
    if not isinstance(msg, dict) or msg.get("jsonrpc") != "2.0" or not isinstance(msg.get("method"), str):
        return error(msg.get("id") if isinstance(msg, dict) else None, INVALID_REQUEST, "Invalid Request")
    method, params, rid = msg["method"], msg.get("params") or {}, msg.get("id")
    if "id" not in msg:  # a notification: notifications/initialized, notifications/cancelled
        return None
    if not isinstance(params, dict):
        return error(rid, INVALID_PARAMS, "params must be an object")
    if method == "initialize":  # the handshake of 2025-11-25 and earlier
        asked = params.get("protocolVersion")
        session["version"] = asked if asked in LEGACY else LEGACY[0]
        return result(rid, {"protocolVersion": session["version"], "capabilities": {"tools": {}},
                            "serverInfo": server_info(), "instructions": INSTRUCTIONS})
    meta = params.get("_meta") if isinstance(params.get("_meta"), dict) else {}
    asked = meta.get(META_VERSION)
    if asked is not None and asked != LATEST:  # 2026-07-28: the version is in every request
        return error(rid, UNSUPPORTED_VERSION, "Unsupported protocol version",
                     {"supported": [LATEST, *LEGACY], "requested": asked})
    if method == "server/discover":
        return result(rid, {**CACHE, "supportedVersions": [LATEST, *LEGACY], "capabilities": {"tools": {}},
                            "_meta": {"io.modelcontextprotocol/serverInfo": server_info()},
                            "instructions": INSTRUCTIONS})
    if method == "tools/list":
        return result(rid, {**CACHE, "tools": [{"name": n, "description": d, "inputSchema": s}
                                      for n, (d, s, _) in TOOLS.items()]})
    if method == "tools/call":
        try:
            return result(rid, call_tool(records, params.get("name"), params.get("arguments")))
        except ValueError as e:
            return error(rid, INVALID_PARAMS, str(e))
    return error(rid, NO_METHOD, f"Method not found: {method}")
# [/snippet:dispatch]


def result(rid, value):
    return {"jsonrpc": "2.0", "id": rid, "result": {"resultType": "complete", **value}}


def error(rid, code, message, data=None):
    err = {"code": code, "message": message}
    if data is not None:
        err["data"] = data
    return {"jsonrpc": "2.0", "id": rid, "error": err}


def serve(records, inp, out):
    """Reads one message per line until the end of the input; writes only MCP messages to out
    (logging goes to standard error)."""
    session = {}
    for line in inp:
        if not line.strip():
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            reply = error(None, PARSE_ERROR, "Parse error")
        else:
            reply = handle(records, msg, session) if not isinstance(msg, list) else \
                error(None, INVALID_REQUEST, "batches are not supported")
        if reply is not None:
            out.write(json.dumps(reply, separators=(",", ":")) + "\n")
            out.flush()


def main(argv):
    if len(argv) < 2 or argv[1].startswith("-"):
        print(__doc__.split("\n\n")[-2], file=sys.stderr)
        return 2
    records = Records(argv[1])
    if "--call" in argv:
        i = argv.index("--call")
        if i + 1 >= len(argv):
            print("--call needs a tool's name", file=sys.stderr)
            return 2
        try:
            args = json.loads(argv[i + 2]) if i + 2 < len(argv) else {}
            res = call_tool(records, argv[i + 1], args)
        except ValueError as e:
            print(e, file=sys.stderr)
            return 2
        print(res["content"][0]["text"])
        return 1 if res["isError"] else 0
    print(f"{NAME}: {len(records.runs)} run records under {RECORDS}", file=sys.stderr)
    serve(records, sys.stdin, sys.stdout)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
