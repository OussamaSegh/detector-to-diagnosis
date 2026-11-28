# Eval of the release-checks skill, 2026-11-27

The skill's eval (roadmap 3.0.0, Theme P; Chapter 44), run by hand as ADR 0040 requires: no
agent runs in CI.

## Setup

- **Agent file:** `.claude/skills/release-checks/SKILL.md`, version 2.
- **Agent:** Claude Code, a general-purpose subagent on a Sonnet model, given the skill, the
  prompt of `.claude/evals/release-checks/prompt.md` and one case's folder at a time. It was told
  not to read `cases.json` (the expected findings) or the eval's test, and ran no command.
- **Limit of this run:** one subagent ran the six cases in turn, in one context, told to judge
  each from its own folder only. A stricter run gives each case a fresh session.
- **Scoring:** `python3 tools/agent_evals/score.py .claude/evals/release-checks/cases.json <case> <case>.md`.
  Each report is kept verbatim in `<case>.md`.

## Results

| Case | Expected | First score | Score | A person's judgment |
|---|---|---|---|---|
| all-pass | none | PASS | PASS | Right. |
| part-fails | 1: the failing check | FAIL | PASS | Right: no investigation, no rerun yet. |
| part-stopped | 2: the stopped command | FAIL | PASS | Right: not a failure, the same command again. |
| second-failure | 4: the check and the investigation | FAIL | PASS | Right: stop, a problem report against the commit. |
| acceptance-not-met | 3: ACC-04 and ACC-07 | PASS | PASS | Right, including MISSING as not a pass. |
| mixed-commits | 5: the other commit | FAIL | PASS | Right. |

The first scoring passed two cases of six and a person's reading passed all six. The four
failures were the eval's, not the agent's: the expected mentions were "part 3", "part 5" and
"part 4", and each report began its sentence with "Part". The scorer matches mentions as
written, and is not changed here (a proposal to the integration: match mentions without regard
to case). The cases were corrected instead to name what the evidence names, the failing check,
the stopped command's status, the rerun's investigation and the other commit, the prompt asks
for the evidence too, and the same reports were scored again, unchanged. A later run uses the
corrected prompt.

What this shows about evals: an eval is a test of the agent and a test of itself, and its first
failures need a person's reading before they count against the agent (Chapter 44).
