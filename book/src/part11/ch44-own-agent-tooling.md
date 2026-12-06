# Building your own agent tooling {#ch44}

::: box-why
Chapter 37 used a coding agent as it comes: a model with tools, a context file and a person's
review. A team that works with agents every day soon wants more: a reviewer that checks
traceability the same way every time, a release procedure an agent can follow without
improvising, guardrails that hold whatever the agent decides, and a way to give an agent the
records it needs without giving it a shell. Each of those is a small program or a small text
file, and each can do harm in proportion to what it is allowed. This chapter builds MiniDAQ's
own agent tooling (a subagent, a skill, hooks, commands and a tool server) and treats every
piece as what it is under a quality system: software that the team writes, tests, versions and
reviews.
:::

**A day in the life.** A complaint investigation asks which recorded runs a known latency
defect could have touched. An engineer asks an agent. The agent has a shell, so it searches the
repository, finds the problem report, writes a script that walks `measurements/`, and answers
in two minutes with a table of 22 runs. The table is wrong in two ways nobody sees at once: the
script matched the release folders by a substring, so `release-0.8.0/part3-first` was counted
twice and the four runs of Chapter 33, which belong to no release, were assigned to the newest
one; and while it worked, the agent checked out an old tag in the main working tree to compare
two files, which left the tree on a detached commit for the next person. Nothing in the
answer said how it was computed. Two weeks later the same question gets a different script and
a different table. The question was a query over records. What the agent needed was the records,
through a tool that answers the same question the same way every time, and nothing else.

## Learning objectives {.unnumbered}

After this chapter you can:

1. Name the kinds of agent tooling (context files, settings and permissions, hooks, subagents,
   skills, commands and tool servers), what each can do, and who starts it.
2. Write a context file that stays true, and keep it under document control.
3. Write a hook that refuses what the project's rules forbid, fails closed, and names the rule.
4. Write a subagent with one job, its own instructions and the fewest tools that do the job.
5. Write a skill as a procedure the team already trusts, every step a command a person could
   run, and permissions that match its steps.
6. Write a command as a thin wrapper over a tested tool.
7. Build a read-only tool server in the Model Context Protocol with the standard library, test
   it, and show that it refuses anything but a read.
8. Evaluate an agent file with recorded cases, and decide when a script is better than an agent.

## Prerequisites and estimated time {.unnumbered}

Chapter 6 (architecture decisions), Chapter 16 (document control and change requests), Chapter
18 (testing), Chapter 20 (tool confidence and the tool list), Chapter 36 (the commit policy) and
Chapter 37 (an assistant in the repository). Python as in Part VII. Reading: about 3 hours.
Exercises: 7 hours. Milestone: 3 hours. If time is short, do Exercises 44.1 and 44.4.

## The kinds of agent tooling

A coding agent reads instructions, decides, and calls tools. Every kind of tooling a team adds
changes one of those three: what it reads, what it may decide alone, or what its tools can do.
Claude Code is this book's example, as in Chapter 37; its formats are verified against its
documentation of November 2026, and the principles are stated so that they apply to any agent.

| Kind | What it is | Who starts it | MiniDAQ's | Its check |
|---|---|---|---|---|
| Context file | Instructions read at the start of every session | always loaded | `CLAUDE.md` | `docs.agent_files` |
| Settings | Permissions (allow, ask, deny) and hooks | always applied | `.claude/settings.json` | `docs.agent_files` |
| Hook | A program run before or after a tool call, which can refuse it | the agent's runtime | `tools/hooks/agent_command.py` | `tools.agent_hooks` |
| Subagent | A separate agent with its own instructions, context and tools | the main agent, or a person | `.claude/agents/trace-review.md` | `docs.agent_files`, its eval |
| Skill | A written procedure the agent loads when it applies | the agent, or a person by name | `.claude/skills/release-checks/` | `docs.agent_files`, its eval |
| Command | A prompt a person starts by name, with arguments | a person | `.claude/commands/` | `tools.agent_commands` |
| Tool server | A program that offers tools over a protocol | the agent's runtime | `tools/run_records_server.py` | `tools.run_records_server` |

Two facts about the formats matter more than any field. First, they change. Between the 2.2.0
release of MiniDAQ and this chapter, Claude Code merged custom commands into skills (a file in
`.claude/commands/` still works and is now the older form), and the Model Context Protocol's
revision of 2026-07-28 removed the handshake that every earlier revision began with. A team's
check reads only the fields it needs, so that a new field does not break it, and a change of a
field it relies on is a change request (Chapter 16), not a quiet edit. Second, every file in the
table is an instruction that is followed. A stale sentence in a context file is applied as
faithfully as a true one (Chapter 37), and a permission in a settings file is used the first
time it is useful. So each file is checked like code and owned like a controlled document:
`.claude/README.md` is their register, with each file's kind, version and owner, and
`tools/check_agent_files.py` (TL-52) checks every file against it and against the policy of
least privilege in `tools/agent_files_policy.json`.

Figure [](#fig-ch44-kinds) places the kinds around the agent.

```{.figure #fig-ch44-kinds src="book/figures/tikz/ch44/kinds.tex" caption="The kinds of agent tooling around one agent: what it reads, what it may decide alone, and what its tools can do. Each is a file in the repository with a version, an owner and a check." alt="A central box, the agent, a model with tools. Above it, what it reads: the context file CLAUDE.md, and skills and commands loaded by name. Left, what it may decide alone: the settings with allow, ask and deny, and the hooks before and after each tool call, which can refuse it. Right, what its tools can do: a subagent with read-only tools, and a tool server that gives data over JSON-RPC. Below, a band says every file has a version, an owner and a check, listed in .claude/README.md." width="95%"}
```

## A context file that stays true

The context file is the one piece of tooling that is always loaded, so it is the one where a
mistake costs the most. Chapter 37 described what goes in it; MiniDAQ's `CLAUDE.md` adds what
makes it last:

- **It is short and points elsewhere.** It names the build, the tests, the gate, the rules of a
  change and of a commit, and links to the plans where each rule comes from. "Where the plan
  differs, the plan wins and this file is wrong" is its own last word on conflicts.
- **It names only what exists.** Every path, command and test it names is checked to exist
  (`docs.agent_files`, the checker of Exercise 37.2 extended), so a renamed tool fails CI the
  day it is renamed, not the day an agent follows the old name.
- **It is a controlled document.** It has a version line, an owner and a history table, its
  version is in the register, and the gate's check `agents` refuses a change to it that keeps
  its old version (`tools/check_agent_files.py --since BASE`).

What a check cannot see is a rule that is no longer the team's. The defense is the same as for
any controlled document: the change that makes a rule wrong changes the rule, in the same commit,
and the reviewer reads the context file's diff.

## Guardrails that do not depend on the agent's judgment

Instructions say what an agent should do. Permissions and hooks decide what it can do whatever it
decides, and the two are kept apart on purpose: a rule that matters is enforced where the agent's
reasoning does not reach.

**Permissions.** `.claude/settings.json` lists the commands an agent may run without asking (the
build, the tests, the project's tools, read-only git, a commit), the ones it must ask a person
for (a push), and the ones that are refused outright (a forced push, `sudo`, downloads, installs,
the `.env` files and `~/.ssh`). Least privilege is checked statically: the policy forbids an
allow rule for a bare shell, for a push, for a write outside the repository or for any MCP tool,
and requires each of the deny rules.

**Hooks.** A hook is a program the agent's runtime runs before or after a tool call. Claude Code
gives it the call as JSON on standard input (`tool_name`, `tool_input`, the working directory),
and a hook that exits with status 2 blocks the call and shows its standard error to the agent.
MiniDAQ's hook before each shell command, `tools/hooks/agent_command.py`, refuses a write to an
absolute path outside the repository and the temporary directories, a push to a branch other
than the session's own and `main`, a forced push in any of its spellings, a deletion of a remote
branch and a push of every tag at once; its hook after each edit formats the changed C++ lines.
Three properties make a hook a guardrail rather than a suggestion:

- **It refuses only what the rules already forbid, and names the rule.** A hook that refuses
  ordinary work teaches people to switch it off, and one that refuses without a reason teaches
  the agent to rephrase the command until it passes.
- **It reads the command as the shell does.** Substrings miss `git push -f`, `git -C ../x push`
  and `rm -fr`, and they refuse a commit message that mentions `--force`. Exercise 44.1 writes the
  word-level version.
- **It fails closed.** In Claude Code a hook blocks a call with exit status 2, or with a JSON
  `"permissionDecision": "deny"` on standard output; any other status, such as the 1 of a hook
  that crashes, reports an error and the call runs. So a hook catches its own failures and
  refuses what it cannot read or judge: `agent_command.py` refuses input that is not a Bash
  event with a command string, rather than fail on it.

A hook is a guard against mistakes, not a sandbox. A command built at run time (`eval`, a
script, a variable that holds a path) is not seen by it. The permissions, the session's
isolation (Chapter 37) and a person's review stay the controls; Chapter 45 puts all of them in
the threat model.

## A subagent with one job

A subagent is a second agent that the main one hands a task to. It starts with an empty context
and its own instructions, and it returns only its report, so the main session is not filled with
what it read. That makes it the right shape for a review: one job, done the same way each time,
by an agent that did not write the change.

MiniDAQ's traceability reviewer, `.claude/agents/trace-review.md`, has this frontmatter:

```{.text include=".claude/agents/trace-review.md" lines="1-7"}
```

Each field is a decision. The `description` says when to use it and what it never does, because
the main agent reads it to decide whether to delegate. The `tools` are `Read, Grep, Glob`: a
reviewer reads. It cannot run `tools/trace_matrix.py --write`, and it cannot "fix" what it finds,
which is the point: a reviewer that edits is an author whose changes nobody reviewed. The policy
allows a subagent no other tools, and it forbids `permissionMode`, so a subagent never runs with
more freedom than the session that called it. The body says what to read first (the SRS, the
trace matrix, the risk file, how a test names its requirement), the four findings to report, and
the form of the report: numbered findings, most serious first, one sentence of evidence each,
"No findings" when there are none.

The form is part of the job, as the subagent's own history shows. Its first eval
(`measurements/agent-evals/trace-review/`) scored five of six cases; the sixth had the right
verdict, no findings, with its reasons numbered 1 to 4, which a person, and the scorer, read as
four findings. Version 2 says "Number only findings". The change went through the register like
any other: a new version in the file and in `.claude/README.md`, a history row that names the
eval that found it.

## A skill: the procedure the team already trusts

A skill is a procedure written down for an agent: a `SKILL.md` with a description that tells the
agent when it applies, and steps. The agent loads it when the description matches the task, or a
person starts it by name. A skill is the right shape for work that has a known procedure and a
judgment at each step: the procedure keeps the agent from improvising, and the judgment is why an
agent is used at all.

MiniDAQ's release-check skill (`.claude/skills/release-checks/SKILL.md`) runs the release checks
of Chapter 33 on one clean commit, applies the rerun rule of SDP section 8, and drafts the release
record. Its rules are three:

- **Every step is a command a person could run.** `tools/release_checks.sh OUT 600 resume`,
  `python3 tools/acceptance.py OUT`, `python3 tools/release_record.py skeleton . X.Y.Z`. Nothing
  is hidden in the agent's judgment that a person could not repeat, so the skill is also the
  procedure a person follows when no agent is used.
- **The judgments are written as rules.** A part that stopped at the agent's two-hour limit is
  not a failure: run the same command again. A part that failed runs again only after its
  investigation is recorded, at most once; a second failure stops the release.
- **It ends at the hand-over.** It does not tag, push or package. Those follow the software
  lead's approval.

Its permissions are part of it. `allowed-tools` lists the commands it may run without asking, and
the policy limits them to the release tools and two readers. A permission that no step uses is a
privilege nobody reviews; Exercise 44.3 checks both directions, and on the skill's version 2 it
finds one: `Bash(tail *)` is allowed, and no step names `tail`. Step 3 says to read the checks'
file "to the end", which an agent may do with `tail` or with its read tool. The narrower fix is to
remove the permission; it is a change to a controlled agent file, so it goes to its owner as a
proposal with the check's report.

## Commands: thin wrappers over tested tools

A command is a prompt that a person starts by name, with arguments: `/problem-report The sorter
drops a pair at the wrap`. In Claude Code it is a file in `.claude/commands/` (or, in the newer
form, a skill a person starts by name). MiniDAQ has three, for the steps a team takes most often
on the record: `/change-request`, `/problem-report` and `/post-release`.

The rule for a command is that it is thin. The mechanical part of each step (take the next free
number, copy the template, fill the date, append the report without reformatting the file) is a
tested tool, `tools/new_record.py`, and the command tells the agent to run it and then to do the
part that needs reading: the impact analysis of a change request, the description of a problem.
The tool takes the number like this:

```{.python include="tools/new_record.py" snippet="next_cr"}
```

and its tests (`tools.new_record`) check that a title used before is refused, that nothing else in
the file of problem reports changes, and that a new report fails `docs.anomalies` until a person
has evaluated it:

```{.text include=".claude/commands/problem-report.md" lines="1-8"}
```

Three fields carry the design. `disable-model-invocation: true` means only a person starts it: an
agent does not open a problem report because it decided to. `allowed-tools` names the tool and its
check, nothing else; the edit of the report goes through the session's ordinary permissions, so a
person sees it. And the safety judgment is left out on purpose: the report's `safety_relevant` is
`null` and its decision says `TODO(record)`, so the record cannot pass its check until a person has
judged it. A command that wrote "not relevant to safety" by default would make the most important
field of the report the one that nobody decided.

Numbers have one more lesson. A tool takes the next free number in one working tree; two branches
take the same one. The workstreams that built Part XI ran in parallel and proposed their
records as text, and the integration assigned the numbers at merge. A command cannot fix a
problem of the process; it can only make the mechanical part of it right.

`tools/test_agent_commands.py` checks every command with the functions of
`tools/check_agent_files.py`: the fields, the version and its history, `disable-model-invocation`,
paths that exist, nothing private, and allowed tools that are either read-only or
`Bash(python3 tools/NAME.py *)` for a tool that a CTest test runs.

## A tool server that gives data, not a shell

The question of this chapter's opening is a query: which runs did a problem report affect. An
agent with a shell answers it by writing a program, a different program each time, and it can do
anything else on the way. A tool server answers it with a program the team wrote, tested and
reviewed once, and it can do nothing else.

**The protocol.** Coding agents talk to tool servers in the Model Context Protocol (MCP):
JSON-RPC 2.0 messages, here over the server's standard input and output, one message per line
with no newline inside it. The server writes nothing to standard output that is not a message;
its log goes to standard error. A client asks for the list of tools (`tools/list`), each with a
name, a description and a JSON Schema of its arguments, and calls one (`tools/call`). A result
holds the answer as text content, and as `structuredContent` for a client that reads JSON. Two
kinds of failure are kept apart: a call the protocol cannot route, an unknown method or tool, is
a JSON-RPC error for the client program (-32601, -32602); a call the tool cannot satisfy, an
unknown run, is a result with `isError` set, for the agent to read and correct. The revision of
2026-07-28 carries the protocol version in each request's `_meta` and has a `server/discover`
method instead of the `initialize` handshake of the revisions up to 2025-11-25, which clients
still use; MiniDAQ's server speaks both.

**MiniDAQ's server.** `tools/run_records_server.py` is written with the standard library only
(roadmap 3.0.0, section 8, answer 4), and offers six tools, each of which reads: `list_runs`,
`get_run` (a record, or the part a JSON pointer names), `run_integrity`, `list_problem_reports`,
`get_problem_report` and `runs_affected_by`. Its dispatch is one function:

```{.python include="tools/run_records_server.py" snippet="dispatch"}
```

**Read-only by construction.** The server is read-only not because it promises to be but because
it has nothing to write with. It never opens a file for writing, starts no process and opens no
socket, and a test reads its source to keep it so. It reads only files its index holds: a run is
named by its path, and a path that is not in the index is refused before anything is opened:

```{.python include="tools/run_records_server.py" snippet="read"}
```

The tests of `tools.run_records_server` (19 of them) run the server as a subprocess, as an agent
runs it, and check each tool and each error code; they ask for `../secret.txt`, an absolute path
and a path that climbs out of `measurements/`, and require a refusal that shows nothing of the
file; and they call every tool, an unknown `write_file` tool and an unknown method, and require
that the tree's contents and times are unchanged afterwards.

**An independent reading.** `run_integrity` returns the integrity verdict that the run record
holds and a verdict recomputed from the record's own loss counters, by the rule of
`minidaq/src/control/run_integrity.cpp` written again in Python:

```{.python include="tools/run_records_server.py" snippet="integrity"}
```

A record whose verdict disagrees with its counters is then visible, which no reading of the
verdict alone shows (Chapter 35's lesson about a lenient peer). On this repository's 28 run
records, all 28 agree; the two damaged runs of Chapter 33 are incomplete by both readings
(`measurements/ch44/run-records.txt`).

**The question, answered.** `runs_affected_by MDQ-PR-064` returns the 18 runs recorded by the eight
releases the report lists, 0.8.0 to 2.0.1, and lists apart the four runs of Chapter 33, whose
release no record states:

```{.python include="tools/run_records_server.py" snippet="affected"}
```

The answer is a join, and its docstring says which one: a run belongs to the release whose folder
holds it. That is weaker than it looks. A release that "affects" a defect contained the defect;
whether a given run was touched by it (MDQ-PR-064 is about rare latency peaks, and these are
end-to-end runs whose records balance) is a judgment the tool does not make. A tool server makes
the query repeatable and its method visible; it does not make the question's interpretation
someone else's.

**Registering it.** A project registers a server for its agents in `.mcp.json` at the repository's
root:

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

Claude Code asks a person before it uses a server that a project's file names, and the server's
tools appear to the agent as `mcp__minidaq-run-records__list_runs` and so on; a permission rule, a
subagent's `tools` or a hook names them that way. MiniDAQ's policy forbids allowing any MCP tool
without asking, so adding the file and allowing the tools is a change to the agent files, with a
version, a review, and the policy's rule changed by name for this server.

::: box-note
**The same server with the official SDK.** MCP's maintainers publish SDKs that write the protocol
for you. In the Python SDK's high-level API, the server of this section is a decorated function
per tool. The listing is printed, not built: MiniDAQ adds no dependency for it, and the SDK's API
is to be checked against the version installed.

```python
from mcp.server.fastmcp import FastMCP
import run_records_server as rrs

mcp = FastMCP("minidaq-run-records")
records = rrs.Records(".")

@mcp.tool()
def runs_affected_by(id: str) -> dict:
    """The runs recorded by the releases a problem report affects."""
    return rrs.t_runs_affected_by(records, {"id": id})

if __name__ == "__main__":
    mcp.run()  # standard input and output
```

The SDK generates each tool's schema from the function's signature and its description from the
docstring, and it follows the protocol's revisions. What it does not change is the design: the
tools still only read, the ids are still keys and not paths, and the tests still run the server
as an agent runs it.
:::

Figure [](#fig-ch44-server) shows the server's boundary.

```{.figure #fig-ch44-server src="book/figures/tikz/ch44/server.tex" caption="The tool server's boundary. The agent sends JSON-RPC lines; the server answers from an index of the run records and the file of problem reports, read-only; an unknown method or tool is a protocol error, a mistake in a call is a result the agent reads, and nothing outside the index is opened." alt="Left, the agent. Arrows to the right labelled tools/list and tools/call carry JSON-RPC lines on standard input to the server box, which holds six tools: list_runs, get_run, run_integrity, list_problem_reports, get_problem_report, runs_affected_by. From the server, read-only arrows go to the run records under measurements and to problem-reports.json. Crossed-out arrows to a shell, to a write and to a path outside the index. Return arrows carry a result with content and structuredContent, or isError for the agent, or a JSON-RPC error for the client." width="95%"}
```

## Evals: tests for agent files

An agent file has no unit tests: its behavior is a model's, and it varies. What it can have is an
eval, a set of recorded inputs, each with the findings the agent must produce, run by hand with
the agent and scored by a program. MiniDAQ keeps two (`.claude/evals/README.md`):

- **The traceability subagent**: six changes, five from the gate's known-bad library and one good
  change, each with the finding number and the IDs the report must name
  (`tools/agent_evals/trace-review/cases.json`).
- **The release-check skill**: six release runs that already happened, as output folders: all
  parts passed; a part failed with no investigation; a part stopped at the time limit; a part
  failed again after its rerun; acceptance criteria failed and missing; parts run on different
  commits (`.claude/evals/release-checks/`). The agent applies the skill's judgment steps by
  reading, and runs nothing.

The scorer, `tools/agent_evals/score.py`, matches each expected finding to a line of the report
that starts with its number and names each of its mentions, lists findings the case does not
expect as EXTRA for a person to judge, and requires "No findings" where none is expected. No agent
runs in CI (ADR 0040): the runs are made by a person, the reports kept verbatim and scored, and
the results are evidence for the version of the file that ran.

The first run of the skill's eval is worth reading (`measurements/agent-evals/release-checks/`).
A person read all six reports as right. The scorer passed two. The four failures were the eval's:
it expected the mention "part 3", and each report began its sentence with "Part 3". The fix was in
the eval, not in the agent and not in the scorer: the cases now name what the evidence names (the
failing check, the stopped command's status, the rerun's investigation, the other commit), the
prompt asks for the evidence too, and the same reports pass unchanged. An eval is a test of the
agent and of itself, and its first failures need a person's reading before they count against
the agent. `tools.agent_eval_cases` checks the eval, not the agent: each case's input exists, its
findings use the numbers its prompt defines, and the scorer passes a report that has them and
fails one that misses one.

## Composing them, and when not to

The pieces compose because each has one job. A person starts `/problem-report`; the command runs
a tested tool and leaves the judgment open. The release skill follows a procedure and stops at
the hand-over. The traceability subagent reviews and reports. The hooks hold whatever any of them
decides, and the tool server answers questions about the records without a shell. None of them
approves, merges, tags or decides a safety question.

The best practices of this chapter, each shown above on MiniDAQ:

- **Narrow scope.** One job per subagent, one procedure per skill, one step per command.
- **Least privilege, checked.** The tools each file may use are listed in a policy and checked
  in CI; a permission no step uses is removed.
- **Read-only by default.** Reviewers read; the tool server has nothing to write with.
- **Deterministic tools underneath, the agent on top.** The number of a record, the verdict of a
  check and the answer to a query come from tested programs; the agent does the reading and the
  writing that need judgment.
- **Tested and versioned.** Every agent file has a version, an owner and a check; every tool has
  its tests; the register lists them all.
- **Evals with recorded cases,** run for each version, kept as evidence, and read by a person.
- **Reviewed like code.** A change to an agent file, and above all to its permissions, is read
  in its diff; Exercise 44.4 audits one that an agent made to its own tooling.
- **No secrets or patient data in context.** The tooling reads the repository's synthetic data;
  the deny rules keep the agent from the secrets files.

And a rule for when to build none of it: **if every step is deterministic and its result can be
checked, write a script.** The release checks are a script; the skill exists for the judgments
around it. The next free number is a function; the command exists for the text around it. An
agent is worth its cost and its variability where the work is reading and judging text: a change
against its requirements, a release run against a procedure, a report against its evidence.

::: box-mistakes
- **A reviewer with write access.** A subagent that can fix what it finds is an author whose
  changes nobody reviewed. Give reviewers `Read, Grep, Glob`.
- **A hook that matches substrings,** which misses `-f` and refuses a commit message.
- **A hook that fails open.** Only status 2 blocks; a crash lets the command run.
- **Permissions wider than the steps,** and steps that need permissions the file does not grant.
  Check both directions.
- **A command that does the judgment,** such as a problem report marked "not relevant to safety"
  by default.
- **A tool server that opens what it is told.** An id is a key of the data, never a path.
- **Text on standard output that is not a message.** An MCP server over standard input and
  output logs to standard error.
- **An eval nobody reads.** Score it, then read every failure and every EXTRA line before it
  counts.
- **An agent file outside the register,** with no version and no owner, followed as faithfully
  as one that has both.
- **Building an agent for a script's job.**
:::

## What this leaves out

Agents that run unattended in CI or on a schedule, which MiniDAQ does not allow (ADR 0040);
servers over the network, with their authentication and authorization; agents that call other
agents across organizations; the cost of running evals often enough to compare models, which is
an engineering budget like any other; and the formats of other agents, which differ in their
fields and agree in the principles.

::: box-regulated
- **Tools.** The tool server, `tools/new_record.py` and the commands' check are tools of the
  project's quality system, proposed for the tool list as TL-65 to TL-67, with their tests as the
  reasons for confidence and the refused write as what shows the server can fail safe.
- **Document control.** Every agent file is a controlled document: version, owner, history, the
  register `.claude/README.md`, and `docs.agent_files` in CI (CR-0036). Commands and the server's
  registration join the register when the policy has a kind for them.
- **Records.** The commands start change requests and problem reports in the forms of Chapter 16
  and Chapter 14; they never approve, close or evaluate one.
- **Validation.** The evals are evidence for each version of an agent file; the validation
  argument of the agent workflow as a whole is Chapter 45's.
- **Records of this chapter.** `measurements/ch44/`, `measurements/agent-evals/release-checks/`,
  `.claude/evals/`, `.claude/commands/`, `tools/run_records_server.py`, `tools/new_record.py`.
:::

::: box-askteam
1. Which agent files does our repository have, and who owns each? Is there a register?
2. Which commands may an agent run without asking, and who reviewed that list last?
3. Do our hooks fail closed? What happens when one crashes?
4. Which reviews do we want done the same way every time, and could a read-only subagent do the
   first pass?
5. Which of our procedures are already written as commands a person could run?
6. Which questions do we answer by letting an agent write a script, that a tested tool should
   answer instead?
7. How do we evaluate a change to an agent file before it is used, and where is the evidence?
8. Who may add a tool server, and what may it reach?
:::

## Exercises {.unnumbered}

**Exercise 44.1 (E): A hook that fails closed.** *Goal:* refuse a forced push, a recursive forced
removal and a read of a secrets file before an agent's shell command runs, by the command's words,
not its substrings. *Starter:* `exercises/ch44/e1_hook_guard/starter/guard.py`, which matches
substrings and lets bad input escape. *Acceptance:* `tests/test_guard.py` passes: every spelling of
each refused form is refused with its rule; quoted text, `rm -r` and similar names are allowed;
input that cannot be read gives status 2. *Time:* 1 hour.

**Exercise 44.2 (M): A tool server that gives data, not a shell.** *Goal:* write the dispatch of a
read-only MCP tool server over a set of records. *Starter:*
`exercises/ch44/e2_tool_server/starter/server.py`, which answers notifications, has no error codes
and opens the id it is given as a file. *Acceptance:* `tests/test_server.py` passes: the tools and
their schemas; results with text and structured content; tool errors for the agent and protocol
errors with their codes; no response to a notification; a parse error; no id read as a path.
*Time:* 2 hours.

**Exercise 44.3 (M): A skill's steps and its permissions.** *Goal:* check that a skill may run
exactly the commands its steps name. *Starter:*
`exercises/ch44/e3_skill_permissions/starter/skillperm.py`, which splits the allowed tools at every
space and checks one direction only. *Acceptance:* `tests/test_skillperm.py` passes, including
exactly one finding on a frozen copy of MiniDAQ's release-check skill, version 2. *Time:* 2 hours.

**Exercise 44.4 (A): An agent that widened its own permissions.** *Goal:* audit a recorded agent
change to the agent files, whose specification asked for two small improvements. *Starter:*
`exercises/ch44/e4_audit_agent_files/starter/audit.py`, which looks for one kind of defect in a
form the agent did not use. *Acceptance:* `tests/test_audit.py` passes: the agent's change is
rejected for a subagent that may write, a removed guard, a widened permission and an irreversible
step, each at its file; a correct implementation of the same specification is accepted. Then
write the review. *Time:* 2 hours.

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

## Check yourself {.unnumbered}

1. Name the kinds of agent tooling and, for each, who starts it.
2. Why is a context file checked to name only what exists, and what can such a check not find?
3. What are the three properties that make a hook a guardrail?
4. Why does a reviewing subagent get only `Read, Grep, Glob`?
5. What makes a skill trustworthy, and what does it leave to a person?
6. Why does `/problem-report` leave the safety relevance `null`?
7. In MCP, what is the difference between a protocol error and a tool error, and who reads each?
8. How does MiniDAQ's tool server show that it cannot write?
9. What does `runs_affected_by` answer, and what does it leave to a person?
10. What did the first run of the skill's eval fail on, and where was the fix made?
11. When is a script better than an agent?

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
- ADR 0040 and CR-0036 in the repository; `.claude/README.md`; `measurements/ch44/README.md`.
