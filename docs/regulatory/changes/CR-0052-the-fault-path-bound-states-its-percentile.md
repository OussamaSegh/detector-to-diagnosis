# CR-0052: The fault path's time bound states its percentile

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-30, by the software lead |
| Source | problem report MDQ-PR-120 |
| Decision | approved, 2026-11-30, by the coordinator under the software lead's standing delegation (2026-11-23) |
| Commits | e85dfab |

## Description

SRS-CTL-011 states the bound its test verifies: when a port signals a fault, the service enters
the fault state within 5 ms of the report for 99% of reports and within 100 ms for every report;
within one monitor period otherwise, as before.

## Reason

The requirement bounded every report by 5 ms; the test, and Chapter 43, verify the 99th
percentile and a 100 ms maximum (MDQ-PR-120). Tightening the test to every report would make a
timing test fail under ThreadSanitizer and a loaded CI machine without a defect in the code
(CAPA-0001).

## Impact analysis

### Requirements

SRS-CTL-011 changed (SRS version 46). Its verification is repeated by the same test.

### Software items and safety class

None.

### Risk

None: the bound is not a risk control's parameter, and every signalled fault still ends the run.

### SOUP

None.

### Interfaces and data formats

None.

### Documents

The SRS, version 46.

### Regulatory

None.

## Verification

`AcquisitionService.ASignalledFaultStopsTheRunWithoutWaitingForThePoll`; `docs.srs`,
`docs.baseline` and the trace matrix.

## Decision

Approved on 2026-11-30 by the coordinator, in writing at 00:06 UTC, under the software lead's
standing delegation of 2026-11-23: state what is verified rather than tighten a timing test.
