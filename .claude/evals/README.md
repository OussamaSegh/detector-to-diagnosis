# Evals of the agent files

An eval is a set of recorded inputs, each with the findings an agent file must produce from it
(roadmap 3.0.0, Theme P; Chapter 44). No agent runs in CI (ADR 0040): a person runs each case
with the agent, keeps the report verbatim, and scores it with `tools/agent_evals/score.py`. The
reports and their scores are evidence for the version of the agent file they ran, kept in
`measurements/agent-evals/`, and a new version of the file is evaluated again before release.

| Agent file | Cases | Prompt | Evidence |
|---|---|---|---|
| `.claude/agents/trace-review.md` | `tools/agent_evals/trace-review/cases.json` | the case's patch (`score.py --prompt`) | `measurements/agent-evals/trace-review/` |
| `.claude/skills/release-checks/SKILL.md` | `.claude/evals/release-checks/cases.json` | `.claude/evals/release-checks/prompt.md` | `measurements/agent-evals/release-checks/` |

`tools/test_agent_eval_cases.py` checks that every case's input exists, that its expected
findings use the numbers its prompt defines, and that the scorer passes a report that has them
and fails one that misses one. It checks the eval, not the agent.
