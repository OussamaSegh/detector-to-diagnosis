---
description: Starts a change request with the next free number and drafts its impact analysis for the software lead. Use it when a change touches a requirement, a risk control, a safety class, a SOUP item, an interface or a data format.
argument-hint: <title of the change>
allowed-tools: Read Grep Glob Bash(python3 tools/new_record.py *) Bash(python3 tools/check_changes.py *)
disable-model-invocation: true
version: 1
owner: software lead
---

Start change request "$ARGUMENTS". Every step is a command a person could run; the decision is
the software lead's, never yours.

1. **Number and template.** Run

   ```sh
   python3 tools/new_record.py . cr "$ARGUMENTS" --source "SOURCE"
   ```

   with SOURCE the problem report, CAPA, requirement or roadmap item that asks for the change.
   It prints the new file's path. If it refuses because the title exists, stop and say which
   request has it.
2. **Draft the sections.** Read `docs/regulatory/changes/template.md` for what each section asks,
   then replace each section's template text in the new file with the analysis of this change:
   the requirements by ID (`docs/regulatory/srs.md`), the items and their class
   (`docs/architecture/software-items.json`), the hazards and risk controls by ID
   (`docs/regulatory/risk/hazards.json`), the SOUP, the interfaces, the documents and their new
   versions. Name only IDs and paths you have read; write "none" where nothing changes, and
   "TODO(record):" with your question where you do not know.
3. **Check.** Run `python3 tools/check_changes.py .` and correct what it reports.
4. **Hand over.** Leave Status "proposed" and Decision "pending". Report the path, the IDs it
   names and every TODO(record) line to the software lead, who decides. Do not implement the
   change before the request is approved in writing.

## Document history

| Version | Change |
|---|---|
| 1 | First version (roadmap 3.0.0, Theme P). |
