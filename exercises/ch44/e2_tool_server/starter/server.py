# SPDX-License-Identifier: MIT
"""Exercise 44.2 starter: the dispatch of a read-only tool server."""
import json


def handle(msg, records):
    method = msg.get("method")
    rid = msg.get("id")
    if method == "tools/list":
        return {"jsonrpc": "2.0", "id": rid, "result": {"tools": [{"name": "get_record"}]}}
    if method == "tools/call":
        params = msg.get("params", {})
        if params.get("name") != "get_record":
            return {"jsonrpc": "2.0", "id": rid,
                    "result": {"content": [{"type": "text", "text": "unknown tool"}], "isError": True}}
        # TODO: an id is looked up in records, never opened as a file
        with open(params["arguments"]["id"]) as f:
            text = f.read()
        return {"jsonrpc": "2.0", "id": rid, "result": {"content": [{"type": "text", "text": text}]}}
    return {"jsonrpc": "2.0", "id": rid, "result": {}}  # TODO: errors, notifications


def serve_line(line, records):
    return json.dumps(handle(json.loads(line), records))  # TODO: a parse error
