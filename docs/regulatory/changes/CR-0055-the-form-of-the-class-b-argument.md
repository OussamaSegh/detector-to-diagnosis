# CR-0055: The form of the class B argument for the partial scan

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-12-04, by the independent review of release 3.0.0, which CR-0050 and CR-0051 asked to challenge their rationale |
| Source | problem report MDQ-PR-133 |
| Decision | approved, 2026-12-04, by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing at 13:48 UTC |
| Commits | d90b670 |

## Description

The risk file, the architecture description's classification review and Chapter 42 say which
question of IEC 62304 4.3 the class B argument for H-18 answers. The criteria of the risk file
say what a `severity_external` below the severity stands for: the severity of the harm when the
controls outside the software work, with the worse harm still possible when they fail. H-18's
`external_controls` say that its S2 is a repeated scan or a delayed diagnosis that is corrected,
that the wrong diagnosis (S3) stays possible when the reader misses the band, that no evidence
of how often readers miss it is on file, and what a manufacturer should expect of a notified
body. No class, severity, probability, risk control, requirement or tool changes. A correction
after release 3.0.0, which stays the final version.

## Reason

IEC 62304 4.3 asks first whether the software system can contribute to a hazardous situation
whose risk is unacceptable after the risk controls outside it, and then, where it can, how
severe the possible harm is: a non-serious injury gives class B, death or a serious injury
class C. External controls enter the first question, where they lower a probability. CR-0050
paraphrased the rule as the severity of the harm after the external controls, and CR-0051 then
wrote that the controls credited for H-18 do not make the harm less severe, only detectable. The
record contradicts itself: a field says S2 because of controls that, by the same entry, do not
change the severity. The check of CR-0050 enforces the field, so it passes. A reviewer who
follows the standard's two questions finds a serious possible harm, class B items that
contribute to it, and no stated probability that would make the risk acceptable.

Three corrections were possible. Class C for the server process, which nothing segregates, is
what a strict reading gives. A probability after the external controls as a field of the risk
file, with its check, would put the argument in the standard's form, and needs evidence of how
often a reader misses the band, which MiniDAQ does not have. The third, chosen here, keeps the
decision of CR-0050 and CR-0051 and makes the record say what it rests on and where it is weak.
MiniDAQ is a teaching project and 3.0.0 is its final version; the first two are named as what a
manufacturer should expect.

## Impact analysis

### Requirements

None added, changed or withdrawn.

### Software items and safety class

No class changes: merger, service, readout and output stay class B, and the system class B.

### Risk

H-18: `external_controls` extended; severities, probabilities and controls unchanged. The
criteria's description of `severity_external` extended. No other hazard changes.

### SOUP

None.

### Interfaces and data formats

None.

### Documents

The risk file (`hazards.json`); the architecture description, version 34; Chapter 42; the
errata (E-042).

### Regulatory

The classification stands as a teaching choice with its weakness stated. For a real device
this would be a finding against the classification: the manufacturer would bring reader
evidence, classify the server process as C, or segregate the node merge so that the items of
H-18 can be classified apart.

## Verification

`docs.risk` (`tools/check_risk.py`), whose cases
`Classification.test_a_hazard_serious_after_external_controls_needs_class_c` and
`Classification.test_external_controls_that_name_a_software_risk_control_fail` hold for the
new text; `architecture.items`; `docs.design_file`; `docs.changes`; the book's checks.

## Decision

Approved on 2026-12-04 at 13:48 UTC by the coordinator, under the software lead's standing
delegation of 2026-11-15 and 2026-11-23, as a correction after release 3.0.0: keep class B and
state the form and the limit of the argument; 3.0.0 stays the final version.
