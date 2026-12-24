# CR-0058: The product build refuses the fsync policy none

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-12-24, by the fact check of the whole book that the author asked for |
| Source | problem report MDQ-PR-144; hazard H-03; risk control RC-09 |
| Decision | approved, 2026-12-24, by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing at 00:48 UTC |
| Commits | de1b02a0 |

## Description

With `output.fsync` set to `none`, the list-mode sink gives a file its final name without making
its data durable. The change follows the pattern of CR-0029:

1. A product build (`MINIDAQ_WITH_SIMULATOR` off) refuses `configure` with this policy, before
   anything starts, with a message that names the reason.
2. A development build still accepts it. The throughput measurements of Chapter 12 need it.
3. SRS-OUT-003 says what holds for each policy, and SRS-PLT-013 states the refusal.
4. RC-22's description names the diagnostics and the events, which CR-0044 lets an observer read.

A correction on main after release 3.0.0. No release, version or tag follows, and the 3.0.0
package keeps the old behavior.

## Reason

RC-09 says that a file gets its final name only after it is durable. For a site that sets `none`
it does not: after a power loss a short file can carry a final name. A control that a setting can
turn off is not inherent safety by design (ISO 14971, 7.1).

## Impact analysis

### Requirements

SRS-OUT-003 changed and SRS-PLT-013 added (SRS version 51). Verification repeated: both, and
SRS-PLT-012, SRS-CTL and SRS-CFG through the whole unit suite and the system tests.

### Software items and safety class

`service` gains the refusal, beside the one of the synthetic source. `output` and `config` do not
change. No class changes.

### Risk

- RC-09 (H-03) names SRS-PLT-013 too. It now holds for every configuration that the product
  accepts. The probability after control stays P1, which assumed this.
- RC-19 also uses SRS-OUT-003, for the rename that never replaces a file. No policy changes that.
- RC-22: its text is corrected, its purpose and its test are not. A dashboard's token still
  cannot stop a scan.
- New risk: a site that set `none` cannot configure a run until it changes the setting. The
  refusal comes before the patient is scanned and says what to change.

### SOUP

None.

### Interfaces and data formats

`none` stays valid in configuration schema 3.0, as `synthetic` does, and the product refuses it.
The schema's description says so. The list-mode format does not change.

### Documents

The SRS (version 51), the risk file, the architecture description (version 36), the schema's
description, the CHANGELOG, and Chapters 12, 14 and 17 of the book.

### Regulatory

The intended use does not change. The change makes a risk control hold in one more case. Not a
significant change.

## Verification

- `Product.test_the_product_refuses_the_fsync_policy_none`: on the product build the refusal, and
  that `close` and `interval` are accepted; on a development build the opposite for `none`.
- `AcquisitionService.OnlyTheProductRefusesTheFsyncPolicyNone`.
- `ListModeSink.MakesEachFileDurableBeforeItsFinalName` for `close` and `interval`, and
  `ListModeSink.CallsNoFsyncWithThePolicyNone`.
- The whole unit suite, and the product's own tests on the `product` preset.

## Decision

Approved on 2026-12-24 at 00:48 UTC by the coordinator, under the software lead's standing
delegation of 2026-11-15 and 2026-11-23, with the scope above. The software lead did not review
it in person. Closing MDQ-PR-144 waited for the full tests on this change.
