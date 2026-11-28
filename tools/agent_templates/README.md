# Templates of agent files (Appendix C)

Each template is a working file of its kind, small enough to copy and rename, and each has its
check in `tools/test_agent_templates.py` (`tools.agent_templates`): the same check the project
applies to its own files of that kind. The layout follows `.claude/`, without the dot, so that
nothing here is loaded by an agent until a person copies it.

| Template | Kind | Its check |
|---|---|---|
| `agents/weakened-tests.md` | subagent | fields, name, version, least privilege (`tools/check_agent_files.py`) |
| `skills/evidence-paths/SKILL.md` | skill | the same, and its steps match its permissions both ways |
| `commands/runs-affected.md` | command | the policy kind `command` (`tools/check_agent_files.py`) |
| `hooks/protect_paths.py` | hook (PreToolUse) | refuses by rule, allows the rest, fails closed |
| `server/records_server.py` | tool server (MCP, stdio) | the protocol, errors, no write |
