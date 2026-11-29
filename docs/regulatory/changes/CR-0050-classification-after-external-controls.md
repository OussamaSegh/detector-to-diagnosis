# CR-0050: The safety classification after the controls outside the software

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-29, by the software lead (roadmap 3.0.0, the classification review that CR-0047 left open) |
| Source | improvement: the question recorded by CR-0047, whether the serious hazard H-18, to which class B items contribute, makes any of them class C |
| Decision | approved, 2026-11-29, by the coordinator under the software lead's standing delegation (2026-11-23) |
| Commits | e50e9c8 |

## Description

The risk file states, for every hazard, the severity of its harm after the risk controls outside
the software system (`severity_external`, IEC 62304 4.3) beside the severity it had already, and
the shipped software items whose failure can contribute to it (`items`). `tools/check_risk.py`
(test `docs.risk`) then checks the classification against the risk file, not only against the
preliminary hazards:

1. the preliminary hazard's severity in `software-items.json` is the worst `severity_external` of
   the hazards that refine it (it was the worst `severity`);
2. `severity_external` is on the scale and at most `severity`; where it is lower, the hazard's
   `external_controls` say which controls outside the software lower it and why they apply, and
   name no risk control of the risk file (`RC-nn`), which are the software's own;
3. every item a hazard names contributes to its preliminary hazard, is shipped, and has at least
   the class that `severity_external` implies: a hazard that is serious after the external
   controls fails the check unless every item it names is class C;
4. a hazard names no item only if no shipped item contributes to its preliminary hazard.

H-18, the partial scan of CR-0047, refines HZ-1 (coincidences lost without notice) instead of
HZ-5. Its severity stays S3; its severity after the external controls is S2, for the reasons its
`external_controls` give and the classification review in the architecture description repeats.
The hazards of Chapters 15 to 35 were rated with the external controls in view, so their
`severity_external` equals their `severity`; their `items` are, conservatively, every shipped item
that contributes to their preliminary hazard.

## Reason

CR-0047 rated the partial scan serious (S3). The risk file allowed a hazard no worse than the
preliminary hazard it refines, and HZ-1 is non-serious, so H-18 was put under HZ-5, which no
server item carries. The classification of merger, service, readout and output (class B) then no
longer followed from the risk file: a serious hazard of the server had no item, and the check
passed. Without this change either the classification is unsupported (the items should be C) or
the reasoning that keeps them B is not written where the check and a reviewer can see it.

## Impact analysis

### Requirements

None added, changed or withdrawn.

### Software items and safety class

No item's class changes: merger, service, readout and output stay class B, and the system stays
class B. The classification review of release 3.0.0 (architecture description, section 4) records
why, which external controls are counted and why RC-59 to RC-61 are not, and what would make the
items class C.

### Risk

H-18 moves from HZ-5 to HZ-1; its severity, probabilities, controls and residual risk do not change.
HZ-1 stays non-serious and HZ-5 serious (H-15 and H-16). Every hazard gains `items` and
`severity_external`.

### SOUP

None.

### Interfaces and data formats

None. The risk file's schema gains three fields (`items`, `severity_external`,
`external_controls`); the risk file is not an interface of the product.

### Documents

The risk file (`hazards.json`); the architecture description (draft version 31, which now also
covers this change); the risk management plan, version 4 (draft); Chapter 42 of the book, which
teaches the decision as a worked judgment call.

### Regulatory

The change alters no intended use and no safety-relevant function. A manufacturer would treat a
classification decision like this one as part of the design history file and expect a notified
body to challenge it; the Opus review of release 3.0.0 is asked to challenge it.

## Verification

`tools.check_risk` (`tools/test_check_risk.py`, its cases include
`Classification.test_a_hazard_serious_after_external_controls_needs_class_c`,
`Classification.test_external_controls_that_name_a_software_risk_control_fail` and
`Classification.test_a_hazard_that_names_no_item_while_an_item_carries_its_preliminary_fails`);
`docs.risk` and `architecture.items` on the repository; with H-18's `severity_external` set to S3,
`docs.risk` fails on merger, service, readout and output (checked by hand, not committed).

## Decision

Approved on 2026-11-29 by the coordinator, in writing at 19:49 UTC, under the software lead's
standing delegation of 2026-11-23 ("I am the customer, you are the planner and builder, you
approve and decide"): keep every item class B, refine H-18 under HZ-1 and make `docs.risk`
compare the severity after the external controls. Conditions: the 3.0.0 classification review
states the rationale explicitly (which external controls, why they apply to a partial scan, why
RC-59 to RC-61 are not counted); the check fails when a hazard is serious after the external
controls and an item it names is not class C; the book teaches the decision as a worked judgment
call, including what would force class C; the Opus review of release 3.0.0 challenges the
rationale.
