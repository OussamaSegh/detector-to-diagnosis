# CR-0056: The handover note out of the companion zip

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-12-07, by the author, who asked why the companion zip holds files a reader does not use |
| Source | requirement change |
| Decision | approved, 2026-12-07, by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing at 10:33 UTC |
| Commits | 20423db |

## Description

The companion zip (`tools/companion_zip.py`, CR-0049) leaves out `HANDOFF.md`, the project's
internal handover note, as it leaves out `book/` and `measurements/`. SRS-BLD-006 names the
file among the exclusions; `verify` reports it as excluded when a zip holds it; COMPANION.md
says that the note is not in the zip. Every other file stays: `.github/`, `docs/`, `.claude/`
and the agent files are read by exercises and tests.

## Reason

`HANDOFF.md` records the state of the project's work for the people and agents who continue it:
its rules, its open items, how its releases were made. A reader who unpacks the zip to build
MiniDAQ and do the exercises has no use for it, and no test or exercise reads it. Left in, it
is a file the reader opens and cannot place. A correction after release 3.0.0, which stays the
final version.

## Impact analysis

### Requirements

SRS-BLD-006 changed (SRS version 49): `HANDOFF.md` is excluded. SRS-BLD-007 unchanged.

### Software items and safety class

None: the companion zip tool is a tool (TL-71), not a software item of MiniDAQ.

### Risk

None.

### SOUP

None.

### Interfaces and data formats

None. The zip's layout is unchanged but for one file fewer.

### Documents

The SRS, version 49; COMPANION.md's template; HANDOFF.md.

### Regulatory

None.

## Verification

`tools.companion_zip` (`tools/test_companion_zip.py`):
`CompanionZip.test_book_and_measurements_left_out_unless_named` checks that the note is not in the
zip, and `test_verify_finds_each_defect` that `verify` reports a zip that holds it. The CI job
`companion` builds the zip twice and builds and tests the unpacked tree (SRS-BLD-007); the
download page's workflow makes and verifies the zip it lists.

## Decision

Approved on 2026-12-07 at 10:33 UTC by the coordinator, under the software lead's standing
delegation of 2026-11-15 and 2026-11-23: leave `HANDOFF.md` out of the zip, keep every other
file.
