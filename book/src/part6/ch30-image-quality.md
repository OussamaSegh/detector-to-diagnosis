# Image quality: resolution, contrast and noise {#ch30}

::: box-why
Whether an image is good enough is answered in numbers by a specification, an acceptance test and
a weekly check: sharpness, a small object's contrast, background noise. Each depends on easily
omitted choices. On MiniDAQ one point source gives a width of 0.76 or 1.90 mm depending only on the
pixel, and one image a contrast of 0.99 or 1.29 depending only on the region. This chapter measures
MiniDAQ's images as the PET standard does, in 2D, fixes every choice in code and tests, and turns
the results into a protocol with limits.
:::

**A day in the life.** After a software update of the reconstruction workstation, a site's weekly
phantom check shows the smallest sphere's contrast down from 0.61 to 0.52; everything else is in
its limits. The update had reset the brain protocol's post-filter from 4 to 6 mm, the default.
Nobody sees a 15% contrast loss in a small lesion by eye; the check found it because the baseline
was recorded with its protocol. The fix was one line and a note in the change record.

**Before you start.** Chapter 27 (the corrections), Chapter 28 (the projector and OSEM) and Chapter
29 (the C++ projector, for speed). Reading: about 2.5 hours. Exercises: 2.75 hours. Milestone: 4
hours. If time is short, do Exercises 30.1 and 30.3.

## Three questions about an image

Three properties decide what a reader can see:

- **Spatial resolution**: the width of a point's image, at half maximum (FWHM) and at a tenth
  (FWTM), which shows the tails.
- **Contrast recovery**: how much of a small hot object's true contrast survives the partial volume
  effect, which spreads its activity and lowers its mean.
- **Noise**: how much a uniform background varies.

They trade against each other: iterations raise contrast and noise, a filter lowers both, smaller
pixels show finer detail with fewer counts each. A protocol is a choice among those trades.

The reference method is NEMA NU 2, *Performance Measurements of Positron Emission Tomographs*, with
the corresponding IEC 61675-1; note the editions a specification cites. This chapter follows its
resolution and image-quality methods, adapted to 2D and in its own words; a real test follows the
standard's text.

## Spatial resolution

### A width, measured the same way every time

NEMA NU 2 takes the maximum from a parabola through the highest sample and its neighbors, and each
side's crossing by linear interpolation:

```{.python include="tools/recon/quality.py" snippet="width"}
```

Counting samples above half the maximum makes a Gaussian of 3.5 samples FWHM 15% too narrow when
centered on a sample and 13% too wide when not. Interpolation still overestimates a curved side by
up to 2.7% (FWHM) and 3.5% (FWTM) at 3.5 samples, under half that at 7: hence pixels of at most a
third of the FWHM. And a peak centered between samples has its highest sample 5.5% below the
maximum, widening the FWHM by about 4%; the parabola's vertex is within 1.2%. Exercise 30.1 writes
both. Figure [](#fig-ch30-width) shows them on a sampled peak.

```{.figure #fig-ch30-width src="book/figures/plots/ch30/width.py" caption="Measuring a width the way NEMA NU 2 does, with the chapter's own functions, on a Gaussian of 3.5 samples FWHM centerd between two samples. The parabola recovers the maximum the samples miss; the interpolated crossings give a FWHM of 3.60 samples for a true 3.5." alt="Samples of a Gaussian profile as stems, the true profile dotted, and a parabola through the three highest samples whose vertex at 0.988 is above the highest sample at 0.945. Horizontal lines mark the FWHM at half the maximum, 3.60 samples, and the FWTM at a tenth, 6.60 samples." width="75%" inputs="tools/recon/quality.py"}
```

`width` refuses a profile that does not fall below the level on both sides, rather than return its
length. `point_profiles` sums a band across the brightest pixel's row and column, radial and
tangential for a point on the x axis.

### FBP, because it has no iterations

NEMA NU 2 measures resolution with filtered backprojection (FBP, Chapter 28) and no smoothing,
because OSEM's width depends on its settings, so the point would measure the reconstruction, not
the scanner. Each view is filtered along s with the ramp |f|, then backprojected.

```{.python include="tools/recon/fbp.py" snippet="ramp"}
```

The ramp is sampled in space (Kak and Slaney's kernel); sampled in frequency it leaves an offset.
`fbp` first interpolates each view onto the central bins' spacing, pi R / N = 1.28 mm (the arc
correction), takes the view's mean angle, at most pi / 2N off, and backprojects with Chapter 28's
or 29's projector. `test_fbp_gives_a_disc_its_value_and_a_point_its_place` gets a disc within 1%
(0.99996, 0.6% rms inside) and a blob at (40, -26) mm within 0.5 mm (SRS-IQ-002).

### MiniDAQ's resolution

A point source in air, 1 MBq for 2 s, at 10, 50 and 100 mm from the axis, corrected for randoms and
normalization, slices summed, FBP at four pixel sizes (`measurements/ch30/quality.txt`, section 1).
At the pixel the rule allows:

| Point at | Pixel | Radial FWHM | Radial FWTM | Tangential FWHM | Tangential FWTM |
|---:|---:|---:|---:|---:|---:|
| 10 mm | 0.25 mm | 0.76 mm | 2.83 mm | 1.65 mm | 2.76 mm |
| 50 mm | 0.5 mm | 2.97 mm | 5.21 mm | 1.84 mm | 3.21 mm |
| 100 mm | 0.5 mm | 5.05 mm | 8.25 mm | 2.31 mm | 5.00 mm |

: FBP of point sources in air (`measurements/ch30/quality.txt`, section 1).

The tangential width grows from 1.65 to 2.31 mm; the radial from under 1.4 to 5 mm at 100 mm: the
parallax error. In 15 mm deep crystals an oblique photon crosses into the next crystals before it
interacts. The point at 100 mm also comes out about 1 mm too far out (100.9 to 101.2 mm): its
oblique photons interact inside the 156 mm radius that Chapter 28 measured 47 mm from the axis.
Depth-of-interaction measurement would reduce both; MiniDAQ has none.

The center's width adds in quadrature (Moses, 2011) half the crystal width, 2.45 mm / 2 = 1.23 mm,
and non-collinearity, about 0.0022 times the diameter for 0.5 degrees FWHM, 0.69 mm at 312 mm:
about 1.4 mm. A real scanner adds positron range and crystal-finding error. Figure
[](#fig-ch30-resolution) draws sections 1 and 2.

```{.figure #fig-ch30-resolution src="book/figures/plots/ch30/resolution.py" caption="Point sources in air. Left, FBP: the radial width grows with the distance from the axis (parallax), the tangential one barely, and 2 mm pixels hide both. Right, OSEM: the widths settle within an iteration or two and differ from FBP's (hollow markers)." alt="Left: FWHM in mm against the point's distance from the axis, 10, 50 and 100 mm. With 0.25 mm pixels the radial width rises from 0.76 to 4.8 mm and the tangential from 1.65 to 2.3 mm; with 2 mm pixels both start near 3.7 mm. Right: OSEM widths against iterations 1 to 32 for points at 10, 50 and 100 mm, nearly flat at about 1.5, 1.7 and 2.6, and 2.0 and 5.3 mm, with FBP's values as hollow markers." width="100%" inputs="measurements/ch30/quality.txt"}
```

### The pixel and the bins

The same point at 10 mm, at four pixel sizes:

| Pixel | Radial FWHM | Tangential FWHM | Radial FWHM, 0.64 mm further out |
|---:|---:|---:|---:|
| 0.25 mm | 0.76 mm | 1.65 mm | 1.16 mm |
| 0.5 mm | 1.16 mm | 1.73 mm | 1.35 mm |
| 1 mm | 1.90 mm | 2.08 mm | 1.73 mm |
| 2 mm | 3.68 mm | 3.74 mm | 2.53 mm |

: FBP of the point at 10 mm and of one 0.64 mm further out, half a radial bin
(`measurements/ch30/quality.txt`, section 1).

At 2 mm the width is mostly the pixel's, and at 1 mm the third-of-FWHM rule fails too. The
tangential width settles at 0.5 mm. The central radial width never settles, from 0.76 to 1.35 mm
with the pixel and the point's place among the bins: the 1.28 mm bins are about as wide as the
response, and the unwindowed ramp on undersampled data rings. A real scanner's wider response is
better sampled. For MiniDAQ, central radial resolution is a range with its conditions. At 50 mm
and beyond the FWHMs change by at most 0.33 mm between 0.25 and 0.5 mm pixels.

### The same points by OSEM

By OSEM with 8 subsets at 0.5 mm (section 2):

| Point at | Width | Iteration 1 | Iteration 4 | Iteration 32 | FBP |
|---:|---|---:|---:|---:|---:|
| 10 mm | radial FWHM | 1.47 | 1.58 | 1.61 | 1.16 |
| 10 mm | tangential FWHM | 1.45 | 1.51 | 1.52 | 1.73 |
| 50 mm | radial FWHM | 2.65 | 2.59 | 2.55 | 2.97 |
| 100 mm | radial FWHM | 5.19 | 5.27 | 5.29 | 5.05 |
| 100 mm | tangential FWHM | 2.08 | 2.08 | 2.04 | 2.31 |

: OSEM's widths of the points in air, in mm, against FBP's at the same pixel
(`measurements/ch30/quality.txt`, section 2).

OSEM's widths are not FBP's: narrower tangentially and radially at 50 mm, wider radially at 10 and
100 mm. A hot point converges in one or two iterations, in air or on the water's background
(section 2b, within 0.25 mm); iterations show on small objects in a warm background. So an OSEM
resolution describes that reconstruction and can beat the scanner by choice of object; NEMA's FBP
number compares across scanners (assumption: confirm with team which reconstruction your scanner's
specification uses for resolution).

## Contrast and noise

### Regions of interest

NEMA NU 2's image quality phantom has six spheres of 10 to 37 mm in a warm background, four times
as hot (editions differ on a second ratio). It measures each sphere's percent contrast, and for
each size the background variability: the standard deviation over the mean of sixty regions'
means, twelve on each of five slices. Figure [](#fig-ch30-phantoms) draws it beside MiniDAQ's.

```{.figure #fig-ch30-phantoms src="book/figures/tikz/ch30/phantoms.tex" caption="The two phantoms of this chapter, each as a slice and a side view, not to scale. Left: a body-shaped image-quality phantom as NEMA NU 2 describes it, drawn from that description. Right: MiniDAQ's 2D phantom of Chapter 28." alt="Left: a slice shaped like a half circle on a rectangle, with six hot spheres of growing size on a ring around a gray cold cylinder in the middle, labeled six spheres, 10 to 37 mm, four times as hot as the background; a cold cylinder along the axis; warm background, water with activity. Below it, a side view with the spheres' slice as a solid line and slices either side as dashed lines. Right: a circular slice with three hot rods of different sizes and a dashed circle for the active region, and a side view with the three rods running along the axis." width="100%"}
```

MiniDAQ's version uses Chapter 28's 2D phantom with its 12, 8 and 5 mm rods:

```{.python include="tools/recon/quality.py" snippet="roi"}
```

The contrast recovery coefficient (CRC) is NEMA's percent contrast as a fraction: 1 at the true
contrast, 0 when the rod is no hotter than the background. Both ratios have 1 subtracted; the ratio
of ratios gives 0.25 with no contrast at all. The background variability is the spread of regions'
means, which shrinks for bigger regions: with 10% pixel noise, 3 mm regions varied by 1.8% and 6 mm
by 0.92% (Exercise 30.2). So it is reported per size.

### Placing the background regions

Spill-over near a rod raises a region's mean and the edge lowers it, so `place_background_rois`
follows a rule: a 2 mm grid inside 70 mm of the axis, 12 mm regions at least 8 mm from every rod and
22 mm apart, from the axis outward, ties by angle. The same arguments give the same twelve centers,
or are refused (SRS-IQ-003); smaller regions share them. Without a rod-free slice the 12 mm regions
overlap by up to 2 mm. Figure [](#fig-ch30-rois) shows them.

```{.figure #fig-ch30-rois src="book/figures/plots/ch30/rois.py" caption="The phantom's regions of interest: the three rods, and the twelve background regions at each of the three sizes, placed by rule inside 70 mm of the axis and away from the rods." alt="A water disc of 90 mm radius with activity to 80 mm and a dotted circle at 70 mm. Three filled rods of radius 12, 8 and 5 mm. Twelve sets of three concentric circles, radii 12, 8 and 5 mm, spread over the background away from the rods; some of the largest touch." width="50%" inputs="measurements/ch30/quality.txt measurements/ch28/reconstruct.py"}
```

### Iterations and filters

The first realization by OSEM at 2 mm pixels, with and without a Gaussian post-filter (section 3):

| Image | CRC 12 mm | 8 mm | 5 mm | BV 12 mm | 8 mm | 5 mm |
|---|---:|---:|---:|---:|---:|---:|
| iteration 2 | 0.91 | 0.79 | 0.43 | 2.5% | 2.5% | 4.5% |
| iteration 4 | 1.04 | 1.01 | 0.68 | 2.3% | 3.3% | 7.9% |
| iteration 4, 4 mm filter | 0.99 | 0.92 | 0.58 | 2.1% | 2.8% | 6.2% |
| iteration 4, 6 mm filter | 0.95 | 0.85 | 0.50 | 2.0% | 2.6% | 4.9% |
| iteration 8 | 1.07 | 1.07 | 0.81 | 3.0% | 4.7% | 12.6% |
| iteration 16 | 1.08 | 1.09 | 0.87 | 3.8% | 6.1% | 16.9% |
| iteration 16, 4 mm filter | 1.01 | 0.96 | 0.70 | 2.8% | 4.5% | 12.2% |

: Contrast recovery (CRC) and background variability (BV) of the hot rods
(`measurements/ch30/quality.txt`, section 3).

The 5 mm rod's contrast doubles from iteration 2 to 16, 0.43 to 0.87, and its variability almost
quadruples, 4.5% to 16.9%. The 12 mm rod slightly exceeds 1 after iteration 4: the scatter estimate
(about +0.08) and one realization's spread (Chapter 28). At iteration 16 a 4 mm filter costs the 5
mm rod 0.17 of contrast and saves 4.7 points of variability.

There is no best image, only a choice. MiniDAQ's protocol is OSEM with 4 iterations of 8 subsets
and a 4 mm Gaussian: the 12 mm rod at about 1, the 8 mm rod above 0.9, variability of a few percent.
A clinical protocol is chosen by the image readers (assumption: confirm with team who decides a
reconstruction protocol and on what evidence). Figure [](#fig-ch30-tradeoff) plots the choices.

```{.figure #fig-ch30-tradeoff src="book/figures/plots/ch30/tradeoff.py" caption="Contrast against background variability for each rod, at 2, 4, 8 and 16 iterations, without a filter and with Gaussian filters of 4 and 6 mm. More iterations move an image up and to the right; a filter moves it down and to the left." alt="Three panels for the 12, 8 and 5 mm rods. Each shows contrast recovery against variability in percent for three series: no filter, 4 mm filter and 6 mm filter, each through iterations 2, 4, 8 and 16. The 5 mm rod's unfiltered series rises from 0.43 at 4.5% to 0.87 at 16.9%; the filtered series lie lower and further left." width="100%" inputs="measurements/ch30/quality.txt"}
```

## Is the number repeatable?

Six independent realizations with the protocol (section 4):

| Realization | CRC 12 mm | 8 mm | 5 mm | BV 12 mm | 8 mm | 5 mm |
|---|---:|---:|---:|---:|---:|---:|
| 1 | 0.995 | 0.923 | 0.581 | 2.1% | 2.8% | 6.2% |
| 2 | 0.951 | 0.809 | 0.605 | 3.3% | 5.0% | 6.3% |
| 3 | 1.018 | 0.906 | 0.642 | 4.1% | 6.1% | 8.7% |
| 4 | 0.951 | 0.885 | 0.586 | 3.9% | 4.2% | 4.5% |
| 5 | 0.961 | 0.856 | 0.617 | 2.2% | 3.5% | 5.4% |
| 6 | 0.979 | 0.886 | 0.583 | 3.7% | 4.2% | 6.5% |
| mean | 0.976 | 0.877 | 0.602 | 3.2% | 4.3% | 6.3% |
| SD | 0.027 | 0.040 | 0.024 | 0.9% | 1.1% | 1.4% |

: The protocol (OSEM 4 x 8, 4 mm Gaussian) on six realizations
(`measurements/ch30/quality.txt`, section 4).

The 8 mm rod ranges from 0.81 to 0.92: a change of 0.1 between two weekly checks means nothing
alone. The variability is itself noisy, 2.1% to 4.1%. And with 5 degrees of freedom the true
standard deviation lies between 0.62 and 2.45 times the estimate, at 95% confidence (chi-square).
Limits from six results are a start.

## The region decides the number

One image, five definitions of the rod's region (section 5):

| Region | CRC 12 mm | 8 mm | 5 mm |
|---|---:|---:|---:|
| the rod (radius r) | 0.99 | 0.92 | 0.58 |
| its inner half (r / 2) | 1.21 | 1.21 | 0.78 |
| the rod, 2 mm off | 0.97 | 0.88 | 0.53 |
| the rod, 4 mm off | 0.90 | 0.76 | 0.40 |
| its hottest pixel | 1.29 | 1.34 | 0.83 |

: The same image's contrast recovery for five regions (`measurements/ch30/quality.txt`,
section 5).

The inner half avoids the blurred edge and reads 0.2 higher; Chapter 28 used it. A region 2 mm off
costs the 5 mm rod 0.05; 4 mm off, a third. The hottest pixel, like a clinical maximum, picks the
noise's highest draw and is least repeatable: SDs of 0.032, 0.076 and 0.055 against 0.027, 0.040
and 0.024 for the rod mean. "Contrast recovery" without the region is not checkable; MiniDAQ's is
the whole rod at its known position. Figure [](#fig-ch30-repeat) shows both variations.

```{.figure #fig-ch30-repeat src="book/figures/plots/ch30/repeat.py" caption="Two sources of variation in one figure of merit. Left, the protocol on six realizations of the same phantom, with their mean and SD. Right, one image measured with five definitions of the region: the choice moves the number more than the noise does." alt="Left: dots for six realizations of each rod's contrast recovery, around 0.98 for 12 mm, 0.88 for 8 mm and 0.60 for 5 mm, with error bars of 0.027, 0.040 and 0.024. Right: grouped bars for the three rods and five regions: the rod, its inner half, the rod 2 mm off, 4 mm off, and its hottest pixel; the inner half and the hottest pixel read highest, 4 mm off lowest." width="100%" inputs="measurements/ch30/quality.txt"}
```

## From figures to a specification

An image quality specification is a protocol and a set of limits:

- the phantom and its preparation (activities, ratio, positions);
- the acquisition (duration, energy and coincidence windows);
- the reconstruction (algorithm, iterations, subsets, pixel, filter, corrections);
- the analysis (regions, their sizes and placement, the width method, the pixel for resolution);
- the figures of merit and their limits.

SRS-IQ-004 states MiniDAQ's: with the protocol, the 12 mm rod's CRC between 0.90 and 1.10, the 8 mm
rod's at least 0.75, the 12 mm regions' variability at most 6%. The six realizations pass with
room (lowest CRCs 0.951 and 0.809, highest variability 4.1%), by about three standard deviations.
The limits are a design input, not a fit. The evidence is section 4, re-run after every change to
the reconstruction, its corrections or the protocol (assumption: confirm with team the acceptance
values of your scanner's image quality specification).

A weekly check compares each result with the acceptance baseline's mean plus and minus three
standard deviations. Two rules (Exercise 30.3):

- **The results under review never move the limits.** Pooled limits widen with a drift: a contrast
  falling 0.45 SD a week leaves the baseline's limits in week 7, but was inside pooled limits in
  week 11, 5 SDs low.
- **A run finds what the limits let through.** A one-SD shift rarely leaves 3 SD limits (about one
  result in 44) but puts most results on one side. Seven in a row is a finding: a stable process
  waits 2^7 - 1 = 127 results for one, about two and a half years of weekly checks. The Western
  Electric rules use eight and Nelson's nine; the length is part of the protocol.

::: box-regulated
- **Image quality is a requirement with evidence.** SRS-IQ-004 is verified by measurement; the
  figures of merit have their own requirements (SRS-IQ-001 to SRS-IQ-003) and tests, because a
  wrong one would let a degraded image pass.
- **A control for H-13.** RC-44 measures the protocol with phantoms by tested methods and accepts
  it against limits; H-13's residual risk now names what it does not cover: 3D, real phantoms,
  the clinical protocols.
- **The tool.** `quality.py` and `fbp.py` are part of tool TL-31; its use and its evidence now
  include them (tool list).
- **The protocol is configuration.** A change to a default is controlled and verified like a code
  change (assumption: confirm with team how reconstruction protocols are controlled at your
  organization and at the sites).
- **The standard's text.** A test report that claims NEMA NU 2 follows the edition's own text and
  states every deviation from it; this chapter's 2D adaptation is not a NEMA measurement.
:::

::: box-mistakes
- **A figure of merit without its protocol.** Record the protocol with every result.
- **A ramp sampled in frequency.** It leaves the image with an offset; sample it in space.
:::

::: box-askteam
1. Which edition of NEMA NU 2 (or IEC 61675-1) does our specification cite, and which deviations
   from it are recorded?
2. Which reconstruction and settings are used for the resolution figure in our datasheet? For the
   image quality figures?
3. Which protocol and limits does the acceptance test after installation use, and who set the
   limits, from how many results?
4. Is there a weekly or monthly phantom check at the sites? Which figures, which limits, which
   trend rules, and who reviews them?
5. How is a change to a reconstruction protocol's default controlled, and does it trigger a
   re-measurement?
6. Do our quantitative values (SUV, recovery coefficients) take a region's mean or its maximum, and
   is that stated where they are reported?
:::

## What this leaves out

MiniDAQ's measurements are 2D and simulated. NEMA NU 2 also covers axial resolution, sensitivity,
count rate performance and scatter fraction (Chapter 11), correction accuracy and timing resolution;
a clinical evaluation adds observer studies (assumption: confirm with team which of these your
scanner's design verification includes).

## Exercises {.unnumbered}

**Exercise 30.1 (E): A width that does not depend on the pixels.** *Goal:* measure a FWHM and a FWTM
from a parabolic peak and linear interpolation. *Time:* 30 minutes. The starter, the acceptance
tests and the hints are in `exercises/ch30/e1_width/`.

**Exercise 30.2 (E): Contrast and noise from regions of interest.** *Goal:* compute a contrast
recovery coefficient and a background variability from regions. *Time:* 30 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch30/e2_regions/`.

**Exercise 30.3 (M): Acceptance limits and a trend.** *Goal:* review weekly results against limits
from a fixed baseline, and find a small shift by its run. *Time:* 45 minutes. The starter, the
acceptance tests and the hints are in `exercises/ch30/e3_qc/`.

**Exercise 30.4 (E): The uniformity of a uniform cylinder.** *Goal:* measure the integral and
differential uniformity of an image of a uniform cylinder so that a gradient or a defect shows and
the noise and the blurred edge do not. *Time:* 45 minutes. The starter, the acceptance tests and the
hints are in `exercises/ch30/e4_uniformity/`.

**Exercise 30.5 (A): Audit an agent's reader of run metadata.** *Goal:* an agent implemented what
the daily QC report reads from a run's metadata; its five tests pass, and it says every failure ends
in a clean message. Decide what the technologist who runs the report sees for every run it could be
given. *Time:* 45 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch30/audit-qc-metadata/`.

## MiniDAQ milestone: image quality {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ's reconstruction has a protocol with measured image quality: the resolution of
point sources by FBP, the contrast and background variability of the hot rods, their
repeatability, and acceptance limits, all by methods that tests fix. **Start:** tag `ch29`.
**End:** tag `ch30`.
:::

1. Write change request CR-0016 and ADR 0025; add SRS-IQ-001 to SRS-IQ-004 (SRS version 19) with
   SRS-IQ-004's evidence in section 3, RC-44 under H-13, and extend TL-31; update the architecture
   description (version 16).
2. Add `tools/recon/quality.py` and `tools/recon/fbp.py`, and the tests `ImageQuality` in
   `tools/test_recon.py`, which `tools/test_recon_cpp.py` also runs on the C++ projector.
3. Add `measurements/ch30/quality.py`: the point sources, the six realizations of the phantom, and
   the five sections of `quality.txt`.
4. Add Exercises 30.1 to 30.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets; the trace matrix shows
SRS-IQ-001 to SRS-IQ-003 tested and SRS-IQ-004 measured; the protocol meets SRS-IQ-004 on every
realization; every starter of the chapter fails. Tag `ch30`.

## Summary {.unnumbered}

- A figure of merit without its protocol is not a specification.
- Read a width from a parabolic peak and linear interpolation, with pixels of at most a third of
  it; measure the scanner's resolution by FBP.
- Background variability is the spread of placed regions' means, per size.
- One image is one sample, and the region changes the number by up to 0.4.
- A weekly check compares with a fixed baseline and looks for runs.

## Further reading {.unnumbered}

- NEMA NU 2, *Performance Measurements of Positron Emission Tomographs*, National Electrical
  Manufacturers Association (the 2018 edition or later).
- IEC 61675-1, *Radionuclide imaging devices: Characteristics and test conditions, Part 1:
  Positron emission tomographs*.
- A. C. Kak and M. Slaney, *Principles of Computerized Tomographic Imaging*, IEEE Press, 1988,
  reprinted by SIAM, 2001: chapter 3 for filtered backprojection and the discrete ramp filter.
- W. W. Moses, "Fundamental limits of spatial resolution in PET", *Nuclear Instruments and Methods
  in Physics Research A* 648 (2011) S236 to S240.

