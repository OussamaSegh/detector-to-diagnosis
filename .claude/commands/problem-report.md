---
description: Opens a problem report with the next free number for a defect found while working, and drafts its description for a person's evaluation. Use it whenever a defect, a failed check or a wrong record is found.
argument-hint: <title of the problem>
allowed-tools: Read Grep Glob Bash(python3 tools/new_record.py *) Bash(python3 tools/anomalies.py *)
disable-model-invocation: true
version: 1
owner: software lead
---

Open problem report "$ARGUMENTS". A report records what is known; it does not judge safety for
the person who must.

1. **Open it.** Run

   ```sh
   python3 tools/new_record.py . pr "$ARGUMENTS" --item ITEM --found "HOW"
   ```

   with ITEM the software item it concerns (`docs/architecture/software-items.json`) and HOW what
   found it: the check, the run or the review, with the commit. It prints the report's ID.
2. **Describe it.** In `docs/regulatory/problem-reports.json`, replace the new report's
   description with what happens, where and the evidence (a file, a test, a log line), and
   "affects" with the released versions that contain the defect, from `CHANGELOG.md`, or `[]`.
   Write only what you read or ran.
3. **Leave the judgment.** Do not set `safety_relevant`, its rationale or the decision. They stay
   TODO(record), so `python3 tools/anomalies.py . --check` fails until a person evaluates the
   report; that failure is expected, and you report it.
4. **Hand over.** Report the ID, the evidence and the open fields to the software lead.

## Document history

| Version | Change |
|---|---|
| 1 | First version (roadmap 3.0.0, Theme P). |
