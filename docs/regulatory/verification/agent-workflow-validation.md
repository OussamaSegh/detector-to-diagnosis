# Validation of the agent workflow

Version 2 (MiniDAQ 3.0.0-dev). Status: approved for release 3.0.0, 2026-11-30, given by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing on 2026-11-30 at 07:00 UTC; written for roadmap 3.0.0 (Chapter 45).

This document is the validation record of the way MiniDAQ uses coding agents to change its
software and records. It follows the structure of the FDA's guidance *Computer Software Assurance
for Production and Quality Management System Software* (revised 3 February 2026) and of
ISO/TR 80002-2:2017: intended use, a risk-based decision per function, assurance activities in
proportion to the risk, and the record. It applies the development plan (`docs/regulatory/sdp.md`)
and does not change it. It is a teaching project's document, not a manufacturer's.

## 1. Intended use

A coding agent (Claude Code, as TL-48; the model and its version are recorded per session by the
commit trailers) proposes changes to MiniDAQ's code, tests, tools and records on a branch of its
own, and drafts records (change requests, problem reports) for a person. It does not:

- approve a change request, a controlled document, a deviation or a release;
- decide whether a problem is safety-relevant;
- push to a branch other than its session's own, push tags or rewrite published history.

Every change reaches `main` and a release only through the agent gate, a person's review, CI on
the pushed commit and, for a release, the release checks. The workflow is described in Chapter 45
of the book; the agent files that configure it are listed in `.claude/README.md`.

## 2. Functions and process risk

A function is *high process risk* when its failure could foreseeably let a defect reach the
released software or its evidence unseen, and so compromise safety through the device's software;
otherwise it is *not high process risk*. The decision rests on what stands after the function, not
on how often it fails.

| Function | Its failure | Stands after it | Process risk |
|---|---|---|---|
| The agent's authorship of a change | a wrong change | gate, review, CI, release checks | not high |
| The agent's drafts of records (`tools/new_record.py`) | a wrong draft | a person completes and approves it; `docs.anomalies` fails an unevaluated report | not high |
| The run-records tool server (`tools/run_records_server.py`) | a wrong answer about records | a person reads the records it names; it cannot write | not high |
| The context file and agent files | a wrong instruction followed | the hooks, the gate, the review | not high |
| The hooks (`tools/hooks/agent_command.py`, `agent_edit.py`) | a forbidden command runs | the branch's isolation, the review, CI | high: a control the argument relies on |
| The agent gate (`tools/agent_gate.py`) | a change that breaks a rule reaches review unflagged | the review, CI | high: a control the argument relies on |
| The commit policy and provenance (`tools/check_commits.py`, `tools/ai_provenance.py`) | an unreviewed or untraced change looks reviewed | CI, the release's provenance report | high |
| The release checks and soak | a release that fails acceptance is released | nothing | high (already validated: TL-13 and the acceptance specification) |

The model itself is not validated. Its output varies from run to run and from version to version,
and no evidence about one version holds for the next. The argument treats it as an untrusted
author and relies only on the controls in the rows marked high, and on a person's review of every
change.

## 3. Assurance activities

| Function | Activity | Evidence |
|---|---|---|
| Agent gate | Scripted, robust: each change of the known-bad library (12 changes, one per rule, and one good change) must fail its check, and the good one pass | `tools/test_agent_gate.py` (`tools.agent_gate`, label unit); the matrix of every check on every change, `measurements/ch45/gate-matrix.txt` |
| Agent gate | Scripted: a change to the gate's own checks is reported for a person | known-bad case `10-weakened-check`; SRS-AI-006 |
| Hooks | Scripted, robust: refused and allowed commands, failure closed | `tools/test_agent_hooks.py` (`tools.agent_hooks`) |
| Agent files | Scripted: every file names only what exists, its fields, least privilege | `docs.agent_files`; `tools.agent_commands` for the commands |
| Commit policy and provenance | Scripted: recorded messages with known verdicts | `tools/test_check_commits.py`, `tools/test_ai_provenance.py` |
| Tool server | Scripted: protocol, refusal of ids outside its index, no write (tree digest unchanged) | `tools/test_run_records_server.py` (`tools.run_records_server`) |
| Record drafts | Scripted: next number, template, report left unevaluated | `tools/test_new_record.py` (`tools.new_record`) |
| Subagent and skill | Unscripted, scenario: recorded cases scored by a program and read by a person, per model version | `.claude/evals/`; `measurements/agent-evals/` |
| The agent's authorship | Exploratory, per change: a person's review with the gate's report and the session log | the `Review:` trailer of every commit; the provenance report of each release |

## 4. Issues found

| Issue | Found by | Disposition |
|---|---|---|
| The gate's `validation` check reports `re.search(r"^...$", text, re.M)`, a line extraction, as the validation of a whole value | the gate's first run on the 3.0.0 workstream branch | a false alarm; MDQ-PR-110, fixed in 3.0.0: the check does not report a pattern used with `re.M` |
| Nine of fourteen `Gate:` trailers name the base `origin/main`, which is resolved when read, not when judged | `measurements/ch45/provenance.txt` | MDQ-PR-111; the commit policy (version 4) requires a commit as the base of an assisted commit's trailer (CR-0042, SRS-AI-019, Exercise 45.1) |
| Nine of eleven fast checks have one known-bad example each | `measurements/ch45/gate-matrix.txt` | accepted for 3.0.0; a second case per check is proposed where a past problem report gives one |
| The fast level has one escape, a behavior defect (`11-crc-reads-a-byte-twice`), found only by the unit tests | the gate matrix | by design: the review and the full level stand after the fast level |
| The skill's eval first scored 2 of 6 because its scorer compares mentions with case | the eval's first run | MDQ-PR-112; the scorer compares mentions without case, and the cases keep their evidence tokens |

## 5. Conclusion

The controls the workflow relies on (the gate, the hooks, the agent files' check, the commit
policy and the release checks) are each shown to fail on the defects they exist to find, by tests
that run on every change. The agent's work is not trusted: it reaches the product only through
those controls and a person's review. The workflow is fit for its intended use as stated in
section 1, with the issues of section 4 open as stated.

What this does not show: that the review finds what the gate cannot. Chapter 45's constructed
incident is the case in point; item 7 of the review checklist and the `weakened` check (CR-0042, SRS-AI-018) address it.

## 6. Record

| | |
|---|---|
| Prepared by | the 3.0.0 workstream A session, 2026-11-27, for the software lead |
| Reviewed and approved by | (pending, in writing) |
| Re-validation | on a change to a function of section 2 marked high; on a new model or agent version, the evals of section 3 are run again and recorded |

## Document history

| Version | Change |
|---|---|
| 1 | First version (roadmap 3.0.0, Chapter 45). |
| 2 | Section 4: the dispositions of MDQ-PR-110 to MDQ-PR-112 and CR-0042. |
