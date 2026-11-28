# Exercise 44.1: notes

The starter fails six of the seven tests: it misses `git push -f`, `git -C ../x push`, a `+`
refspec, `rm -fr` and `rm -r -f`, refuses a commit message that mentions `--force` and a file
whose name contains `.env`, and lets bad input escape as an exception (status 1, so the agent's
command runs).

Design choices:

- Words, not substrings. `shlex` reads quotes as the shell does, so a quoted message is one word
  and cannot trigger a rule; splitting at `&&`, `||`, `;` and `|` first finds the second command
  of `cd x && rm -rf y`.
- Fail closed. Claude Code blocks a call only on exit status 2; a hook that crashes reports an
  error and the call runs. Every path through `main` that cannot read the event returns 2.
- Each refusal names its rule, so the agent (and the person reading the session) sees why, and
  does not learn to rephrase the command until it passes.
- To the questions: MiniDAQ's own hook (`tools/hooks/agent_command.py`) allows `rm -rf` inside
  the repository and the temporary directories, since a build directory is removed that way
  every day; it refuses writes outside them instead. A guard that refuses ordinary work is
  switched off. `git push origin +main` is refused here; `sh -c "git push --force"`,
  `eval "$X"` or a script that pushes are not seen by either hook: the command is built at run
  time. The settings' deny rules, the session's isolation and the review are the controls; a
  hook is a guard against mistakes, not a sandbox.
