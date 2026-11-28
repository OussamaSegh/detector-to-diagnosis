# 0049. Commands are thin wrappers over tested tools, started only by a person

Date: 2026-11-28
Status: Accepted

## Context

Chapter 44 gives the agent three commands: `/change-request`, `/problem-report` and
`/post-release`. A command is a prompt that the agent may also start on its own, and it can
allow tools that the session's settings do not. A command that drafts a record could, if the
model started it, write records nobody asked for; one that allowed a shell would widen every
session that runs it (CR-0041).

## Options

1. **Commands that do the work in their prompt**, with a shell to do it.
2. **No commands**: the person runs the tools by hand.
3. **Thin wrappers over tools that a CTest test runs**, with `disable-model-invocation: true`,
   read-only tools plus `Bash(python3 tools/NAME.py *)` for those tools only, and every judgment
   field left to a person.

## Decision

Option 3, checked by `tools/test_agent_commands.py` (SRS-AI-015, TL-67) and, once the policy kind
`command` exists, by `docs.agent_files`.

## Consequences

### Positive

- What a command does is what a tested tool does; the prompt only collects its arguments.
- A draft record fails `docs.anomalies` until a person evaluates it.

### Negative

- A command that needs a new tool needs the tool and its test first.
- The model cannot use a command to help itself; a person starts each one.
