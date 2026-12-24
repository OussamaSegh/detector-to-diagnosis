# Agent patterns and templates {#app-agent-patterns}

Chapters 44 and 45 built MiniDAQ's agent tooling and its workflow. This appendix is the catalog to
come back to: each pattern with when to use it, its fewest permissions, its test and its document
control. Then comes a template of each kind of file that passes its kind's check. The
formats are Claude Code's, verified in November 2026. They change, and the principles outlast them.

## How to read a pattern

Every pattern answers four questions:

- **when** to use it (the simplest tool that does the job is usually a script);
- **least privilege**: the tools or permissions it needs, and nothing it might find useful;
- how to **test** that it does its job and can fail;
- its **document control**: register, owner, and what a change needs.

Three rules hold for all of them. An agent file is an instruction that is followed, so a stale
sentence is a defect. A permission is used the first time it is useful, so it is granted for a step,
not a role. And a control the quality system relies on is a program or a person, never an
instruction to the agent.

## The patterns

### Context file

**What.** The instructions an agent reads at the start of every session (`CLAUDE.md`): what the
repository is, how to build and test, the rules a change follows, what not to commit.

**When.** Always, and short: the project's rules and pointers to the plans, which win.

**Least privilege.** None: it grants nothing. It must not contain secrets, personal data or a
path of the machine it was written on.

**Test.** Every path, command and test it names exists (`docs.agent_files`). No check finds an
out-of-date rule: review it with every change to the plans it repeats.

**Control.** A controlled document: a version, a history row, an owner; the register lists it.

### Settings and permissions

**What.** `.claude/settings.json`: which tools and commands are allowed, asked for or denied, the
default mode, and the hooks that run.

**When.** Always. Allow the commands the work needs, deny the dangerous ones, ask for the rest.

**Least privilege.** No bare `Bash`, no network tools, no install, no push, no edit outside the
repository. Deny reading `.env` files. MiniDAQ's policy is `tools/agent_files_policy.json`.

**Test.** The policy's forbidden and required rules (`docs.agent_files`); the gate reports any
change to the settings for a person.

**Control.** A controlled document; a change that widens a permission changes the process.

### Guard hook

**What.** A program run before a tool call that can refuse it (`PreToolUse`), by rule: a forced
push, a write outside the repository, an edit of a protected file.

**When.** For a rule that the permissions' patterns cannot express, or that must hold whatever the
agent decides.

**Least privilege.** It reads its input and decides; it changes nothing.

**Test.** Every refused form, by the command's words, not its substrings; the allowed look-alikes;
unreadable input refused (Exercise 44.1). Exit status 2 or a JSON `"permissionDecision": "deny"` on
standard output blocks a call; by default any other status lets it run. So the hook must fail closed: it
catches its own failures and refuses (Chapter 44).

**Control.** Listed in the settings and the policy; a change to it is a change to a check the
gate runs, reported for a person.

### Formatting hook

**What.** A program run after an edit (`PostToolUse`) that brings the file into the form the
project's checks accept, such as `tools/hooks/agent_edit.py`.

**When.** When a mechanical rule would otherwise cost a review round.

**Least privilege.** It edits only the file the agent just edited, only the lines it touched,
and never blocks.

**Test.** An edited file is formatted, an untouched line keeps its style, other files are left alone
(`tools.agent_hooks`).

**Control.** As the guard hook.

### Reviewing subagent

**What.** A separate agent with its own instructions, context and tools, whose one job is to read a
change and report findings, such as `trace-review` or the template `weakened-tests` below.

**When.** For a review that needs reading and judgment, repeated on every change, where a fixed
script would miss the variations.

**Least privilege.** `Read, Grep, Glob`. A reviewer that can edit fixes what it should report, and
reports on a change nobody reviewed.

**Test.** An eval of recorded changes with known findings, run again for each model version
(`.claude/evals/`).

**Control.** A version and an owner in its frontmatter and the register; `docs.agent_files`.

### Skill

**What.** A written procedure the agent loads when it applies, or a person starts by name, such as
`release-checks`.

**When.** For a procedure the team already trusts, every step of which a person could run.

**Least privilege.** `allowed-tools` exactly the commands its steps name: none unused, none
missing (Exercise 44.3). A step that changes a record leaves the decision to a person.

**Test.** Its steps against its permissions; an eval of the cases where it should stop.

**Control.** As the subagent.

### Command

**What.** A prompt a person starts by name, with arguments, such as `/problem-report`.

**When.** For a recurring request whose work a tested tool does; the command says how to call it and
what to leave to a person.

**Least privilege.** Read-only tools and `Bash(python3 tools/NAME.py *)` for tested tools;
`disable-model-invocation: true` when it writes a record, so that only a person starts it.

**Test.** `tools.agent_commands`: its fields, version and tools, each wrapped tool tested by CTest,
every path it names present.

**Control.** As the subagent: the policy kind `command` of `tools/agent_files_policy.json`.

### Tool server

**What.** A program that offers tools to the agent over a protocol, MCP, such as
`tools/run_records_server.py`.

**When.** When the agent needs data a query over records answers, without a shell.

**Least privilege.** Read-only by construction: ids are keys of an index built at start, never
paths; nothing in it writes. Allowed in the settings by tool name (`mcp__SERVER__TOOL`), not by
server. `.mcp.json` runs only the servers the policy lists, exactly as it lists them.

**Test.** The protocol (discovery, listing, calls, the two kinds of error, no reply to a
notification), the refusal of an id outside the index, and no write, in the tree or the source.

**Control.** A tool in the tool list; its entry in `.mcp.json` is an agent file.

### Eval

**What.** Recorded cases with known findings for a subagent or a skill, scored by a program
(`tools/agent_evals/score.py`) and read by a person.

**When.** For every agent file whose output a person relies on, again for each new model.

**Least privilege.** The eval runs the file with its own permissions, on fixtures, never on the
live repository.

**Test.** The cases are checked too (`tools.agent_eval_cases`): fixtures present, an expectation a
correct report meets. A new eval's first failures are often its own.

**Control.** Cases and scores are kept as evidence, per version.

### Gate

**What.** The project's own checks on a change, run before a person reviews it, with one verdict
(`tools/agent_gate.py`, Chapter 45).

**When.** For every change, whoever wrote it.

**Least privilege.** It reads the change and runs the project's tools, with the checks of its own
version, so a change cannot weaken the gate that judges it.

**Test.** A known-bad library, each bad change failing its check and the good one passing, and the
matrix of every check on every change (Exercise 45.3).

**Control.** A tool in the tool list; a change to it or to a check it runs is reported for a
person.

### Provenance

**What.** Trailers git parses on every assisted commit: the assistant, what the change implements,
its tests, the gate's verdict since a commit (Exercise 45.1).

**When.** Always.

**Test.** The commit policy check on every pushed range (`tools/check_commits.py`).

**Control.** The commit policy is a controlled document.

## Templates

The templates live in `tools/agent_templates/`, laid out as `.claude/` without the dot, so no agent
loads them until a person copies one. `tools/test_agent_templates.py` (`tools.agent_templates`)
checks each with its kind's check, so a template that drifts from the policy fails the unit tests.

### A reviewing subagent

It reports weakened tests and never edits:

```{.text include="tools/agent_templates/agents/weakened-tests.md"}
```

Its check: the fields, the name equal to the file's, the version equal to the last history row,
`tools` within `Read, Grep, Glob`, every named path present, nothing private.

### A skill

Its steps are commands a person could run:

```{.text include="tools/agent_templates/skills/evidence-paths/SKILL.md"}
```

Its check: as the subagent, and every fenced step allowed by a `Bash(...)` rule, every rule used by
a step. The step that would change evidence is left to a person.

### A command

A person starts it, and it leaves the judgment to them:

```{.text include="tools/agent_templates/commands/runs-affected.md"}
```

Its check: `tools.agent_commands`' rules, including that `tools/run_records_server.py` is run by
a CTest test.

### A guard hook

`decide` holds the rule:

```{.python include="tools/agent_templates/hooks/protect_paths.py" from="def decide(event, root):" to="return True,"}
```

Its check: each protected path and any path outside the repository refused, look-alikes allowed.
Empty, malformed, incomplete and unworkable input (a `tool_input` that is not an object, a path
with a NUL byte) is refused with status 2.
The whole file is `tools/agent_templates/hooks/protect_paths.py`.

### A tool server

`handle` answers each message:

```{.python include="tools/agent_templates/server/records_server.py" from="def handle(records, msg):" to="return error(rid, -32601"}
```

Its check: discovery and the legacy handshake, listing, a call, and an unknown id as a tool error
that reveals nothing outside the index. Then an unsupported version (-32022), an unknown method and
tool, a parse error, no reply to a notification, and no write.
The whole file is `tools/agent_templates/server/records_server.py`.

## Checklist for a new agent file

Ask these questions in order:

::: {.box-steps #steps-app-agent-patterns title="On the job: add an agent file"}
1. Is a script enough? If every step is deterministic and checkable, write the script.
2. Which kind is it, and who starts it?
3. Which tools does each of its steps need? Grant those, and nothing else.
4. Which program or person stops an instruction planted in what it reads?
5. What is its check, and what shows the check can fail?
6. Is it in the register, with a version, an owner and a history row?
7. If a person relies on its output, where is its eval, and who reads the reports?
:::
