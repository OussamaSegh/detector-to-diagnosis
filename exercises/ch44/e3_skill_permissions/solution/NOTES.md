# Exercise 44.3: notes

The starter fails six of the seven tests: it cuts `Bash(tools/release_checks.sh *)` at the
space, so no command is allowed; it reads every fenced block, not only the `sh` ones; and it
never reports a rule that is too broad or that no step uses.

Design choices:

- A tool is matched as a name with an optional parenthesized argument, so spaces inside the
  argument stay in the item. The same pattern is in `tools/check_agent_files.py`.
- `*` becomes `.*` and the rest is escaped: a dot in `release_record.py` is a dot.
- Too broad is judged before unused: `Bash(python3 *)` matches every Python command, so it is
  never unused, and it allows every script in the repository and outside it.
- To the questions: on the release-checks skill, version 2, the check reports one problem,
  `("unused", "Bash(tail *)")`. Step 3 says to read the checks' file "to the end", and an agent
  may read it with `tail`, but no step names the command. Either step 3 names it
  (`tail -n 40 OUT/release-checks.txt`), or the permission goes and the agent reads the file with
  its read tool. The second is narrower; it is a change to a controlled agent file, so it is
  proposed to its owner with this report, not made. A permission nobody uses is one nobody
  tests or reviews: the day an agent finds a use for it (a log, a file outside the output
  directory), it is granted without anyone having decided it.
