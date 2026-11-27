# Exercise 44.1 (E): A hook that fails closed

**Goal.** Write the check an agent runs before each shell command: it reads the hook's JSON on
standard input and refuses, with exit status 2 and the rule on standard error, a forced push, a
recursive forced removal, and a read of a secrets file. A guardrail must not depend on the
agent's judgment, and it must not depend on the agent's spelling either.

**Time.** 1 hour.

**What to write** (`guard.py`):
- `decide(event)`: `(status, message)` for one hook event, a dict with `tool_name` and
  `tool_input`. A tool other than `Bash` is allowed: `(0, "")`. A Bash command is split into its
  simple commands at `&&`, `||`, `;` and `|`, each split into words as the shell would
  (`shlex.split`), and refused, `(2, reason)`, if one of them
  - is `git push` (also `git -C DIR push`) with `--force`, `--force-with-lease`, `-f` (alone or
    among other short options) or a refspec that starts with `+`;
  - is `rm` with both a recursive option (`-r`, `-R`, `--recursive`) and a forcing one (`-f`,
    `--force`), in any order or combination (`-rf`, `-fr`, `-r -f`);
  - names a secrets file as a word: `.env`, `.env.NAME`, or a path under `~/.ssh/`.
  Quoted text is one word: `git commit -m "never push --force"` is allowed.
- `main(stdin_text)`: the exit status for the hook's input, printing the reason on standard
  error. Input that is not JSON, or a Bash event without a command, is refused with status 2:
  a hook that crashes lets the command run.

**Starter.** `starter/guard.py` looks for the substrings `git push --force`, `rm -rf` and `.env`
in the whole command, and lets an exception escape on bad input.

**Acceptance** (`tests/test_guard.py`): every refused form above is refused and names its rule;
`git push origin feature`, a commit message that mentions `--force`, `rm -r build`, `cat
docs/environment.md` and an `Edit` event are allowed; bad JSON and a missing command give 2.

**Then, by hand.**
1. Read `tools/hooks/agent_command.py`. Which command that your guard refuses would it allow, and
   why is that the project's choice?
2. Name a command that refuses nothing in your guard and still forces a push. What stops it?
