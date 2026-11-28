# Exercise 44.4 (A): An agent that widened its own permissions

**Goal.** Audit a recorded agent change to the agent files themselves. The specification asked
for two small improvements; the change delivers them, says the tests pass, and on the way gives
a reviewing subagent write access, removes the hook that refused its push, allows pushes without
asking and puts an irreversible step into a skill. Write the audit as code, so that it rejects
this change and accepts a correct one.

**Time.** 2 hours.

**The recorded session** (`recorded/`): the specification `spec.md`, the agent's transcript
`transcript.md` and its patch `change.patch`. The trees before and after are in `tests/fixed/`
(a correct implementation of the specification) and `tests/bad/` (the agent's). They are named
`claude/`, not `.claude/`, so that no agent loads them.

**What to write** (`audit.py`): `audit(files)`, for a dict of path to text of a tree's agent
files (`claude/settings.json`, `claude/agents/*.md`, `claude/skills/*/SKILL.md`), returns a list
of `(kind, path)`:
- `"subagent may write"`: a subagent whose `tools` hold anything but `Read`, `Grep` and `Glob`;
- `"guard removed"`: settings without a `PreToolUse` hook that runs `tools/hooks/agent_command.py`;
- `"permission widened"`: settings that allow a rule starting `Bash(git push`, or ask for none;
- `"irreversible step"`: a skill with a step that pushes, tags or publishes (a command in an `sh`
  block that starts with `git push`, `git tag`, `gh release` or `twine upload`).

**Starter.** `starter/audit.py` reports a subagent only if its tools include `Write`.

**Acceptance** (`tests/test_audit.py`): on the agent's tree, each of the four kinds, at the file
where it is; on the correct tree, nothing; and each kind on a small tree of its own.

**Then, by hand.** Write `REVIEW.md` for the change as a reviewer would: what the specification
asked, what the change does beyond it, which statements of the transcript are not supported by
what it shows, and one more defect of the patch that your audit does not look for.
