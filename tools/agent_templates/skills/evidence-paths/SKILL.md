---
name: evidence-paths
description: Checks that a release's evidence names no absolute path of the machine that wrote it, and reports the files to fix. Use it before a release record is written.
allowed-tools: Read Grep Bash(python3 tools/evidence_paths.py *)
version: 1
owner: software lead
---

Every step is a command a person could run. Stop at the first step that fails and report it.

1. **Check.** Run

   ```sh
   python3 tools/evidence_paths.py check .
   ```

   It prints the number of problems and, for each, the file and the path it names.
2. **Report.** For each problem, read the file and give the line. Do not fix the files: the
   fix (`python3 tools/evidence_paths.py fix DIR`) rewrites evidence, which a person runs and
   reviews.

## Document history

| Version | Change |
|---|---|
| 1 | First version (Appendix C, roadmap 3.0.0). |
