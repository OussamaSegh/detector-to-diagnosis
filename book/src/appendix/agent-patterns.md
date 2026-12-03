# Agent patterns and templates {#app-agent-patterns}

Chapters 44 and 45 built MiniDAQ's agent tooling one piece at a time and then put the pieces into
a workflow. This appendix is the catalog to come back to: each pattern on one page, with when to
use it, the fewest permissions that do its job, how to test it and how to keep it under document
control, then a template of each kind of file that passes the check of its kind. The formats are
Claude Code's, as verified in November 2026; they change, and the principles are written so that
they outlast them.

## How to read a pattern

Every pattern answers four questions.

- **When to use it**, and when something simpler does the job. The simplest tool that does the
  job is usually a script.
- **Least privilege.** The tools or permissions it needs, and nothing it might find useful.
- **How to test it.** What shows that it does its job, and what shows that it can fail.
- **Document control.** Where it is registered, who owns it, and what a change to it needs.

Three rules hold for all of them. An agent file is an instruction that is followed, so a stale
sentence is a defect. A permission is used the first time it is useful, so it is granted for a
step, not for a role. And a control that the quality system relies on is a program or a person,
never an instruction to the agent.

## The patterns

### Context file

**What.** The instructions an agent reads at the start of every session (`CLAUDE.md`): what the
repository is, how to build and test, the rules a change follows, what not to commit.

**When.** Always, and short. It states the project's rules and points to the plans; where they
differ, the plan wins.

**Least privilege.** None: it grants nothing. It must not contain secrets, personal data or a
path of the machine it was written on.

**Test.** Every path, command and test it names exists (`docs.agent_files`). What no check can
find: a rule that is out of date. Review it with every change to the plans it repeats.

**Control.** A controlled document: a version, a history row, an owner; the register lists it.

### Settings and permissions

**What.** `.claude/settings.json`: which tools and commands are allowed, asked for or denied, the
default mode, and the hooks that run.

**When.** Always. Allow the commands the work needs, deny the dangerous ones, ask for the rest.

**Least privilege.** No bare `Bash`, no network tools, no install, no push, no edit outside the
repository. Deny reading `.env` files. MiniDAQ's policy is `tools/agent_files_policy.json`.

**Test.** The policy's forbidden and required rules (`docs.agent_files`); the gate reports any
change to the settings for a person.

**Control.** A controlled document. A change that widens a permission is a change to the
process, reviewed like one.

### Guard hook

**What.** A program run before a tool call that can refuse it (`PreToolUse`), by rule: a forced
push, a write outside the repository, an edit of a protected file.

**When.** For a rule that the permissions' patterns cannot express, or that must hold whatever the
agent decides.

**Least privilege.** It reads its input and decides; it changes nothing.

**Test.** Every refused form, by the command's words, not its substrings; the allowed look-alikes;
unreadable input refused (Exercise 44.1). In Claude Code a call is blocked by exit status 2 or by
a JSON `"permissionDecision": "deny"` on standard output; any other status, such as the 1 of a
crash, lets the call run. So the hook must fail closed: it catches its own failures and refuses.

**Control.** Listed in the settings and the policy; a change to it is a change to a check the
gate runs, reported for a person.

### Formatting hook

**What.** A program run after an edit (`PostToolUse`) that brings the file into the form the
project's checks accept, such as `tools/hooks/agent_edit.py`.

**When.** When a mechanical rule would otherwise cost a review round.

**Least privilege.** It edits only the file the agent just edited, only the lines it touched,
and never blocks.

**Test.** An edited file is formatted, an untouched line keeps its style, every other file is left
as it was (`tools.agent_hooks`).

**Control.** As the guard hook.

### Reviewing subagent

**What.** A separate agent with its own instructions, context and tools, with one job: to read a
change and report findings, such as `trace-review` or the template `weakened-tests` below.

**When.** For a review that needs reading and judgment, repeated on every change, where a fixed
script would miss the variations.

**Least privilege.** `Read, Grep, Glob`. A reviewer that can edit fixes what it should report,
and its report then describes a change nobody reviewed.

**Test.** An eval: recorded changes with known findings, scored by a program and read by a person,
run again for each model version (`.claude/evals/`).

**Control.** A version and an owner in its frontmatter and the register; `docs.agent_files`.

### Skill

**What.** A written procedure the agent loads when it applies, or a person starts by name, such as
`release-checks`.

**When.** For a procedure the team already runs by hand and trusts, every step of which is a
command a person could run.

**Least privilege.** `allowed-tools` exactly the commands its steps name: none unused, none
missing (Exercise 44.3). A step that changes a record leaves the decision to a person.

**Test.** Its steps against its permissions; an eval of the cases where it should stop.

**Control.** As the subagent.

### Command

**What.** A prompt a person starts by name, with arguments, such as `/problem-report`.

**When.** For a recurring request whose work is done by a tested tool: the command says how to
call it and what to leave to a person.

**Least privilege.** Read-only tools and `Bash(python3 tools/NAME.py *)` for tested tools;
`disable-model-invocation: true` when it writes a record, so that only a person starts it.

**Test.** `tools.agent_commands`: its fields, its version, its tools within the list, each wrapped
tool tested by CTest, every path it names present.

**Control.** As the subagent: the policy kind `command` of `tools/agent_files_policy.json`.

### Tool server

**What.** A program that offers tools to the agent over a protocol, MCP, such as
`tools/run_records_server.py`.

**When.** When the agent needs data that a query over records answers, and should not need a
shell to get it.

**Least privilege.** Read-only by construction: ids are keys of an index built at start, never
paths; nothing in it writes. Allowed in the settings by tool name (`mcp__SERVER__TOOL`), not by
server. `.mcp.json` runs only the servers the policy lists, exactly as it lists them.

**Test.** The protocol (discovery, listing, calls, the two kinds of error, no reply to a
notification), the refusal of an id outside the index, and no write: the tree is unchanged after
the tests, and the source has no call that writes.

**Control.** A tool in the tool list, with its class and what shows it can fail; the server's
entry in `.mcp.json` is an agent file.

### Eval

**What.** Recorded cases with known findings for a subagent or a skill, scored by a program
(`tools/agent_evals/score.py`) and read by a person.

**When.** For every agent file whose output a person relies on, and again for each new model.

**Least privilege.** The eval runs the file with its own permissions, on fixtures, never on the
live repository.

**Test.** The cases are themselves checked (`tools.agent_eval_cases`): each has its fixtures and
an expectation a correct report meets. The first failures of a new eval are often the eval's own.

**Control.** Cases and scores are kept as evidence, per version.

### Gate

**What.** The project's own checks on a change, run before a person reviews it, with one verdict
(`tools/agent_gate.py`, Chapter 45).

**When.** For every change, whoever wrote it.

**Least privilege.** It reads the change and runs the project's tools; it runs the checks of its
own version, so that a change cannot weaken the gate that judges it.

**Test.** A known-bad library: each bad change fails its check, the good one passes; the matrix of
every check on every change shows which checks have evidence (Exercise 45.3).

**Control.** A tool in the tool list; a change to it or to a check it runs is reported for a
person.

### Provenance

**What.** Trailers git parses on every assisted commit: the assistant, what the change implements,
its tests, the gate's verdict since a commit (Exercise 45.1).

**When.** Always.

**Test.** The commit policy check on every pushed range (`tools/check_commits.py`).

**Control.** The commit policy is a controlled document.

## Templates

The templates live in `tools/agent_templates/`, laid out as `.claude/` without the dot, so that
nothing is loaded by an agent until a person copies it. `tools/test_agent_templates.py`
(`tools.agent_templates`) checks each one with the check of its kind, so a template that drifts
from the policy fails the unit tests.

### A reviewing subagent

```{.text include="tools/agent_templates/agents/weakened-tests.md"}
```

Its check: the fields, the name equal to the file's, the version equal to the last history row,
`tools` within `Read, Grep, Glob`, every path it names present, nothing private.

### A skill

```{.text include="tools/agent_templates/skills/evidence-paths/SKILL.md"}
```

Its check: as the subagent, and every fenced step allowed by a `Bash(...)` rule, every rule used
by a step. The step that would change evidence is left to a person.

### A command

```{.text include="tools/agent_templates/commands/runs-affected.md"}
```

Its check: `tools.agent_commands`' rules, including that `tools/run_records_server.py` is run by
a CTest test.

### A guard hook

```{.python include="tools/agent_templates/hooks/protect_paths.py" lines="20-58"}
```

Its check: each protected path refused with its rule; a path outside the repository refused;
look-alike paths allowed; empty, malformed and incomplete input refused with status 2, and so is
input the hook would fail on (a `tool_input` that is not an object, a path with a NUL byte).

### A tool server

```{.python include="tools/agent_templates/server/records_server.py" lines="31-104"}
```

Its check: discovery and the legacy handshake, listing, a call, an unknown id as a tool error that
reveals nothing outside the index, an unsupported version (-32022), an unknown method and tool,
a parse error, no reply to a notification, no file changed, and no call in the source that writes.

## Checklist for a new agent file

1. Is a script enough? If every step is deterministic and checkable, write the script.
2. Which kind is it, and who starts it?
3. Which tools does each of its steps need? Grant those, and nothing else.
4. What would it do with an instruction planted in what it reads? Which program or person stops
   that?
5. What is its check, and what shows the check can fail?
6. Is it in the register, with a version, an owner and a history row?
7. If a person relies on its output: where is its eval, and who reads the reports?
