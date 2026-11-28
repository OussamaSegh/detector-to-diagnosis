# 0048. A read-only tool server, in the standard library, for the run records

Date: 2026-11-28
Status: Accepted

## Context

An agent that investigates a problem report needs the run records, their integrity verdicts and
the runs a report's releases could have touched. With a shell it reads them with any command it
likes, and the same shell can change them. Chapter 44 builds a tool server instead: the agent
asks for a record by id, and the server answers. The Model Context Protocol is how the agent
reaches such a server (CR-0041).

## Options

1. **The official MCP SDK for Python.** Less code, kept up to date with the protocol by its
   maintainers; a new SOUP item with its own dependencies, for about 200 lines of JSON-RPC.
2. **A shell with a list of allowed commands.** No new code; the commands' arguments are paths,
   and a path can name any file.
3. **A server over standard input and output in Python's standard library, read-only by
   construction.** Ids are keys of an index the server builds at start; no write call is in its
   source.

## Decision

Option 3. The server answers `server/discover` (revision 2026-07-28) and the `initialize`
handshake of revisions 2025-06-18 and 2025-11-25, and six read tools. It is enabled in
`.mcp.json` and allowed by its tools' names, not by a wildcard (SRS-AI-011 to SRS-AI-013, TL-65).

## Consequences

### Positive

- No new SOUP item; the server's whole behavior is in one file that its tests cover.
- An id outside the index opens no file, so a crafted id cannot reach another file.

### Negative

- The protocol's revisions are followed by hand; a new revision is a change to the server and its
  tests. Chapter 44 prints the SDK's version for comparison, and does not build with it.
- Every tool result and tool description is input the agent reads: a secret committed into a
  record would reach the agent's provider (threat model, section 7).
