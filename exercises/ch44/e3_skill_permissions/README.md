# Exercise 44.3 (M): A skill's steps and its permissions

**Goal.** Check that a skill may run exactly the commands its steps name: no step needs a
command the skill is not allowed (the agent would stop to ask, or someone widens the permission
to make it stop asking), and no permission is there that no step uses (a privilege nobody
reviews). A skill is a procedure the team already trusts; its permissions are part of it.

**Time.** 2 hours.

**What to write** (`skillperm.py`), for the text of a `SKILL.md`:
- `allowed(text)`: the tools of its frontmatter's `allowed-tools` field, a space- or
  comma-separated list such as `Read Bash(tools/release_checks.sh *) Bash(tail *)`. A tool with
  arguments is one item even if they hold spaces.
- `commands(text)`: the commands of its fenced `sh` blocks in the body, one per non-empty line
  that is not a comment, with surrounding blanks removed.
- `matches(rule, command)`: a rule `Bash(PATTERN)` matches a command when PATTERN, with `*`
  standing for any text, matches the whole command.
- `problems(text)`: a list of `(kind, item)`, in the order found:
  - `("not allowed", command)` for a command that no Bash rule matches;
  - `("too broad", rule)` for `Bash`, `Bash(*)`, or a rule whose pattern is an interpreter
    (`python3`, `python`, `sh`, `bash`, `env`) followed by ` *`;
  - `("unused", rule)` for a Bash rule that matches no command and is not too broad.
  Other tools (`Read`, `Grep`, `Glob`) are not judged here.

**Starter.** `starter/skillperm.py` splits `allowed-tools` at every space, which cuts
`Bash(tools/release_checks.sh *)` in two, and reports only commands that are not allowed.

**Acceptance** (`tests/test_skillperm.py`): the parsing of tools and commands; matching with `*`;
each kind of problem on small skills; and on a frozen copy of MiniDAQ's release-checks skill,
version 2 (`tests/release-checks-v2.md`), exactly one problem.

**Then, by hand.**
1. Which problem does your check report on the release-checks skill, version 2? Is it a defect of
   the skill, and what would you propose to its owner?
2. Why is a permission nobody uses a risk, when the agent following the skill never uses it?
