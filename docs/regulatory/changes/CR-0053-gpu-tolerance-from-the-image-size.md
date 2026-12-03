# CR-0053: The GPU projector's single-precision tolerance follows the image size

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-12-03, by the integration thread |
| Source | problem report MDQ-PR-131 |
| Decision | approved, 2026-12-03, by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing at 21:31 UTC |
| Commits | 12bda47 |

## Description

SRS-REC-011 states the single-precision tolerance of the GPU projector as the worst case of the
roundings along a line: 2n × 2^−24^ (n × 1.19 × 10^−7^) relative to the largest value, for an image n pixels wide
(about 7.6 × 10^−6^ at 64 pixels and 1.5 × 10^−5^ at 128), instead of 10^−5^ for every geometry.
The double-precision tolerance, 10^−12^, and SRS-REC-012, which refers to SRS-REC-011's
tolerances, are unchanged in wording.

## Reason

`forward_line` adds two terms at each step, so a line across an image n pixels wide is a
single-precision sum of 2n roundings, each at most 2^−24^ relative. 10^−5^ bounds the worst case
only up to 64 pixels; at MiniDAQ's 128 pixels the worst case is 1.5 × 10^−5^ (MDQ-PR-131). The
requirement said "for every geometry", which a fixed number cannot hold. Left as it is, the
requirement claims a guarantee its own analysis (Chapter 48) does not support.

## Impact analysis

### Requirements

SRS-REC-011 changed (SRS version 47). SRS-REC-012 refers to it and takes its new tolerance.

### Software items and safety class

None: the GPU projector is in the reconstruction tool (`tools`), which has no class, and has never
run on a device (MDQ-PR-121).

### Risk

None: the tolerance is not a risk control's parameter, and no released image is made with the
GPU projector.

### SOUP

None.

### Interfaces and data formats

None.

### Documents

The SRS, version 47; Chapter 48 and its solutions.

### Regulatory

None.

## Verification

The tests of SRS-REC-011 and SRS-REC-012 compute the tolerance from each geometry's width:
`GpuProjectorOnTheCpu.ForwardIsTheCppProjectors` and `BackIsTheCppProjectorsAndTheAdjoint`
(and their device twins), and `test_recon_cuda.SameAsCpp` at 128 pixels; `docs.srs`,
`docs.baseline` and the trace matrix.

## Decision

Approved on 2026-12-03 at 21:31 UTC by the coordinator, under the software lead's standing
delegation of 2026-11-15 and 2026-11-23, with SRS version 47 for release 3.0.0.
