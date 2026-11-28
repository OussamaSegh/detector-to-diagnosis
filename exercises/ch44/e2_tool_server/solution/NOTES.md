# Exercise 44.2: notes

The starter fails all seven tests: it answers notifications and unknown methods with a
result, routes an unknown tool to the agent instead of refusing the call, has no error codes,
and opens whatever id it is given as a file, which is the whole reason a tool server exists not
to do.

Design choices:

- A table of tools, each with its description, schema and function. `tools/list` is generated
  from the same table that `tools/call` dispatches on, so the two cannot disagree.
- An id is a key of the data, never a path. A read-only server that opens a file named by its
  caller is a file reader with extra steps; the first `../` makes it a shell's `cat`.
- The arguments are checked against the schema's few rules before the tool runs, and a failure
  is a tool error the agent reads, with what it should have sent.
- To the questions: an unknown method or tool means the client and the server disagree about
  the protocol or the server's offer, which a program must handle; an unknown record is the
  agent's mistake in a well-formed call, which the agent can correct from the message. For the
  release record, `list_runs`, `run_integrity` and `list_problem_reports` give what the record
  states; `get_run` with a pointer is useful but returns whole configurations, so it is given
  when the record needs it, not by default.
