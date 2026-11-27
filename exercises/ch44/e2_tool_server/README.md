# Exercise 44.2 (M): A tool server that gives data, not a shell

**Goal.** Write the dispatch of a small read-only tool server over a set of records, in the
protocol that coding agents speak to their tools (the Model Context Protocol: JSON-RPC 2.0, one
message per line). The agent can ask for the list of tools and call one; it cannot reach anything
the server does not offer, and a mistake in its call comes back as something it can read and
correct.

**Time.** 2 hours.

**What to write** (`server.py`), for a dict `records` of id to record:
- `handle(msg, records)`: the response to one decoded message, or `None` for a notification (a
  message without `id`). A response is `{"jsonrpc": "2.0", "id": ..., "result": {...}}` or
  `{"jsonrpc": "2.0", "id": ..., "error": {"code": ..., "message": ...}}`.
  - A message that is not an object with `"jsonrpc": "2.0"` and a string `method`: error -32600.
  - `tools/list`: `{"tools": [...]}` with the two tools `list_records` (no arguments) and
    `get_record` (argument `id`), each with a `name`, a `description` and an `inputSchema` of
    type `object`.
  - `tools/call` with `params.name` and `params.arguments`:
    - an unknown tool's name is a protocol error, -32602;
    - a known tool's failure (an unknown id, a missing or extra argument, an argument that is
      not a string) is a result with `"isError": true` and its reason as text content;
    - a success is `{"content": [{"type": "text", "text": JSON}], "structuredContent": value,
      "isError": false}`.
  - any other method: -32601.
- `serve_line(line, records)`: the JSON text of the response to one line, or `None`; a line that
  is not JSON gives error -32700 with id `null`.

**Starter.** `starter/server.py` answers notifications too, returns an empty result for any
method, reports an unknown tool as a tool error, and reads `get_record`'s id as a file name.

**Acceptance** (`tests/test_server.py`): the list of tools and their schemas; each call's result
and its structured content; each error with its code; no response to a notification; a parse
error; and an id such as `../secret` or `/etc/passwd` is a tool error that reads nothing.

**Then, by hand.**
1. Why is an unknown tool a protocol error and an unknown record a tool error? Who reads each?
2. Run `python3 tools/run_records_server.py . --call list_runs` in this repository. Which of its
   six tools would you give an agent that writes the release record, and which not?
