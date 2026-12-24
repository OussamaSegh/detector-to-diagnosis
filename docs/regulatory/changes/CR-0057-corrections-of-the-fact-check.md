# CR-0057: Corrections of controlled documents found by the fact check

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-12-24, by the fact check of the whole book that the author asked for |
| Source | problem report MDQ-PR-142 |
| Decision | approved, 2026-12-24, by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing at 00:25 UTC, on the condition recorded under Decision |
| Commits | de1b02a0 |

## Description

Six controlled documents say what the code does and what the sources say: the requirements for
an observer's commands and an inspection record, the coding standard's form of a suppressed
region, the threat model's counts, the regulatory context's dated facts, the architecture
description's schema version, and the alignment note of the MDQ-L2 specification. No code
behavior, risk control or safety class changes. A correction after release 3.0.0, which stays
the final version.

## Reason

The fact check compared the documents with the code and with outside sources. A requirement that
names fewer commands than the server allows, or evidence that does not exist, is a finding in
any audit, and a reader copies the coding standard's example, which clang-tidy rejects.

## Impact analysis

### Requirements

- **SRS-SEC-003** (SRS version 50): an observer may also send `subscribe` and `unsubscribe`.
- **SRS-PLT-009**: the inspection record named `measurements/ch25/platform-check.txt`, which does
  not exist. No fact file of an installed platform is kept in the repository. That gap is now
  stated, and an installation closes it.
- **SRS-OUT-003** was proposed and is left out. See Decision.

### Software items and safety class

None: no code changes.

### Risk

None changes. RC-22 (roles) uses SRS-SEC-003. Its purpose, that a dashboard's token cannot stop
a scan, holds: both commands only read. CR-0044 assessed them with the observer role, and the
threat model's version 21 did so under T-09 and T-11. RC-22's description still says "the status
and nothing else"; MDQ-PR-144 records it.

### SOUP

None.

### Interfaces and data formats

None. The MDQ-L2 specification (version 2) corrects a note on alignment: records of 20 bytes
guarantee 8-byte alignment to the first block only. No byte of the format changes, and the
readers take records at 4-byte alignment.

### Documents

The SRS (version 50), the coding standard (13), the threat model (23), the regulatory context
(6), the architecture description (35) and the MDQ-L2 specification (2).

### Regulatory

The regulatory context is brought to December 2026. It keeps its "verify" marks.

## Verification

`docs.srs`, `docs.baseline`, the trace matrix and the documents' checks. `access.cpp` allows an
observer the six commands that SRS-SEC-003 names; `ControlServer.ObserversMayOnlyReadTheStatus`
covers the refusals. clang-tidy 18 reports "unmatched NOLINTEND" for the bare form.

## Decision

Approved on 2026-12-24 at 00:25 UTC by the coordinator, under the software lead's standing
delegation of 2026-11-15 and 2026-11-23. The software lead did not review it in person. The
approval asked for two checks first:

- **SRS-OUT-003, failed.** The proposal limited the requirement to the policies `close` and
  `interval`. RC-09 relies on the old wording: a file gets its final name only after it is
  durable. So the requirement stays as it is, and MDQ-PR-144 records that the code does not meet
  it with the policy `none`. No configuration that MiniDAQ ships selects `none`; the default is
  `close`.
- **SRS-SEC-003, passed.** CR-0044 and the threat model assessed an observer's subscription.
