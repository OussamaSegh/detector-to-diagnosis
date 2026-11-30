# CR-0051: The intended use excludes quantitative decisions

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-30, by the software lead (the review of the 3.0.0 release candidate challenged CR-0050) |
| Source | improvement: the independent review of the release candidate, Parts IX to XII, its challenge to the classification of CR-0050 |
| Decision | approved, 2026-11-30, by the coordinator under the software lead's standing delegation (2026-11-23) |
| Commits | e85dfab |

## Description

The intended use states that quantitative decisions taken from a number computed on the image
(an uptake ratio or a Centiloid value compared with a threshold that changes a diagnosis or a
treatment) are outside MiniDAQ's intended purpose, as an assumption the software lead owns, and
that the classification rests on it. H-18's `external_controls` say that the controls outside the
software act on the detectability of a partial scan, not on the size of its harm, and cover a
node that drops out and recovers, which the daily quality control does not catch. The
classification review of 3.0.0 and Chapter 42 say the same and name a quantitative claim as the
first thing that would make the server process class C.

## Reason

CR-0050 kept merger, service, readout and output class B and named quantitative use as a
condition for class C, while the intended use named the evaluation of cognitive impairment,
which is often read quantitatively, and excluded nothing. The class B argument rested on the
risk file's prose instead of a controlled statement of intended use. The review also showed
that an intermittent node passes the daily quality control and that nothing outside the
software bounds the fraction such a node loses.

## Impact analysis

### Requirements

None added, changed or withdrawn.

### Software items and safety class

No class changes. The classification's basis is now the intended use (version 5) and the
detectability of the band, stated in the risk file and the architecture description.

### Risk

H-18: `external_controls` rewritten; severities, probabilities and controls unchanged. No other
hazard changes. The intended use narrows the claims, which removes no control.

### SOUP

None.

### Interfaces and data formats

None.

### Documents

The intended use, version 5 (draft); the risk file; the architecture description, version 33
(draft); Chapter 42.

### Regulatory

The change narrows the intended purpose: a product built on this file could not claim
quantitative decisions without a new classification at class C, and for a real device a change
of intended purpose is a significant change for its notified body. MiniDAQ is a learning project
and makes no claim.

## Verification

`docs.risk` (`tools/check_risk.py`, whose case
`Classification.test_external_controls_that_name_a_software_risk_control_fail` still holds for
the new text); `docs.design_file`; the book's checks.

## Decision

Approved on 2026-11-30 by the coordinator, in writing at 00:06 UTC, under the software lead's
standing delegation of 2026-11-23 ("I am the customer, you are the planner and builder, you
approve and decide"): option A of the integration thread, narrow the intended use and keep every
item class B, rather than class C for the server process.
