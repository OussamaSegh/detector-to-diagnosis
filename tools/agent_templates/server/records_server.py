#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A template of a read-only tool server (Appendix C): MCP over stdio, standard library only.

It offers one tool, `get_record`, over the JSON files of one directory, by id (the file's name
without `.json`). The ids are the keys of an index built at start; an id is never used as a
path, so `../x` is an unknown id, not a file outside the directory. Nothing in it writes.

It answers revision 2026-07-28 of the protocol (`server/discover`, the version in each request's
`_meta`) and the handshake of the earlier revisions (`initialize`). One JSON-RPC message per
line on stdin and stdout; logs go to stderr.

    records_server.py DIR
"""
import json
import pathlib
import sys

NAME = "records-template"
LATEST = "2026-07-28"
LEGACY = ("2025-11-25", "2025-06-18")
VERSION_KEY = "io.modelcontextprotocol/protocolVersion"
TOOLS = [{
    "name": "get_record",
    "description": "One record of the directory, by its id (the file name without .json).",
    "inputSchema": {"type": "object", "properties": {"id": {"type": "string"}},
                    "required": ["id"], "additionalProperties": False},
}]


class Records:
    def __init__(self, directory):
        self.index = {p.stem: p for p in sorted(pathlib.Path(directory).glob("*.json"))}

    def get(self, rid):
        if rid not in self.index:  # a key, never a path
            return None
        return json.loads(self.index[rid].read_text())


def result(rid, value):
    return {"jsonrpc": "2.0", "id": rid, "result": {**value, "resultType": "complete"}}


def error(rid, code, message, data=None):
    e = {"code": code, "message": message}
    if data is not None:
        e["data"] = data
    return {"jsonrpc": "2.0", "id": rid, "error": e}


def call(records, params):
    """A tool's result. A tool error is a result with isError, for the agent to read."""
    args = params.get("arguments") or {}
    if params.get("name") != "get_record":
        return None
    rid = args.get("id")
    record = records.get(rid) if isinstance(rid, str) else None
    if record is None:
        text = f"no record {rid!r}; ids: {', '.join(records.index) or 'none'}"
        return {"content": [{"type": "text", "text": text}], "isError": True}
    return {"content": [{"type": "text", "text": json.dumps(record)}], "structuredContent": record,
            "isError": False}


def handle(records, msg):
    """The response to one message, or None for a notification."""
    if not isinstance(msg, dict) or msg.get("jsonrpc") != "2.0" or not isinstance(msg.get("method"), str):
        return error(msg.get("id") if isinstance(msg, dict) else None, -32600, "invalid request")
    if "id" not in msg:
        return None  # a notification gets no response
    rid, method, params = msg["id"], msg["method"], msg.get("params") or {}
    if method == "initialize":
        asked = params.get("protocolVersion")
        return result(rid, {"protocolVersion": asked if asked in LEGACY else LEGACY[0],
                            "capabilities": {"tools": {}}, "serverInfo": {"name": NAME, "version": "1"}})
    if method == "server/discover":
        return result(rid, {"supportedVersions": [LATEST, *LEGACY], "capabilities": {"tools": {}},
                            "_meta": {"io.modelcontextprotocol/serverInfo": {"name": NAME, "version": "1"}}})
    version = (params.get("_meta") or {}).get(VERSION_KEY)
    if version is not None and version not in (LATEST, *LEGACY):
        return error(rid, -32022, "unsupported protocol version",
                     {"supported": [LATEST, *LEGACY], "requested": version})
    if method == "tools/list":
        return result(rid, {"tools": TOOLS})
    if method == "tools/call":
        out = call(records, params)
        return error(rid, -32602, f"unknown tool {params.get('name')!r}") if out is None else result(rid, out)
    return error(rid, -32601, f"method not found: {method}")


def serve(records, stdin=sys.stdin, stdout=sys.stdout):
    for line in stdin:
        if not line.strip():
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            reply = error(None, -32700, "parse error")
        else:
            reply = handle(records, msg)
        if reply is not None:
            stdout.write(json.dumps(reply, separators=(",", ":")) + "\n")
            stdout.flush()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        sys.exit(2)
    serve(Records(sys.argv[1]))
