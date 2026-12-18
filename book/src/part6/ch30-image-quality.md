# Image quality: resolution, contrast and noise {#ch30}

::: box-why
A reconstruction that passes its tests does what its model says. Whether the image is good enough
is another question, answered in numbers by a specification, an acceptance test and a weekly check:
how sharp the image is, how much contrast a small object keeps, how noisy the background is. Each
number depends on easily omitted choices: algorithm and iterations, post-filter, pixel size, how a
width is read off a profile, which pixels a region holds. On MiniDAQ the same point source gives a
width of 0.76 or 1.90 mm depending only on the pixel, and the same image a contrast of 0.99 or 1.29
depending only on the region. This chapter measures MiniDAQ's images as the PET standard does, in
2D, fixes every choice in code and tests, and turns the results into a protocol with limits.
:::

**A day in the life.** After a software update of the reconstruction workstation, a site's weekly
phantom check shows the smallest sphere's contrast down from 0.61 to 0.52. Every other figure is in
its limits, the release notes say nothing about image quality, and the service engineer finds the
scanner in order. The cause is in the protocol: the update reset the brain protocol's post-filter
from 4 to 6 mm, the default. Nobody would see a 15% contrast loss in a small lesion by eye. The
check found it because the site had recorded its baseline with the protocol it was measured with.
The fix was one line in the protocol and a note in the change record.

**Before you start.** Chapter 27 (the corrections), Chapter 28 (the projector and OSEM) and Chapter
29 (the C++ projector, which makes the measurements fast; the numpy one gives the same numbers,
slowly). Reading: about 2.5 hours. Exercises: 2.75 hours. Milestone: 4 hours. If time is short, do
Exercises 30.1 and 30.3.

## Three questions about an image

A PET image is a map of activity concentration, and three properties decide what a reader can see.

- **Spatial resolution.** How far apart two small objects must be to look like two. It is measured
  as the width of a point's image: its full width at half maximum (FWHM), and at a tenth of the
  maximum (FWTM), which shows the tails.
- **Contrast recovery.** How much of a small hot object's true contrast the image keeps. Resolution
  spreads a small object's activity over a larger area (the partial volume effect), so its mean
  comes out low, and an iterative reconstruction needs iterations to bring it back.
- **Noise.** How much a uniform background varies. It hides small objects and limits how precisely
  a region's mean is known.

The three trade against each other. More iterations raise contrast and noise; a smoothing filter
lowers both; smaller pixels show finer detail with fewer counts each. A protocol is a choice among
those trades, and a specification states the protocol with its numbers.

The reference method is NEMA NU 2, *Performance Measurements of Positron Emission Tomographs*, by
which PET scanners are specified and compared, with the corresponding IEC 61675-1; note the editions
a specification cites. It defines phantoms, acquisitions, reconstructions and analysis for spatial
resolution, sensitivity, count rate performance and scatter fraction, correction accuracy, and image
quality. This chapter follows its resolution and image-quality methods, adapted to MiniDAQ's 2D
reconstruction and described in its own words; a real test follows the standard's text. What it
leaves out of NEMA NU 2 is said at the end.

## Spatial resolution

### A width, measured the same way every time

A point's image is a few pixels wide, and reading a width off a few samples needs a rule. NEMA NU
2's rule takes the maximum from a parabola through the highest sample and its two neighbors. It finds
each side's crossing of the level by linear interpolation between the two samples around it:

```{.python include="tools/recon/quality.py" snippet="width"}
```

Both steps matter. The obvious first version counts samples above half the maximum, which gives a
whole number: a Gaussian of 3.5 samples FWHM comes out 15% too narrow when centered on a sample and
13% too wide when not, and the width jumps as the point moves. Interpolation makes it move smoothly.
It still overestimates a curved side a little: up to 2.7% for the FWHM and 3.5% for the FWTM at 3.5
samples per FWHM, under half that at 7. Hence the standard's pixels of at most a third of the
expected FWHM. The parabola matters because both levels are fractions of the maximum. A peak
centered between samples has its highest sample 5.5% below the true maximum at that sampling, which
widens the FWHM by about 4%; the parabola's vertex is within 1.2%. Exercise 30.1 has you write both,
against tests with known answers.

Figure [](#fig-ch30-width) shows both steps on a sampled peak.

```{.figure #fig-ch30-width src="book/figures/plots/ch30/width.py" caption="Measuring a width the way NEMA NU 2 does, with the chapter's own functions, on a Gaussian of 3.5 samples FWHM centerd between two samples. The parabola recovers the maximum the samples miss; the interpolated crossings give a FWHM of 3.60 samples for a true 3.5." alt="Samples of a Gaussian profile as stems, the true profile dotted, and a parabola through the three highest samples whose vertex at 0.988 is above the highest sample at 0.945. Horizontal lines mark the FWHM at half the maximum, 3.60 samples, and the FWTM at a tenth, 6.60 samples." width="75%" inputs="tools/recon/quality.py"}
```

`width` refuses a profile that does not fall below the level on both sides, as when the profile is
cut too short or a neighbor is too close. A function that returned a number there would return the
profile's length.

A profile through a 2D image also needs a direction and a thickness. `point_profiles` takes the row
and column through the brightest pixel, each summed over a band across it, so the profile does not
depend on the one row that holds the peak. For a point on the x axis, the row is radial and the
column tangential.

### FBP, because it has no iterations

NEMA NU 2 measures resolution with filtered backprojection (FBP) and no smoothing. OSEM's width of a
point depends on iterations, subsets and counts, as the next section shows, so the point would
measure the reconstruction, not the scanner. FBP is linear, with nothing to choose but its filter. It
inverts the projection exactly for continuous, complete data: filter each view along s with the ramp
|f|, then backproject.

```{.python include="tools/recon/fbp.py" snippet="ramp"}
```

The filter is the ramp sampled in space, Kak and Slaney's discrete kernel. The ramp |f| sampled in
frequency has a wrong zero-frequency term for a finite kernel and leaves the image with an offset.
MiniDAQ's bins are unequally spaced in s, so `fbp` first interpolates each view onto a grid of the
central bins' spacing, pi R / N = 1.28 mm (the arc correction). It takes each view at its mean angle,
at most pi / 2N from each bin's own, and backprojects with Chapter 28's or 29's projector, whose
`back` interpolates linearly. The test `test_fbp_gives_a_disc_its_value_and_a_point_its_place`
reconstructs a disc from exact projections within 1% of its value (0.99996, 0.6% rms inside), and a
blob at (40, -26) mm within 0.5 mm of its place (SRS-IQ-002).

### MiniDAQ's resolution

The measurement is NEMA's in 2D: a point source in air, 1 MBq for 2 s, at 10, 50 and 100 mm from the
axis. Each is a simulator run with Chapter 27's scanner, corrected for randoms and normalization, all
slices summed, and reconstructed by FBP at four pixel sizes (`measurements/ch30/quality.txt`,
section 1). At the pixel size the rule allows:

| Point at | Pixel | Radial FWHM | Radial FWTM | Tangential FWHM | Tangential FWTM |
|---:|---:|---:|---:|---:|---:|
| 10 mm | 0.25 mm | 0.76 mm | 2.83 mm | 1.65 mm | 2.76 mm |
| 50 mm | 0.5 mm | 2.97 mm | 5.21 mm | 1.84 mm | 3.21 mm |
| 100 mm | 0.5 mm | 5.05 mm | 8.25 mm | 2.31 mm | 5.00 mm |

: FBP of point sources in air (`measurements/ch30/quality.txt`, section 1).

The tangential width grows slowly, from 1.65 to 2.31 mm. The radial width grows fast, from under 1.4
mm to 5 mm at 100 mm: the parallax error. MiniDAQ's crystals are 15 mm deep, and an oblique photon
crosses into the next crystals before it interacts, so the line is assigned further along. The
further from the axis, the more oblique the photons and the more the line spreads radially. The point
at 100 mm also comes out about 1 mm too far out (100.9 to 101.2 mm). The lines sit at 156 mm, the
radius that placed a point 47 mm from the axis correctly (Chapter 28), and the more oblique photons
from 100 mm interact at a smaller mean radius. Measuring the depth of interaction reduces both;
MiniDAQ does not.

The center's width can be estimated from its parts (Moses, 2011), added in quadrature: half the
crystal width, 2.45 mm / 2 = 1.23 mm, from where in its crystal the photon interacted; and
non-collinearity, about 0.0022 times the ring diameter for the simulator's 0.5 degrees FWHM, 0.69 mm
at 312 mm. Together, about 1.4 mm. The simulator has no positron range and no crystal-finding error,
which widen a real scanner's response.

Figure [](#fig-ch30-resolution) draws section 1 against the point's position and section 2 against the iterations.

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

At 2 mm the pixel is wider than the point's image, and the width is mostly the pixel's. At 1 mm the
third-of-FWHM rule fails too. The tangential width settles at 0.5 mm and below. The radial width near
the axis never settles: it changes with the pixel and with where the point falls among the radial
bins, from 0.76 to 1.35 mm. The cause is MiniDAQ's radial sampling. Its bins are 1.28 mm apart at the
center, about the response's own width, so too few samples cross a point, and the unwindowed ramp
filter of undersampled data rings. A real scanner's bins are also half its crystal pitch, but its
response is wider (positron range, crystal identification), so its center is better sampled. For
MiniDAQ, central radial resolution is a range with its conditions, not a number. At 50 mm and beyond
the FWHMs change by at most 0.33 mm between 0.25 and 0.5 mm pixels.

### The same points by OSEM

By OSEM with 8 subsets, randoms and normalization in the model, at 0.5 mm, the same points give
(section 2):

| Point at | Width | Iteration 1 | Iteration 4 | Iteration 32 | FBP |
|---:|---|---:|---:|---:|---:|
| 10 mm | radial FWHM | 1.47 | 1.58 | 1.61 | 1.16 |
| 10 mm | tangential FWHM | 1.45 | 1.51 | 1.52 | 1.73 |
| 50 mm | radial FWHM | 2.65 | 2.59 | 2.55 | 2.97 |
| 100 mm | radial FWHM | 5.19 | 5.27 | 5.29 | 5.05 |
| 100 mm | tangential FWHM | 2.08 | 2.08 | 2.04 | 2.31 |

: OSEM's widths of the points in air, in mm, against FBP's at the same pixel
(`measurements/ch30/quality.txt`, section 2).

OSEM's widths are not FBP's: narrower tangentially everywhere and radially at 50 mm, wider radially
at 10 and 100 mm. A hot point in air is the easiest object for an iterative reconstruction: nothing
around it, high counts, and only the model's own sampling (Joseph's interpolation between lines 1.28
mm apart) as a limit. It converges in one or two iterations and then barely changes. Section 2b puts
the points in the water, on the background's activity: the widths stay within 0.25 mm of those in air
and converge as fast. The iterations show on small extended objects in a warm background, as the
next section measures.

So a resolution from an iterative reconstruction describes that reconstruction with those settings,
and can beat the scanner by choice of object and iterations. NEMA's FBP number compares across
scanners because there is almost nothing to choose. A datasheet quoting both should say which is
which (assumption: confirm with team which reconstruction your scanner's specification uses for
resolution).

## Contrast and noise

### Regions of interest

NEMA NU 2's image quality test uses a body-shaped phantom with six spheres of 10 to 37 mm inner
diameter in a warm background, filled four times as hot as the background (the editions differ in
whether a second ratio is measured). In the reconstructed images it measures:

- each hot sphere's contrast: its region's mean over the background's, less one, over the true
  ratio less one, in percent;
- the background variability for each sphere size: twelve background regions of that size on the
  central slice and on slices 1 and 2 cm either side, sixty in all, and the standard deviation of
  their means over their mean.

Figure [](#fig-ch30-phantoms) draws that phantom beside MiniDAQ's.

```{.figure #fig-ch30-phantoms src="book/figures/tikz/ch30/phantoms.tex" caption="The two phantoms of this chapter, each as a slice and a side view, not to scale. Left: a body-shaped image-quality phantom as NEMA NU 2 describes it, drawn from that description. Right: MiniDAQ's 2D phantom of Chapter 28." alt="Left: a slice shaped like a half circle on a rectangle, with six hot spheres of growing size on a ring around a gray cold cylinder in the middle, labeled six spheres, 10 to 37 mm, four times as hot as the background; a cold cylinder along the axis; warm background, water with activity. Below it, a side view with the spheres' slice as a solid line and slices either side as dashed lines. Right: a circular slice with three hot rods of different sizes and a dashed circle for the active region, and a side view with the three rods running along the axis." width="100%"}
```

MiniDAQ's version is 2D, with Chapter 28's phantom: a water cylinder of 90 mm radius with activity in
80 mm, and rods of 12, 8 and 5 mm radius at four times the background. The figures of merit are three
short functions:

```{.python include="tools/recon/quality.py" snippet="roi"}
```

The contrast recovery coefficient (CRC) is NEMA's percent contrast as a fraction: 1 at the true
contrast, 0 when the rod is no hotter than the background. Both ratios have 1 subtracted, because
contrast is what lies above the background. The obvious first version, the ratio of the ratios, gives
0.25 for an image with no contrast at all.

The background variability is the spread of the regions' means, not of the pixels. A region's mean
averages its pixels' noise down, so the spread for one size says how well an object of that size is
measured, and it shrinks for bigger regions. With independent 10% pixel noise, regions of 3 mm radius
varied by 1.8% and of 6 mm by 0.92%, while the pooled pixels said 10% for both (Exercise 30.2). So
variability is reported per size, next to that size's contrast.

### Placing the background regions

Where background regions go changes their means: near a rod its spill-over raises them, near the
phantom's edge the edge lowers them. `place_background_rois` places them by a rule: on a 2 mm grid,
inside 70 mm of the axis (10 mm from the activity's edge), the 12 mm regions at least 8 mm from every
rod's edge and 22 mm apart, chosen from the axis outward with ties broken by angle. The same arguments
always give the same twelve centers, and arguments that do not fit twelve are refused (SRS-IQ-003).
Smaller regions share the centers, like NEMA's concentric regions. With no rod-free slice in
MiniDAQ's phantom, the twelve 12 mm regions overlap by up to 2 mm; a 3D phantom has more room.

Figure [](#fig-ch30-rois) shows where the rule put them.

```{.figure #fig-ch30-rois src="book/figures/plots/ch30/rois.py" caption="The phantom's regions of interest: the three rods, and the twelve background regions at each of the three sizes, placed by rule inside 70 mm of the axis and away from the rods." alt="A water disc of 90 mm radius with activity to 80 mm and a dotted circle at 70 mm. Three filled rods of radius 12, 8 and 5 mm. Twelve sets of three concentric circles, radii 12, 8 and 5 mm, spread over the background away from the rods; some of the largest touch." width="50%" inputs="measurements/ch30/quality.txt measurements/ch28/reconstruct.py"}
```

### Iterations and filters

The phantom's first realization, by OSEM with all corrections in the model at 2 mm pixels, with and
without a Gaussian post-filter (section 3):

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

Here the iterations show. The 5 mm rod's contrast doubles from iteration 2 to 16, from 0.43 to 0.87,
and its variability almost quadruples, from 4.5% to 16.9%. The 12 mm rod is near its contrast by
iteration 4 and slightly above 1 after. Chapter 28 traced that to the scatter estimate (about +0.08)
and one realization's spread (about 0.1). A post-filter takes back some of both: at iteration 16 a 4
mm filter costs the 5 mm rod 0.17 of contrast and saves 4.7 points of variability.

The table has no best image, only a choice. A small-lesion protocol might take more iterations and
accept the noise; one for quantifying a large region might filter more. MiniDAQ's protocol is OSEM
with 4 iterations of 8 subsets and a 4 mm Gaussian: the 12 mm rod at about 1, the 8 mm rod above 0.9,
variability of a few percent. A clinical protocol is chosen by the image readers, from measurements
like these and patient images (assumption: confirm with team who decides a reconstruction protocol
and on what evidence).

Figure [](#fig-ch30-tradeoff) plots each rod's choices.

```{.figure #fig-ch30-tradeoff src="book/figures/plots/ch30/tradeoff.py" caption="Contrast against background variability for each rod, at 2, 4, 8 and 16 iterations, without a filter and with Gaussian filters of 4 and 6 mm. More iterations move an image up and to the right; a filter moves it down and to the left." alt="Three panels for the 12, 8 and 5 mm rods. Each shows contrast recovery against variability in percent for three series: no filter, 4 mm filter and 6 mm filter, each through iterations 2, 4, 8 and 16. The 5 mm rod's unfiltered series rises from 0.43 at 4.5% to 0.87 at 16.9%; the filtered series lie lower and further left." width="100%" inputs="measurements/ch30/quality.txt"}
```

## Is the number repeatable?

A figure of merit from one image is one draw from its distribution. Six independent realizations,
each a new simulation of background and rods with its own randoms and scatter estimates,
reconstructed with the protocol (section 4):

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

The 8 mm rod's contrast ranges from 0.81 to 0.92 between realizations of one phantom, scanner and
software: a change of 0.1 between two weekly checks means nothing alone. The variability is itself
noisy, 2.1% to 4.1% for the 12 mm regions. And six results say little about their own spread. From
the chi-square distribution with 5 degrees of freedom, the true standard deviation lies between 0.62
and 2.45 times the estimate from six, at 95% confidence. Limits from six results are a start, to be
narrowed as results come in.

## The region decides the number

The protocol's image of the first realization, with the same background and five definitions of the
rod's region (section 5):

| Region | CRC 12 mm | 8 mm | 5 mm |
|---|---:|---:|---:|
| the rod (radius r) | 0.99 | 0.92 | 0.58 |
| its inner half (r / 2) | 1.21 | 1.21 | 0.78 |
| the rod, 2 mm off | 0.97 | 0.88 | 0.53 |
| the rod, 4 mm off | 0.90 | 0.76 | 0.40 |
| its hottest pixel | 1.29 | 1.34 | 0.83 |

: The same image's contrast recovery for five regions (`measurements/ch30/quality.txt`,
section 5).

The inner half avoids the blurred edge and reads 0.2 higher; Chapter 28 used it. A region 2 mm off, a
one-pixel registration error, costs the 5 mm rod 0.05; 4 mm off costs a third of its contrast. The
hottest pixel, like the maximum value clinical quantification often reports, reads highest, because
it picks the noise's highest draw. It is also the least repeatable: over six realizations its SD was
0.032, 0.076 and 0.055 for the three rods, against 0.027, 0.040 and 0.024 for the rod mean. None is
wrong; each is a different figure of merit. A specification that says "contrast recovery" without
the region says nothing checkable. MiniDAQ's region is the whole rod, at its known position.

Figure [](#fig-ch30-repeat) puts the realizations and the regions side by side.

```{.figure #fig-ch30-repeat src="book/figures/plots/ch30/repeat.py" caption="Two sources of variation in one figure of merit. Left, the protocol on six realizations of the same phantom, with their mean and SD. Right, one image measured with five definitions of the region: the choice moves the number more than the noise does." alt="Left: dots for six realizations of each rod's contrast recovery, around 0.98 for 12 mm, 0.88 for 8 mm and 0.60 for 5 mm, with error bars of 0.027, 0.040 and 0.024. Right: grouped bars for the three rods and five regions: the rod, its inner half, the rod 2 mm off, 4 mm off, and its hottest pixel; the inner half and the hottest pixel read highest, 4 mm off lowest." width="100%" inputs="measurements/ch30/quality.txt"}
```

## From figures to a specification

An image quality specification is a protocol and a set of limits:

- the phantom and its preparation (activities, ratio, positions);
- the acquisition (duration, energy and coincidence windows);
- the reconstruction (algorithm, iterations, subsets, pixel, filter, corrections);
- the analysis (regions, their sizes and placement, the width method, the pixel for resolution);
- the figures of merit and their limits.

For MiniDAQ, SRS-IQ-004 states it. With the protocol, the 12 mm rod's CRC is between 0.90 and 1.10,
the 8 mm rod's at least 0.75, and the 12 mm regions' variability at most 6%. The six realizations
meet it with room: lowest CRCs 0.951 and 0.809, highest variability 4.1%. The limits are a design
input, not a fit to these results; the realizations show a correct system passes by about three
standard deviations. The method is M, measurement, and the evidence is section 4 of the measurement,
re-run after every change to the reconstruction, its corrections or the protocol (assumption: confirm
with team the acceptance values of your scanner's image quality specification).

A weekly check uses the same protocol and compares each result with limits from the acceptance
baseline: its mean plus and minus three standard deviations, fixed when the scanner was accepted. Two
rules matter, and Exercise 30.3 has you write both.

- **The results under review never move the limits.** Limits computed from all results widen with
  every week of a drift, so a slow drift stays inside. In the exercise, a contrast falling 0.45 SD a
  week leaves the baseline's limits in week 7; with pooled limits it was still inside in week 11, 5
  SDs low.
- **A run finds what the limits let through.** A one-SD shift rarely leaves 3 SD limits (about one
  result in 44), but puts most results on one side of the mean. Seven in a row on one side is a
  finding: for a stable process the expected wait is 2^7 - 1 = 127 results, about two and a half
  years of weekly checks. Run rules come from statistical process control (the Western Electric
  rules use eight in a row and Nelson's rules nine); the length is part of the protocol.

The day in the life is this rule at work: the contrast left the baseline's limits, the recorded
protocol showed the filter had changed, and the update's record was corrected.

::: box-regulated
- **Image quality is a requirement with evidence.** SRS-IQ-004 is verified by measurement; its
  evidence names the measurement and its date, and is re-run when the reconstruction changes. The
  figures of merit it uses have requirements of their own (SRS-IQ-001 to SRS-IQ-003), verified by
  tests with known answers, because a wrong figure of merit would let a degraded image pass.
- **A control for H-13.** RC-44 measures the protocol with phantoms by tested methods and accepts
  it against limits; H-13's residual risk now names what it does not cover: 3D, real phantoms,
  the clinical protocols.
- **The tool.** `quality.py` and `fbp.py` are part of tool TL-31; its use and its evidence now
  include them (tool list).
- **The protocol is configuration.** The iterations, subsets, filter and pixel of a protocol are
  as much a part of the image as the code. A change to a default, as in the day in the life, is a
  change to be controlled and verified like a code change (assumption: confirm with team how
  reconstruction protocols are controlled at your organization and at the sites).
- **The standard's text.** A test report that claims NEMA NU 2 follows the edition's own text and
  states every deviation from it; this chapter's 2D adaptation is not a NEMA measurement.
:::

::: box-mistakes
- **A width counted in samples.** It jumps as the point moves. Interpolate, from a parabolic peak.
- **A resolution with a pixel wider than a third of it.** The pixel's width is measured. State the
  pixel with the result.
- **A resolution from OSEM, quoted as the scanner's.** It depends on the object, the iterations and
  the counts. Use FBP, or say what it is.
- **The background variability from the pixels.** It is the noise of a pixel, not of an object's
  mean. Use the regions' means, per size.
- **A contrast as the ratio of ratios.** It reads 0.25 with no contrast. Subtract one from both.
- **A region "around the rod".** The region changed the number by up to 0.4 here. Define it, size
  and position, in the protocol.
- **Limits from the results being judged.** A drift widens its own limits. Fix the baseline.
- **A figure of merit without its protocol.** Record the protocol with every result.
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

MiniDAQ's measurements are 2D and simulated. A scanner's specification also states what NEMA NU 2
measures beyond this chapter: axial and off-center resolution; sensitivity; count rate performance,
the noise-equivalent count rate and the scatter fraction (Chapter 11 measured all three on MiniDAQ);
the accuracy of the attenuation and scatter corrections, with a lung insert; and, for a
time-of-flight scanner, the timing resolution. A clinical evaluation adds task-based measures,
observers detecting lesions, which say more about diagnostic performance (assumption: confirm with
team which of these your scanner's design verification includes).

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

- Resolution, contrast recovery and noise trade against each other through the iterations, the
  filter and the pixel; a figure of merit without its protocol is not a specification.
- A width is read from a parabolic peak and linear interpolation, with pixels of at most a third
  of it, and refused when the profile does not fall on both sides.
- The resolution is measured by FBP with an unwindowed ramp, which has nothing to choose. MiniDAQ's
  tangential FWHM is 1.65 to 2.31 mm from 10 to 100 mm; the radial one grows to 5 mm at 100 mm
  from parallax; near the center it depends on the pixel and the point's position (0.76 to
  1.35 mm), because the bins are as wide as the response.
- OSEM's width of a point converges in one or two iterations and differs from FBP's; it describes
  the reconstruction, not the scanner.
- Contrast recovery is (hot / background - 1) / (true ratio - 1); background variability is the
  spread of twelve regions' means of each size, placed by a rule.
- From iteration 2 to 16, the 5 mm rod's contrast went from 0.43 to 0.87 and its variability from
  4.5% to 16.9%. The protocol, OSEM 4 x 8 with a 4 mm filter, gave the 12 mm rod 0.976 (SD 0.027)
  over six realizations.
- The region changes the number by up to 0.4, and the hottest pixel is the least repeatable choice.
- SRS-IQ-004 sets the limits, verified by measurement; a weekly check compares with limits from a
  fixed baseline and looks for runs.

## Further reading {.unnumbered}

- NEMA NU 2, *Performance Measurements of Positron Emission Tomographs*, National Electrical
  Manufacturers Association (the 2018 edition or later).
- IEC 61675-1, *Radionuclide imaging devices: Characteristics and test conditions, Part 1:
  Positron emission tomographs*.
- A. C. Kak and M. Slaney, *Principles of Computerized Tomographic Imaging*, IEEE Press, 1988,
  reprinted by SIAM, 2001: chapter 3 for filtered backprojection and the discrete ramp filter.
- W. W. Moses, "Fundamental limits of spatial resolution in PET", *Nuclear Instruments and Methods
  in Physics Research A* 648 (2011) S236 to S240.

