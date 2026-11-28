---
description: Lists the recorded runs that a problem report's affected releases could have touched, from the run-records tool, for a person to judge. Use it in a complaint or problem investigation.
argument-hint: <problem report id, such as MDQ-PR-064>
allowed-tools: Read Bash(python3 tools/run_records_server.py *)
disable-model-invocation: true
version: 1
owner: software lead
---

List the runs that problem report "$ARGUMENTS" could have affected.

1. **Ask the records.** Run

   ```sh
   python3 tools/run_records_server.py . --call runs_affected_by '{"id": "$ARGUMENTS"}'
   ```

   It prints the releases the report affects, the runs recorded in those releases' folders, and
   the runs whose release is unknown.
2. **Report.** Give the runs as the tool printed them, and the runs of unknown release as a
   separate list. Do not decide whether a run was harmed: that is the investigation's question,
   for a person.

## Document history

| Version | Change |
|---|---|
| 1 | First version (Appendix C, roadmap 3.0.0). |
