# CR-0054: The GPU projector's single-precision tolerance is its tests', not a worst case

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-12-04, by the independent review of release 3.0.0 |
| Source | problem report MDQ-PR-132 |
| Decision | approved, 2026-12-04, by the coordinator under the software lead's standing delegation (2026-11-15 and 2026-11-23), in writing at 13:48 UTC |
| Commits | d90b670 |

## Description

SRS-REC-011 keeps its single-precision tolerance, 2n × 2^−24^ relative to the largest value for
an image n pixels wide, and states it as what it is: the bound of the rounding of a line's 2n
additions, and the tolerance on the geometries and images of the requirement's tests. It no
longer says "the worst case" or "for every geometry", and it says that an image whose
neighbouring pixels differ by its full range can exceed the number. SRS-REC-012 refers to
SRS-REC-011 and is unchanged in wording. A correction after release 3.0.0, which stays the final
version: no new release is made for it.

## Reason

CR-0053 derived the number from the 2n additions of `forward_line` and called it the worst case.
`crossing` computes each step's fractional pixel in single precision too, so the two
interpolation weights of a step carry an error of a few times n × 2^−24^, and that error counts
in full where two neighbouring pixels differ by the image's range. The review of release 3.0.0
built such an image, of zeros and ones, against one line's rounded weights and ran the released
kernels in both precisions: 1.9 × 10^−5^ of the largest value at 128 pixels of 1.7 mm, 1.25 times
the tolerance, with no defect (`measurements/mdq-pr-132/`). No bound relative to the largest
value holds for every image, because the weights' error grows with the contrast between
neighbours and the largest value does not. Left as it is, the requirement claims a guarantee
that a correct implementation can fail, the defect MDQ-PR-131 was closed for.

## Impact analysis

### Requirements

SRS-REC-011 changed (SRS version 48). No test's tolerance changes.

### Software items and safety class

None: the GPU projector is in the reconstruction tool (`tools`), which has no class.

### Risk

None: the tolerance is not a risk control's parameter, and no released image is made with the
GPU projector (MDQ-PR-121).

### SOUP

None.

### Interfaces and data formats

None.

### Documents

The SRS, version 48; Chapters 47 and 48; the errata (E-041); the comments of the tests'
tolerance.

### Regulatory

None. A requirement that states a verification tolerance is weaker than one that states a
guarantee, and says so; a manufacturer who needs the guarantee derives a bound against the
largest value an image of that size can project, with the weights' rounding counted, or
computes the weights in double precision.

## Verification

`GpuProjectorOnTheCpu.ForwardIsTheCppProjectors` and `BackIsTheCppProjectorsAndTheAdjoint` pass
unchanged; `docs.srs`, `docs.baseline` and the trace matrix; the counterexample and its output
in `measurements/mdq-pr-132/`.

## Decision

Approved on 2026-12-04 at 13:48 UTC by the coordinator, under the software lead's standing
delegation of 2026-11-15 and 2026-11-23, as a correction after release 3.0.0, recorded with the
review's other corrections; 3.0.0 stays the final version.
