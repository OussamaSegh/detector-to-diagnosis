# CR-0041: The agent's tool server, commands and validation

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-28, by the software lead |
| Source | improvement: roadmap 3.0.0, Themes L and P (Chapters 44 and 45, Appendix C) |
| Decision | approved, 2026-11-28, by the coordinator under the software lead's standing delegation (2026-11-23) |
| Commits | 0252cac (merge of the tools), d54eab4 (registers), fa8dfce (ADR numbers) |

## Description

Chapters 44 and 45 of the Third Edition build the project's own agent tooling and put it under
the quality system. This change makes their tools part of the project's development tools:

- `tools/run_records_server.py`: a local tool server that speaks the Model Context Protocol over
  standard input and output, with Python's standard library only, and answers reads of the run
  records, their integrity verdicts and the problem reports (ADR 0042). It is enabled in
  `.mcp.json` as `minidaq-run-records`, and the agent policy allows its tools by name.
- `tools/new_record.py`: drafts a change request or a problem report with the next free number;
  every judgment field is left to a person.
- `.claude/commands/` (`/change-request`, `/problem-report`, `/post-release`): thin wrappers over
  tested tools, started only by a person (ADR 0043), with a policy kind `command` that
  `docs.agent_files` checks.
- The checks of the commands, the eval cases and the templates of Appendix C, and the gate matrix
  of Chapter 45.
- The validation of the agent workflow as a process
  (`docs/regulatory/verification/agent-workflow-validation.md`, ADR 0044), after the FDA's
  computer software assurance guidance and ISO/TR 80002-2:2017.
- The release-check skill, version 3: the unused `Bash(tail *)` permission removed.

## Reason

The book teaches these tools as the project's own; a tool the project uses without a requirement,
a tool-list entry and a test is the gap Chapter 45 asks the reader to find. Without the change the
chapters describe tools that the project does not control.

## Impact analysis

### Requirements

Added, item `tools`, method T: SRS-AI-011, SRS-AI-012 and SRS-AI-013 (the tool server: reads
only, ids from its index; the protocol's handshake and errors; the repository unchanged),
SRS-AI-014 (the record tool), SRS-AI-015 (the commands check), SRS-AI-016 (the eval cases check)
and SRS-AI-017 (the templates of Appendix C). No existing requirement changes. SRS-AI-007 is verified again
with the kind `command`.

### Software items and safety class

Development tools only (class "tools"). No item of the acquisition product or the
reconstruction tool changes, and no class or segregation changes.

### Risk

No hazard of the product changes: the tools do not run in the product. The tool server's failure
(a wrong answer) could hide an affected run from an investigation; it is a T2 tool, its answers
are tested against the records, and a person reads the records the investigation names. The
threat model's review of the AI coding assistant (section 7) is extended: tool results and tool
descriptions are untrusted input, only the project's own reviewed servers are enabled, commands
start only by a person.

### SOUP

None. The server uses Python's standard library; the official MCP SDK is not added (ADR 0042).

### Interfaces and data formats

None of the product. The tool server's protocol is that of MCP revision 2026-07-28, with the
handshake of revisions 2025-06-18 and 2025-11-25; it is a development interface.

### Documents

SRS (seven requirements of the agent tools), tool list (TL-65 to TL-69), ADRs 0042 to 0044, the agent files policy
(kind `command`), `.claude/README.md` (the commands and `.mcp.json`), the release-check skill
version 3, the threat model (section 7 and a change row), the design file (the validation
document as a controlled document and evidence of clause 4.1.6), problem reports MDQ-PR-110 to
MDQ-PR-112.

### Regulatory

No change to the intended use or to a safety-relevant function.

## Verification

`tools.run_records_server`, `tools.new_record`, `tools.agent_commands`,
`tools.agent_eval_cases`, `tools.agent_templates` and `docs.agent_files` in `ctest -L unit`; the
trace matrix; the agent gate on the change.

The tests that verify it include `ReadOnlyTest.test_no_id_outside_the_index_is_read`,
`ProtocolTest.test_an_unsupported_version_in_meta_is_refused` and
`NewRecordTest.test_a_title_used_before_is_refused`.

## Decision

Approved on 2026-11-28 by the coordinator, under the software lead's standing delegation of
2026-11-23 ("I am the customer, you are the planner and builder, you approve and decide"): the
change is to development tools only, adds no SOUP and changes no item of the product.
