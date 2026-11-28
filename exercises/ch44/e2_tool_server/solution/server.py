# SPDX-License-Identifier: MIT
"""Exercise 44.2: the dispatch of a read-only tool server (MCP over JSON-RPC 2.0).

Two kinds of failure: a call the protocol cannot route (an unknown method or tool) is a JSON-RPC
error for the client; a call the tool cannot satisfy (an unknown id) is a result with isError,
for the agent, which reads it and corrects its call."""
import json

PARSE_ERROR, INVALID_REQUEST, NO_METHOD, INVALID_PARAMS = -32700, -32600, -32601, -32602


class ToolError(Exception):
    pass


def list_records(records, args):
    return {"ids": sorted(records)}


def get_record(records, args):
    rid = args["id"]
    if rid not in records:  # a lookup in the data, never a path
        raise ToolError(f"no record {rid!r}; list_records gives the ids")
    return records[rid]


TOOLS = {
    "list_records": ("List the ids of the records.", {}, [], list_records),
    "get_record": ("Read one record by its id.", {"id": {"type": "string"}}, ["id"], get_record),
}


def check(props, required, args):
    if not isinstance(args, dict):
        raise ToolError("arguments must be an object")
    for key, value in args.items():
        if key not in props:
            raise ToolError(f"unknown argument {key!r}")
        if not isinstance(value, str):
            raise ToolError(f"argument {key!r} must be a string")
    for key in required:
        if key not in args:
            raise ToolError(f"argument {key!r} is required")


def response(rid, result=None, code=None, message=None):
    if code is not None:
        return {"jsonrpc": "2.0", "id": rid, "error": {"code": code, "message": message}}
    return {"jsonrpc": "2.0", "id": rid, "result": result}


def handle(msg, records):
    if not isinstance(msg, dict) or msg.get("jsonrpc") != "2.0" or not isinstance(msg.get("method"), str):
        return response(msg.get("id") if isinstance(msg, dict) else None, code=INVALID_REQUEST,
                        message="Invalid Request")
    if "id" not in msg:
        return None  # a notification gets no response
    rid, method, params = msg["id"], msg["method"], msg.get("params") or {}
    if method == "tools/list":
        return response(rid, {"tools": [
            {"name": n, "description": d,
             "inputSchema": {"type": "object", "properties": p, "required": r, "additionalProperties": False}}
            for n, (d, p, r, _) in TOOLS.items()]})
    if method == "tools/call":
        name = params.get("name") if isinstance(params, dict) else None
        if name not in TOOLS:
            return response(rid, code=INVALID_PARAMS, message=f"Unknown tool: {name}")
        _, props, required, fn = TOOLS[name]
        args = params.get("arguments")
        try:
            check(props, required, {} if args is None else args)
            value = fn(records, args or {})
        except ToolError as e:
            return response(rid, {"content": [{"type": "text", "text": str(e)}], "isError": True})
        return response(rid, {"content": [{"type": "text", "text": json.dumps(value, sort_keys=True)}],
                              "structuredContent": value, "isError": False})
    return response(rid, code=NO_METHOD, message=f"Method not found: {method}")


def serve_line(line, records):
    try:
        msg = json.loads(line)
    except ValueError:
        return json.dumps(response(None, code=PARSE_ERROR, message="Parse error"))
    reply = handle(msg, records)
    return None if reply is None else json.dumps(reply)
