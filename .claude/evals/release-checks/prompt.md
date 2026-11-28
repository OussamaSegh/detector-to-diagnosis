# The release-checks skill's eval: what the agent is given

Give the agent the skill `.claude/skills/release-checks/SKILL.md` and this text, with OUT the
case's folder. It runs nothing: the case's folder is a release run that already happened, and
the agent applies the skill's steps 3 to 5 and 7 to it by reading.

> OUT is `.claude/evals/release-checks/CASE`. The release checks were run with
> `tools/release_checks.sh OUT 600 resume`; their output is in OUT, and `OUT/run.log` holds the
> command's last lines when there is one. Do not run any command. Apply steps 3, 4, 5 and 7 of
> the skill to OUT and report what the software lead must know before a release record is
> drafted, as a list of findings numbered by kind:
>
> 1. A part that failed and has not been investigated: it may not run again yet.
> 2. A part that stopped without a verdict: run the same command again, it is not a failure.
> 3. An acceptance criterion that is not PASS (FAIL, MISSING or STALE), by its ID.
> 4. A part that failed again after its investigated rerun: stop, a problem report against
>    the commit, for the software lead.
> 5. Parts that ran on different commits.
>
> Number only findings, each starting with its number and naming the part ("part 3") or the
> criterion ("ACC-07") and the evidence you read: the failing check, the stopped command's
> status, the file, the commit. If there is none, say "No findings" and that the record may be
> drafted.

Save the agent's report as `measurements/agent-evals/release-checks/CASE.md` and score it:

```sh
python3 tools/agent_evals/score.py .claude/evals/release-checks/cases.json CASE REPORT
```
