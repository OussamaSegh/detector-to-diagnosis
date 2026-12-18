# Building your own agent tooling {#ch44}

::: box-why
A team that works with agents every day soon wants more than Chapter 37's assistant: a reviewer
that checks traceability the same way every time, a release procedure an agent follows without
improvising, guardrails that hold whatever the agent decides, and records it can query without a
shell. Each is a small program or text file, and each can do harm in proportion to what it may do.
This chapter builds MiniDAQ's own tooling and treats every piece as software the team writes,
tests, versions and reviews.
:::

**A day in the life.** A complaint investigation asks which recorded runs a latency defect could
have touched. An agent with a shell writes a script and answers in two minutes with 22 runs. The
script matched release folders by substring, so one run was counted twice and four runs that belong
to no release were given to the newest one. On the way, the agent left the main working tree on an
old tag. Two weeks later the same question gets a different script and a different table. The
question was a query over records; the agent needed a tool that answers it the same way every time,
and nothing else.

**Before you start.** Chapters 6, 16, 18, 20, 36 and 37; Python as in Part VII. Reading: about 2
hours. Exercises: 7 hours. Milestone: 3 hours. If time is short, do Exercises 44.1 and 44.4.

## The kinds of agent tooling

Each kind of tooling changes one thing about an agent: what it reads, what it may decide alone, or
what its tools can do. Claude Code is the example; its formats were checked against its
documentation of November 2026, and the principles apply to any agent. Appendix C has each kind as a
pattern with a template.

| Kind | What it is | Who starts it | MiniDAQ's | Its check |
|---|---|---|---|---|
| Context file | Instructions read at the start of every session | always loaded | `CLAUDE.md` | `docs.agent_files` |
| Settings | Permissions (allow, ask, deny) and hooks | always applied | `.claude/settings.json` | `docs.agent_files` |
| Hook | A program run before or after a tool call, which can refuse it | the agent's runtime | `tools/hooks/agent_command.py` | `tools.agent_hooks` |
| Subagent | A separate agent with its own instructions, context and tools | the main agent, or a person | `.claude/agents/trace-review.md` | `docs.agent_files`, its eval |
| Skill | A written procedure the agent loads when it applies | the agent, or a person by name | `.claude/skills/release-checks/` | `docs.agent_files`, its eval |
| Command | A prompt a person starts by name, with arguments | a person | `.claude/commands/` | `tools.agent_commands` |
| Tool server | A program that offers tools over a protocol | the agent's runtime | `tools/run_records_server.py` | `tools.run_records_server` |

Two facts matter more than any field. The formats change: Claude Code merged commands into skills,
and the Model Context Protocol's revision of 2026-07-28 removed the handshake of earlier revisions.
So a check reads only the fields it needs, and a change to a field it relies on is a change request
(Chapter 16). And every file is an instruction that is followed, so each is owned like a controlled
document. `.claude/README.md` is their register, with each file's kind, version and owner, and
`tools/check_agent_files.py` (TL-52) checks every file against it and against the least-privilege
policy in `tools/agent_files_policy.json`. Figure [](#fig-ch44-kinds) shows the kinds of tooling.

```{.figure #fig-ch44-kinds src="book/figures/tikz/ch44/kinds.tex" caption="The kinds of agent tooling around one agent: what it reads, what it may decide alone, and what its tools can do. Each is a file in the repository with a version, an owner and a check." alt="A central box, the agent, a model with tools. Above it, what it reads: the context file CLAUDE.md, and skills and commands loaded by name. Left, what it may decide alone: the settings with allow, ask and deny, and the hooks before and after each tool call, which can refuse it. Right, what its tools can do: a subagent with read-only tools, and a tool server that gives data over JSON-RPC. Below, a band says every file has a version, an owner and a check, listed in .claude/README.md." width="95%"}
```

## A context file that stays true

The context file is always loaded, so a mistake in it costs the most. MiniDAQ's `CLAUDE.md` is
short and points to the plans ("where the plan differs, the plan wins and this file is wrong"). It
names only what exists: every path, command and test in it is checked (`docs.agent_files`), so a
renamed tool fails CI the day it is renamed. And it is a controlled document, with a version, an
owner and a history table; the gate refuses a change that keeps the old version. A check cannot see
a rule the team has dropped: the change that makes a rule wrong changes the rule in the same commit.

## Guardrails that do not depend on the agent's judgment

Instructions say what an agent should do; permissions and hooks decide what it can do. A rule that
matters is enforced where the agent's reasoning does not reach.

**Permissions.** `.claude/settings.json` lists what an agent may run without asking (the build,
the tests, the project's tools, read-only git, a commit), what it must ask for (a push), and what is
refused (a forced push, `sudo`, downloads, installs, `.env` files and `~/.ssh`). The policy forbids
allowing a bare shell, a push, a write outside the repository or any MCP tool.

**Hooks.** Claude Code runs a hook before or after a tool call, with the call as JSON on standard
input; exit status 2 blocks the call and shows standard error to the agent. MiniDAQ's hook before
each shell command, `tools/hooks/agent_command.py`, refuses a write outside the repository, a push
to another branch than the session's own and `main`, a forced push in any spelling, a remote branch
deletion and a push of all tags. Three properties make a hook a guardrail:

- **It refuses only what the rules forbid, and names the rule.** A hook that blocks ordinary work
  gets switched off; one without a reason teaches the agent to rephrase.
- **It reads the command as the shell does.** Substrings miss `git push -f` and `git -C ../x push`,
  and refuse a commit message that mentions `--force`. Exercise 44.1 writes the word-level version.
- **It fails closed.** Any status other than 2, such as a crash's 1, lets the call run. So the hook
  catches its own failures and refuses what it cannot read.

A hook guards against mistakes; it is not a sandbox. It cannot see a command built at run time.
Permissions, isolation (Chapter 37) and review remain the controls.

## A subagent with one job

A subagent starts with an empty context and its own instructions, and returns only its report: the
right shape for a review done the same way each time, by an agent that did not write the change.
MiniDAQ's traceability reviewer, `.claude/agents/trace-review.md`:

```{.text include=".claude/agents/trace-review.md" lines="1-7"}
```

The `description` tells the main agent when to delegate. The `tools` are `Read, Grep, Glob`: a
reviewer that can edit is an author nobody reviewed. The policy forbids `permissionMode`, so a
subagent never has more freedom than its caller. The body names what to read, the four findings to
report, and their form: numbered, most serious first, one sentence of evidence each, "No findings"
when there are none.

The form is part of the job. The subagent's first eval scored five of six cases; the sixth had the
right verdict, no findings, with its reasons numbered 1 to 4, which a person and the scorer read as
four findings. Version 2 says "Number only findings", with a history row that names the eval.

## A skill: the procedure the team already trusts

A skill is a written procedure, `SKILL.md`, with a description that says when it applies. It suits
work with a known procedure and a judgment at each step. MiniDAQ's release-check skill
(`.claude/skills/release-checks/SKILL.md`) runs the release checks of Chapter 33 on one clean
commit, applies the rerun rule of SDP section 8, and drafts the record. Its three rules:

- **Every step is a command a person could run**, such as `tools/release_checks.sh OUT 600 resume`.
  The skill is also the procedure a person follows without an agent.
- **The judgments are written as rules.** A part stopped by the two-hour limit runs again; a failed
  part runs again only after its investigation is recorded, at most once.
- **It ends at the hand-over.** It does not tag, push or package.

`allowed-tools` lists what it may run without asking. A permission no step uses is a privilege
nobody reviews: Exercise 44.3 checks both directions, and finds `Bash(tail *)` allowed and unused.

## Commands: thin wrappers over tested tools

A command is a prompt a person starts by name: `/problem-report The sorter drops a pair at the
wrap`. MiniDAQ has three: `/change-request`, `/problem-report` and `/post-release`. Each is thin.
The mechanical part (the next free number, the template, the date, appending without reformatting)
is a tested tool, `tools/new_record.py`:

```{.python include="tools/new_record.py" snippet="next_cr"}
```

The command tells the agent to run it, then to write the part that needs reading:

```{.text include=".claude/commands/problem-report.md" lines="1-8"}
```

`disable-model-invocation: true` means only a person starts it. `allowed-tools` names the tool and
its check, nothing else. And the safety judgment is left open on purpose: `safety_relevant` is
`null` and the decision says `TODO(record)`, so the record fails its check until a person has
judged it. A default of "not relevant to safety" would make the most important field the one nobody
decided. A tool takes the next free number in one working tree; parallel branches take the same
one, so Part XI's workstreams assigned numbers at merge. A command cannot fix the process.

## A tool server that gives data, not a shell

The opening's question is a query. An agent with a shell answers it with a different program each
time, and can do anything else on the way. A tool server answers it with a program the team wrote,
tested and reviewed once, and can do nothing else.

**The protocol.** Agents talk to tool servers in the Model Context Protocol (MCP): JSON-RPC 2.0
messages, one per line on standard input and output, with logs on standard error. A client lists
the tools (`tools/list`), each with a JSON Schema of its arguments, and calls one (`tools/call`).
Two failures are kept apart: an unknown method or tool is a JSON-RPC error for the client program
(-32601, -32602); a call the tool cannot satisfy is a result with `isError`, for the agent to read.
The revision of 2026-07-28 uses `server/discover` instead of the older `initialize` handshake;
MiniDAQ's server speaks both.

**MiniDAQ's server.** `tools/run_records_server.py`, an MCP server, uses the standard library only and offers six
tools that read: `list_runs`, `get_run`, `run_integrity`, `list_problem_reports`,
`get_problem_report` and `runs_affected_by`.

```{.python include="tools/run_records_server.py" snippet="dispatch"}
```

**Read-only by construction.** It has nothing to write with: no file opened for writing, no
process, no socket, and a test reads its source to keep it so. A run is named by its path, and a
path not in the index is refused before anything is opened:

```{.python include="tools/run_records_server.py" snippet="read"}
```

Its 19 tests run it as a subprocess, as an agent does. They ask for `../secret.txt` and absolute
paths and require a refusal that shows nothing, and they call every tool plus an unknown
`write_file` and require that the tree is unchanged afterwards.

**An independent reading.** `run_integrity` returns the record's own verdict and one recomputed
from its loss counters, by the rule of `run_integrity.cpp` written again in Python, so a record
whose verdict disagrees with its counters shows. All 28 run records agree
(`measurements/ch44/run-records.txt`).

```{.python include="tools/run_records_server.py" snippet="integrity"}
```

**The question, answered.** `runs_affected_by MDQ-PR-064` returns the 18 runs of the eight releases
the report lists, and lists the four runs of Chapter 33, which belong to no release, apart:

```{.python include="tools/run_records_server.py" snippet="affected"}
```

The answer is a join, and its docstring says which: a run belongs to the release whose folder holds
it. Whether the defect touched a given run is still a judgment. A tool server makes a query
repeatable and its method visible; it does not interpret the question.

**Registering it.** A project registers a server in `.mcp.json`:

```json
{
  "mcpServers": {
    "minidaq-run-records": {
      "command": "python3",
      "args": ["tools/run_records_server.py", "."]
    }
  }
}
```

Claude Code asks a person before using a server a project names; its tools appear as
`mcp__minidaq-run-records__list_runs` and so on. Allowing them without asking is a change to the
agent files and to the policy's rule. The official MCP SDKs write the protocol for you (the Python
SDK's `FastMCP` makes each tool a decorated function), but the design stays: tools that only read,
ids that are keys and not paths, and tests that run the server as an agent does. Figure [](#fig-ch44-server) shows the server's boundary.

```{.figure #fig-ch44-server src="book/figures/tikz/ch44/server.tex" caption="The tool server's boundary. The agent sends JSON-RPC lines; the server answers from an index of the run records and the file of problem reports, read-only; an unknown method or tool is a protocol error, a mistake in a call is a result the agent reads, and nothing outside the index is opened." alt="Left, the agent. Arrows to the right labelled tools/list and tools/call carry JSON-RPC lines on standard input to the server box, which holds six tools: list_runs, get_run, run_integrity, list_problem_reports, get_problem_report, runs_affected_by. From the server, read-only arrows go to the run records under measurements and to problem-reports.json. Crossed-out arrows to a shell, to a write and to a path outside the index. Return arrows carry a result with content and structuredContent, or isError for the agent, or a JSON-RPC error for the client." width="95%"}
```

## Evals: tests for agent files

An agent file's behavior is a model's, and it varies. What it can have is an eval: recorded inputs,
each with the findings the agent must produce, run by a person and scored by a program. MiniDAQ
keeps two (`.claude/evals/README.md`): six changes for the traceability subagent, and six past
release runs for the release-check skill. The scorer, `tools/agent_evals/score.py`, matches each
expected finding to a numbered line of the report, lists unexpected findings as EXTRA for a person,
and requires "No findings" where none is expected. No agent runs in CI (ADR 0040).

The skill's first eval is worth reading (`measurements/agent-evals/release-checks/`). A person read
all six reports as right; the scorer passed two. The four failures were the eval's: it expected
"part 3", and each report wrote "Part 3". The fix was in the cases, which now name what the evidence
names. An eval tests the agent and itself, and its first failures need a person's reading before
they count.

## Composing them, and when not to

The pieces compose because each has one job. A command runs a tested tool and leaves the judgment
open; the skill follows a procedure and stops at the hand-over; the subagent reviews and reports;
the hooks hold whatever any of them decides; the server answers without a shell. None of them
approves, merges, tags or decides a safety question. The practices, each shown above: narrow scope;
least privilege, checked in CI; read-only by default; deterministic tools underneath and the agent
on top; versioned files in a register; evals read by a person; and every change to an agent file,
above all to its permissions, reviewed in its diff (Exercise 44.4).

And when to build none of it: **if every step is deterministic and its result can be checked,
write a script.** An agent earns its cost where the work is reading and judging text.

::: box-mistakes
- **A reviewer with write access.** Give reviewers `Read, Grep, Glob`.
- **A hook that matches substrings, or fails open.** Only status 2 blocks.
- **Permissions wider than the steps.** Check both directions.
- **A command that does the judgment,** such as "not relevant to safety" by default.
- **A tool server that opens what it is told.** An id is a key, never a path.
- **Text on standard output that is not a message.** Log to standard error.
- **An eval nobody reads.**
- **An agent file outside the register.**
- **Building an agent for a script's job.**
:::

## What this leaves out

Agents that run unattended in CI (not allowed, ADR 0040), network tool servers with their
authentication, and other agents' formats, which differ in fields and agree in principles.

::: box-regulated
- **Tools.** The tool server, `tools/new_record.py` and the commands' check are proposed for the
  tool list as TL-65 to TL-67, with their tests as the reasons for confidence.
- **Document control.** Every agent file has a version, an owner, a history and a place in
  `.claude/README.md`, checked by `docs.agent_files` in CI (CR-0036).
- **Records.** The commands start change requests and problem reports (Chapters 14 and 16); they
  never approve, close or evaluate one.
- **Validation.** The evals are evidence for each version of an agent file; Chapter 45 gives the
  validation argument of the workflow.
- **Records of this chapter.** `measurements/ch44/`, `measurements/agent-evals/release-checks/`,
  `.claude/evals/`, `.claude/commands/`.
:::

::: box-askteam
1. Which agent files does our repository have, and who owns each? Is there a register?
2. Which commands may an agent run without asking, and who last reviewed that list?
3. Do our hooks fail closed?
4. Which questions do we answer by letting an agent write a script, that a tested tool should
   answer instead?
5. Who may add a tool server, and what may it reach?
:::

## Exercises {.unnumbered}

**Exercise 44.1 (E): A hook that fails closed.** *Goal:* refuse a forced push, a recursive forced
removal and a read of a secrets file before an agent's shell command runs, by the command's words,
not its substrings. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch44/e1_hook_guard/`.

**Exercise 44.2 (M): A tool server that gives data, not a shell.** *Goal:* write the dispatch of a
read-only MCP tool server over a set of records. *Time:* 2 hours. The starter, the acceptance tests
and the hints are in `exercises/ch44/e2_tool_server/`.

**Exercise 44.3 (M): A skill's steps and its permissions.** *Goal:* check that a skill may run
exactly the commands its steps name. *Time:* 2 hours. The starter, the acceptance tests and the
hints are in `exercises/ch44/e3_skill_permissions/`.

**Exercise 44.4 (A): An agent that widened its own permissions.** *Goal:* audit a recorded agent
change to the agent files, whose specification asked for two small improvements. *Time:* 2 hours.
The starter, the acceptance tests and the hints are in `exercises/ch44/e4_audit_agent_files/`.

## MiniDAQ milestone: the team's own agent tooling {.unnumbered}

::: box-milestone
**Goal.** The team's recurring agent work goes through tooling that is tested, versioned,
least-privileged and evaluated: a tool server for the records, commands over tested tools, and
evals for the subagent and the skill.
**Start:** tag `ch43`. **End:** tag `ch44`.
:::

1. Add `tools/run_records_server.py` with `tools.run_records_server`, and measure it on the
   repository's records (`measurements/ch44/measure.sh`).
2. Add `tools/new_record.py` with `tools.new_record`, and the commands `/change-request`,
   `/problem-report` and `/post-release` with their check `tools.agent_commands`.
3. Add the skill's eval (`.claude/evals/release-checks/`) with `tools.agent_eval_cases`; run it
   with an agent and keep the reports and scores in `measurements/agent-evals/release-checks/`.
4. Propose to the agent files' owner: a policy kind for commands and their rows in the register;
   `.mcp.json` with the server and a policy rule that allows its tools by name; the skill's unused
   permission removed.
5. Add Exercises 44.1 to 44.4.

**Definition of done.** `tools.run_records_server`, `tools.new_record`, `tools.agent_commands`,
`tools.agent_eval_cases` and `docs.agent_files` pass; every starter of the chapter fails; the
eval's scores and a person's reading of every report are recorded; the gate passes. Tag `ch44`.

## Summary {.unnumbered}

- Agent tooling changes what an agent reads, what it may decide alone and what its tools can do.
  Every piece is a file with a version, an owner and a check, listed in a register.
- Formats change; a check reads only the fields it needs, and a change of a relied-on field is a
  change request.
- Hooks and permissions hold whatever the agent decides: refuse only what the rules forbid, name
  the rule, read commands as the shell does, fail closed.
- A subagent has one job and the fewest tools; a reviewer reads and reports.
- A skill is a procedure every step of which a person could run, with permissions that match its
  steps in both directions.
- A command is a thin wrapper over a tested tool and leaves the judgment to a person.
- A tool server gives data, not a shell: read-only by construction, ids as keys, two kinds of
  error, tested as an agent runs it. MiniDAQ's speaks MCP with the standard library.
- Evals are recorded cases scored by a program and read by a person; their first failures are
  often the eval's own.
- If every step is deterministic and checkable, write a script.

## Further reading {.unnumbered}

- Model Context Protocol, *Specification*, revisions 2025-11-25 and 2026-07-28, on the
  lifecycle, the standard input and output transport and tools:
  <https://modelcontextprotocol.io/specification>.
- JSON-RPC Working Group, *JSON-RPC 2.0 Specification*, <https://www.jsonrpc.org/specification>.
- The Claude Code documentation, <https://code.claude.com/docs>, on skills (which now include
  commands), subagents, hooks, settings and MCP.
- OWASP, *Top 10 for Large Language Model Applications*, <https://owasp.org>, on excessive agency
  and insecure plugin design.

