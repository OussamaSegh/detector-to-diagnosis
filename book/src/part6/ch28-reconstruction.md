# Image reconstruction: from sinogram to image with OSEM {#ch28}

::: box-why
A sinogram is not a picture of the patient. Each bin counts the coincidences along one line, and the
image is the activity that best explains those counts. Almost every PET scanner finds it
iteratively: guess an image, compute the counts it would produce, compare with the measured ones,
correct the guess, repeat. As the DAQ lead you will not write the product's reconstruction, but you
will review it, feed it, test it and release it with your C++. This chapter builds a small one in
Python, in 2D, on MiniDAQ's data, with Chapter 27's corrections in its model. You will see an image
3.6% too small because of a wrong radius, a backprojector that was not its projector's transpose,
and why noise grows every iteration while contrast stops improving after three.
:::

**A day in the life.** A physicist compares the new reconstruction with a CT of the same phantom.
The hot rods near the edge of the field of view sit about 3 mm too close to the center; those near
the center are right. The images are sharp and the contrast is right, so nobody had noticed. The
cause is one number. The reconstruction draws each line between the front faces of its two crystals,
but photons are absorbed some millimeters inside, so the real lines lie further from the axis. An
off-center point source gives the effective radius in an afternoon. The fix is a parameter, recorded
with the scanner's calibration, and a test that fails if a point source lands in the wrong place.

**Before you start.** Chapter 8 (PET physics: lines of response, attenuation), Chapter 12 (the
sinogram and its binning), Chapter 27 (the corrections and `tools/recon`). You need Python 3 with
numpy, and the algebra of a matrix and its transpose. Reading: about 3 hours. Exercises: 4 hours.
Milestone: 5 hours. If time is short, do Exercises 28.1 and 28.2.

## The problem

### A model of the data

Number the sinogram bins i and the image pixels j. A decay in pixel j is detected in bin i with
probability `a_ij`; the system matrix A holds the scanner's geometry. With activity `x_j` per pixel,
a perfect scanner's mean trues in bin i are `(A x)_i`. The real scanner multiplies that by the bin's
normalization, attenuation and live fraction, and adds randoms and scatter (Chapter 27). Collect the
factors into `m_i` and the additions into `b_i`:

$$\bar y_i = m_i \, (A x)_i + b_i$$

The recorded counts `y_i` are Poisson with mean `ybar_i`, independent between bins. Reconstruction
is the inverse problem: given y, m, b and A, find x.

Two features decide everything that follows. The counts are Poisson, so a bin with many counts is
more certain than one with few, and a good estimate weights them so. And the corrections are part
of the mean, not the data: `y` is what was measured, and stays that way.

### Analytic or iterative

Filtered backprojection inverts the line integrals of an ideal, noiseless sinogram exactly: filter
each projection with a ramp, smear it back across the image, add the views. It is linear and fast,
and its noise and resolution are well understood. But it needs pre-corrected data, which has
negative bins where randoms were subtracted. And it treats every bin as equally certain, so
low-count images have streaks.

Figure [](#fig-ch28-backprojection) builds a backprojection up from a few views. A few views make a
star. Many views without a filter make a blur that falls off as 1/r around every object; the ramp
filter removes it.

```{.figure #fig-ch28-backprojection src="book/figures/plots/ch28/backprojection.py" inputs="tools/recon/project.py" caption="Backprojection, view by view, with the chapter's projector: a rod and a point forward-projected over 192 views without noise, then smeared back from 1, 4, 16 and 192 views, and last from 192 ramp-filtered views. Without the filter the sum is the object blurred by 1/r; with it, the object comes back." alt="Six square images in a row on a dark background. The object: a disk upper right and a small bright point lower left. One view summed: two vertical bright bands through the two objects. Four views: a pattern of crossing bands, brightest where they meet at the objects. Sixteen views: a star of thin rays around each object. All 192 views summed: two bright spots, each with a wide halo fading outward. All 192 views ramp-filtered: a sharp disk and a sharp point on a dark background, like the object."}
```

Iterative methods start from the model. Maximum-likelihood expectation maximization, MLEM (Shepp and
Vardi, 1982; Lange and Carson, 1984), finds the image whose expected counts make the measured ones
most probable. Its ordered-subsets version, OSEM (Hudson and Larkin, 1994), made it fast enough for
the clinic, and it or a variant reconstructs most clinical PET scanners since. This chapter builds
OSEM with the corrections in the model (ADR 0023).

## The lines of a sinogram

### Each bin's own line

The projector needs each bin's line: its normal angle `phi` and signed distance `s` from the axis,
so the line is `x cos(phi) + y sin(phi) = s`. MiniDAQ's ring has N = 384 crystals at angles
`(i + 1/2) 2 pi / N`. The pair (i, j) with `k = i + j + 1` and `d = j - i` has its normal at
`k pi / N` and lies at `s = R cos(d pi / N)`. Chapter 12's binning puts it in view v and radial bin
`r = d - N / 2`, so `s = -R sin(pi r / N)`.

One detail is easy to miss. Within a view, k is `2v` for odd r and `2v + 1` for even r: each of the
192 views interleaves two angles half a view apart. The header's angle is their mean. A projector
that used it for every bin would be up to `pi / (2N)` off, 0.23 degrees, or 0.4 mm at 100 mm from
the axis. `bin_lines` gives every bin its own angle:

```{.python include="tools/recon/project.py" snippet="lines"}
```

### Where the photons interact

R is the radius where lines meet the crystals. The obvious value is the front face, 150 mm. But a
511 keV photon travels some millimeters into the crystal before it interacts, so the real line runs
between two points below the faces. To find where, `measurements/ch28/reconstruct.py` reconstructs a
simulated point source at (40, -25) mm in air with the lines at two radii:

| Lines at radius | x found | y found | Distance from the axis, found / true |
|---|---:|---:|---:|
| 150 mm | 38.58 | -24.11 | 0.9645 |
| 156 mm | 40.11 | -25.06 | 1.0028 |

: A point source at (40, -25) mm, OSEM with 8 subsets, 10 iterations, 1 mm pixels
(`measurements/ch28/reconstruct.txt`, section 1).

At the front faces the point comes out 3.6% too close to the axis; at 156 mm, within 0.3%. The rest
of the chapter uses 156 mm. A real scanner's effective radius depends on its crystals and the angle
of incidence, and is measured the same way, with one or more point sources (assumption: confirm with
team how your scanner's geometry is calibrated, and whether the reconstruction models the depth of
interaction).

## A projector and its adjoint

### Joseph's method

For 192 views of 227 bins and a 128 x 128 image, the system matrix has 43,584 rows and 16,384
columns, almost all 0: a line crosses a few hundred pixels. A projector computes `A x` from the
geometry without storing A. Siddon's method (1985) computes the exact length of the line in every
pixel it crosses. Joseph's method (1982), used here, steps through the image one column at a time
(or one row, for a line nearer the x axis). At each step it interpolates linearly between the two
nearest pixels and weights by the step length:

```{.python include="tools/recon/project.py" snippet="joseph"}
```

The weights depend only on the geometry, so the class computes them once per view and keeps them:
89 MB for MiniDAQ's 2D sinogram and a 128 x 128 image, built in 0.3 s. A forward projection then
takes 54 ms and a backprojection 44 ms on the reference machine. Fine in 2D, much too slow in 3D,
where the oblique planes multiply the lines by the number of ring differences; Chapter 29 moves the
projector to C++. Figure [](#fig-ch28-joseph) shows the steps on a small grid.

```{.figure #fig-ch28-joseph src="book/figures/tikz/ch28/joseph.tex" caption="Joseph's method on a small grid. The line takes one step per column; at each step it reads the image between the two nearest pixel centers of that column and weights it by the step's length." alt="A grid of 7 by 5 pixels with their centers as dots. A rising line crosses it; in each column a dot marks where the line passes, joined by a dotted segment to the two nearest pixel centers above and below. Notes say each step takes the interpolated image times the step length, and that back() uses the same weights in reverse." width="75%"}
```

### The adjoint and the dot-product test

MLEM needs the projector A and its transpose `A^T`, the backprojection, which spreads each bin's
value over the pixels on its line with the same weights. They must be exactly a matrix and its
transpose. A nearly-right backprojection changes the fixed point: the image is no longer the
maximum-likelihood one, and nothing in it says so.

A test proves it without forming the matrix. For any image x and sinogram y,

$$\langle A x, y \rangle = \langle x, A^T y \rangle$$

and with random x and y the sides agree to rounding only if the backprojection is the adjoint.
`Projection.test_the_backprojector_is_the_adjoint` runs on every build. Exercise 28.1 has you write
the backprojection of a projector that splats each pixel onto its two nearest bins; the adjoint
gathers from the same two bins with the same weights:

```{.python include="exercises/ch28/e1_adjoint/solution/adjoint.py" snippet="back"}
```

A backprojection that takes the nearest bin looks just as reasonable and fails the test by 0.25%.
On a centered disc it converges to the right answer anyway, which is why the test exists.

Two more tests pin the geometry down. A disc projects to its chords. An off-center object lies on
its sinusoid, `s = x0 cos(phi) + y0 sin(phi)`, in every view; a projector with angles shifted by
half a view, or s reversed, fails it.

## MLEM

### The update

The log-likelihood of the counts, without the terms independent of x, is

$$L(x) = \sum_i \big( y_i \log \bar y_i - \bar y_i \big), \qquad \bar y_i = m_i (A x)_i + b_i$$

MLEM maximizes it with a multiplicative update. Each iteration computes the current image's expected
counts and the measured-to-expected ratio per bin. It backprojects the ratio weighted by `m`, and
divides by the sensitivity, the backprojection of `m` itself:

$$x_j \leftarrow \frac{x_j}{s_j} \sum_i m_i \, a_{ij} \, \frac{y_i}{\bar y_i}, \qquad s_j = \sum_i m_i \, a_{ij}$$

Where expected counts are too low, the ratio exceeds 1 and the pixels on those lines grow; where
too high, they shrink. At the maximum the backprojected ratio equals the sensitivity and the image
stops changing. The update has testable properties:

- a non-negative image stays non-negative, because every factor is;
- the likelihood never decreases, with or without `b` (Lange and Carson derive it);
- without the additive term, the expected total equals the measured total after every iteration, so
  MLEM neither loses nor invents counts.

The sensitivity is not a constant. A pixel near the edge lies on fewer lines than a central one, and
one whose lines cross block gaps reaches fewer measured bins. In Exercise 28.1 a corner pixel keeps
27.8 of its 36 views' weight. Dividing it by 36 takes it to 0.77 of its value in one iteration from
the truth, and to 0.15 after 30.

### The corrections in the model

`tools/recon/mlem.py` implements MLEM and OSEM together (OSEM below; with one subset it is MLEM):

```{.python include="tools/recon/mlem.py" snippet="osem"}
```

The corrections sit in three places: the expected counts `m A x + b`, the ratio weighted by `m`,
and the sensitivity. The counts `y` are never divided, subtracted or clipped. A bin with `m = 0` (in
a gap, or of a dead crystal) takes no part: its ratio is weighted by 0 and it adds nothing to the
sensitivity. `Reconstruction.test_unmeasured_bins_take_no_part` puts 1,000 counts in every such bin
and checks that the image does not change.

Figure [](#fig-ch28-loop) shows where each correction enters.

```{.figure #fig-ch28-loop src="book/figures/tikz/ch28/loop.tex" caption="One MLEM update. The measured counts are never changed: the corrections live in the expected counts, in the weighting of the ratio, and in the sensitivity." alt="A loop: image x, forward to the expected counts m A x plus b, the ratio of measured y to expected, backprojected with the weights m, divided by the sensitivity A transpose m, which multiplies x. A note says m holds normalization, attenuation and live fraction, b holds randoms and scatter, and a bin with m equal to 0 takes no part." width="90%"}
```

### What pre-correction costs

The alternative is to correct the data first, `(y - b) / m`, and run a plain MLEM. Exercise 28.2
does both on the same data and finds two failures.

The first is at low counts. With at most 1.3 trues and 2 randoms per bin, `y - b` is often negative.
Clipping to 0, as MLEM needs, raises the corrected sinogram's mean: its sum was 1.70 times the
unclipped one. Over 20 noise realizations the pre-corrected reconstruction put the excess outside
the object, at 2.3 times the model-based background, and the object came out 7% low. More iterations
did not help. The model-based mean over the object was within 0.7% of the truth.

The second is the gaps. Pre-correction can only set a bin with `m = 0` to 0, and to MLEM a 0 is a
measurement: no decay on that line. With every sixth radial bin unmeasured, the pre-corrected disc
came out in stripes, standard deviation 1.08 against 0.023 with the model, and its likelihood fell
in some iterations.

## OSEM

### Subsets of the views

Each MLEM iteration projects and backprojects every view once. OSEM splits the views into k subsets
and updates the image after each, with the same formula over the subset's views. One iteration still
costs one projection and backprojection of all views, but makes k updates. While each subset is a
fair sample of the data, k subset updates do about as much as k MLEM iterations:

| Updates | MLEM | OSEM | MLEM gain | OSEM gain | MLEM CRC | OSEM CRC |
|---:|---:|---:|---:|---:|---:|---:|
| 8 | 8 | 1 | -36 | 0 | 0.77 | 0.78 |
| 16 | 16 | 2 | 3,111 | 3,117 | 1.13 | 1.14 |
| 1 | 1 | | -295,185 | | 0.10 | |

: MLEM and OSEM with 8 subsets on the phantom of the next section; the log-likelihood relative
to OSEM's first iteration, and the CRC of the 12 mm rod. The MLEM and OSEM columns are numbers of
iterations (section 3 of the measurement).

One OSEM iteration of 8 subsets reaches the likelihood and contrast of 8 MLEM iterations, at the
cost of one. The last row shows what that cost buys in MLEM: one iteration, far behind.

A fair subset spreads over the whole half turn. MiniDAQ's 8 subsets of 192 views each hold every
eighth view, 7.5 degrees apart (`mlem.subsets`). Each subset also needs its own sensitivity, over
its own views. The full sensitivity divided by k is right only if every subset has as many views and
the same factors, and attenuation and gaps make `m` vary by view. Exercise 28.3 measures both
mistakes on 36 views in 5 subsets, which do not divide evenly. With interleaved subsets and their own
sensitivities, 4 iterations came within 0.39% rms of 20 MLEM iterations. Contiguous blocks, or the
full sensitivity over 5, each put it more than 3% away; both together, 21%.

OSEM gives up two properties of MLEM. Its likelihood can fall between iterations. And with noisy
data it does not in general converge to the maximum-likelihood image; it approaches it while the
subsets are many enough to be fast and few enough to be fair. So the number of subsets is a
reconstruction setting like the number of iterations, validated with it.

Figure [](#fig-ch28-subsets) shows what interleaved subsets look like.

```{.figure #fig-ch28-subsets src="book/figures/tikz/ch28/subsets.tex" caption="OSEM's subsets, drawn with 24 view directions in 4 subsets; MiniDAQ uses 192 views in 8. Every k-th view goes into a subset, so each subset spans the whole half turn." alt="Four circles, each crossed by six lines through its center at angles 30 degrees apart, offset by 7.5 degrees from one circle to the next, in four colors. Labels name subset 1 with views 0, 4, 8 and so on through subset 4 with views 3, 7, 11." width="80%"}
```

### How many subsets

If k fair subsets do the work of k MLEM iterations, why not one subset per view? The measurement ran
OSEM on the phantom of the next section with 1 (MLEM), 2, 4, 8, 16, 32 and 64 interleaved subsets of
the 192 views:

| Subsets | Views | Updates | Iterations | Log-likelihood | Noise | CRC 12 mm | CRC 5 mm |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 192 | 32 | 32 | 4,063 | 19.5% | 1.23 | 0.88 |
| 8 | 24 | 32 | 4 | 4,058 | 19.5% | 1.24 | 0.87 |
| 16 | 12 | 32 | 2 | 4,064 | 19.7% | 1.23 | 0.88 |
| 32 | 6 | 32 | 1 | 4,048 | 20.5% | 1.22 | 0.87 |
| 1 | 192 | 64 | 64 | 4,614 | 34.2% | 1.21 | 0.98 |
| 16 | 12 | 64 | 4 | 4,601 | 34.4% | 1.21 | 0.98 |
| 32 | 6 | 64 | 2 | 4,571 | 35.1% | 1.19 | 0.94 |
| 64 | 3 | 64 | 1 | 3,630 | 39.2% | 1.29 | 0.94 |

: OSEM with k interleaved subsets after the same number of image updates; the log-likelihood
relative to the first iteration of 8 subsets, the background noise (CoV), and the CRC of two rods
(`measurements/ch28/reconstruct.txt`, section 6, which also has 2 and 4 subsets and the tables at
equal iterations and at equal noise).

Up to 16 subsets the image depends on the number of updates, not how they were made. After 32
updates every row has 19.5 to 19.7% noise and a CRC of 1.23 to 1.24, and the likelihoods differ by 6
out of the 4,000 gained. Subsets of 12 views are still fair. At 32 subsets of 6 views the rows part:
more noise for less likelihood. At 64 subsets of 3 views each update follows its views too closely.
After one pass of 64 updates the image is 984 below MLEM in likelihood with 5 points more noise: it
no longer follows MLEM.

At equal noise the subsets change nothing either. The first iteration of each k that reaches the
19.5% of 4 iterations of 8 subsets has a CRC of 1.22 to 1.24 for the 12 mm rod and 0.87 to 0.90 for
the 5 mm rod, from MLEM to 32 subsets. Subsets buy time: one pass costs the same whatever k, so 32
updates took 32 passes as MLEM, 4 with 8 subsets and 2 with 16. They cost granularity: the
reconstruction can stop only every k updates, and with 64 the first stop is already at 39% noise.
MiniDAQ's 8 subsets stop finely enough to choose 4 iterations, well within the fair range. Exercise
28.4 makes that choice from a noise target.

## A phantom, iteration by iteration

### The data

`measurements/ch28` reconstructs a phantom on MiniDAQ's simulated scanner, with Chapter 27's
normalization and background. The phantom is an active cylinder of radius 80 mm in water of radius
90 mm, 20 MBq for 5 s, with three hot rods of radius 12, 8 and 5 mm at four times the background
concentration. Each rod is simulated as its own run and added, so each truth is known. The 2D
sinogram sums slices 20 to 74, where the object is axially uniform: 1,044,524 prompts, 684,140 of
them trues. The additive term `b`, 366,418 counts, is the singles randoms plus the scatter scaled to
the tails. `m` is the normalization times the attenuation of the water outline.

Two numbers measure the image. A rod's contrast recovery coefficient,
`CRC = (rod / background - 1) / (4 - 1)`, is 1 at the true contrast. The noise is the background's coefficient of variation (its
standard deviation over its mean) in a region away from the rods.

### Contrast and noise

| Iteration | Background noise | CRC 12 mm | CRC 8 mm | CRC 5 mm |
|---:|---:|---:|---:|---:|
| 1 | 7.2% | 0.78 | 0.57 | 0.25 |
| 2 | 11.0% | 1.14 | 1.03 | 0.54 |
| 3 | 15.3% | 1.23 | 1.22 | 0.75 |
| 4 | 19.5% | 1.24 | 1.27 | 0.87 |
| 8 | 34.2% | 1.22 | 1.25 | 0.96 |
| 16 | 56.1% | 1.24 | 1.22 | 0.92 |
| 32 | 80.6% | 1.25 | 1.23 | 0.86 |

: OSEM with 8 subsets on the phantom (`measurements/ch28/reconstruct.txt`, section 2).

The large rods reach their contrast by iteration 3, the smallest by iteration 8. Then contrast stops
changing and noise keeps growing: four times as much at iteration 32 as at 4. This is MLEM on noisy
data. Early iterations recover the low spatial frequencies, the object's shape; later ones the high
frequencies, which in noisy data are mostly noise. The maximum-likelihood image of noisy counts is
itself very noisy. So reconstruction stops early, at an iteration count chosen for the task, often
followed by a smoothing filter.

Figure [](#fig-ch28-montage) shows the same behavior in images.

```{.figure #fig-ch28-montage src="book/figures/plots/ch28/montage.py" caption="A phantom like the measurement's, simulated in numpy at about its counts and reconstructed with the chapter's own projector and osem(), 8 subsets. The shape is there by iteration 2 and the small rod by iteration 4; after that, mostly noise is added." alt="Eight panels. The phantom: a disc with three bright rods of 12, 8 and 5 mm. Its sinogram: three sinusoids over a broad band. Reconstructions at iterations 1, 2, 4, 8, 16 and 32, with background noise of about 8, 11, 20, 35, 56 and 78%: the rods sharpen by iteration 4 and the background becomes grainier with every iteration." width="100%" inputs="tools/recon/mlem.py"}
```

### How certain is one image?

CRCs above 1 look like a fault: an image should not exceed the object's contrast. The measurement
checked two things before believing them.

| Realization | Background noise | CRC 12 mm | CRC 8 mm | CRC 5 mm |
|---|---:|---:|---:|---:|
| a | 19.5% | 1.24 | 1.27 | 0.87 |
| b | 20.3% | 1.11 | 0.99 | 1.03 |
| a, trues only | | 1.15 | 1.16 | 0.97 |
| b, trues only | | 1.03 | 1.02 | 1.15 |

: Two independent realizations of the phantom at iteration 4, and their trues alone (section 2b
of the measurement).

A second, independent realization gives 1.11, 0.99 and 1.03 at iteration 4 where the first gives
1.24, 1.27 and 0.87: one image's CRC varies by about 0.1 between noise realizations. And the trues
alone, with no randoms, scatter or estimates of them, give the 12 mm rod a CRC 0.09 and 0.08 lower.
That is Chapter 27's scatter estimate, 14% high: it takes a little too much from the background and
raises the contrast. For the smaller rods the difference is within one realization's noise. The
algorithm itself recovers the contrast of noiseless data (`test_noiseless_data_give_the_object`).
One image is one sample. A claim about contrast or noise needs several realizations or phantom
acquisitions, which is what Chapter 30 does.

### The model without each correction

Leaving each term of `m` and `b` out shows what it does. The table gives the background's mean in
rings around the axis, each over the mean of the four rings, so a flat image gives 1.000:

| Model | 0 to 10 mm | 20 to 30 mm | 40 to 50 mm | 60 to 70 mm | CRC 12 mm |
|---|---:|---:|---:|---:|---:|
| all corrections | 1.007 | 0.977 | 0.978 | 1.037 | 1.24 |
| no attenuation | 0.657 | 0.729 | 0.994 | 1.620 | 1.53 |
| no scatter | 1.091 | 1.037 | 0.977 | 0.895 | 0.82 |
| no normalization | 0.940 | 0.959 | 0.996 | 1.105 | 1.26 |
| none | 0.705 | 0.801 | 1.027 | 1.466 | 0.99 |

: The background's profile after 4 iterations of 8 subsets (section 4 of the measurement).

Without attenuation the cylinder's center comes out at 0.66 and its edge at 1.62, the classic
uncorrected PET image: central lines cross the most water. Without scatter the center is too high
and the contrast too low, as scattered counts fill the space between the rods. Without the
normalization the profile tilts by about 16%, following Chapter 27's geometric factors. With all
corrections the background is flat within 4% from the center to 70 mm.

Figure [](#fig-ch28-model) draws the rows of the table.

```{.figure #fig-ch28-model src="book/figures/plots/ch28/model.py" caption="The background's profile with a correction left out of the model, from the table above. Without attenuation the center sinks and the edge rises; without scatter the profile tilts the other way and the contrast falls." alt="Ring mean over the mean of the rings at 5, 25, 45 and 65 mm. All corrections stays near 1. No attenuation rises from 0.66 to 1.62. No scatter falls from 1.09 to 0.90. No normalization rises from 0.94 to 1.11. None rises from 0.71 to 1.47. The legend gives the 12 mm rod's contrast recovery for each." width="80%" inputs="measurements/ch28/reconstruct.txt"}
```

### When to stop, and a filter

A Gaussian post-filter trades noise for resolution:

| Image | Background noise | CRC 12 mm | CRC 8 mm | CRC 5 mm |
|---|---:|---:|---:|---:|
| iteration 4 | 19.5% | 1.24 | 1.27 | 0.87 |
| iteration 4, 4 mm FWHM | 9.7% | 1.21 | 1.20 | 0.75 |
| iteration 4, 6 mm FWHM | 7.1% | 1.18 | 1.11 | 0.62 |
| iteration 32, 4 mm FWHM | 23.4% | 1.18 | 1.18 | 0.86 |
| iteration 32, 6 mm FWHM | 13.2% | 1.16 | 1.12 | 0.73 |

: A Gaussian post-filter (section 5 of the measurement).

A 4 mm filter halves the noise at iteration 4 and costs the smallest rod 0.12 of its CRC. Running to
iteration 32 with the same filter keeps the small rod's 0.86, at 23.4% noise, more than twice that
of iteration 4. The right combination depends on the image's purpose, the lesion sizes it must show
and the noise a reader accepts. It is not a software decision: iterations, subsets and filter are
protocol settings, set and validated with Chapter 30's image-quality measurements (assumption:
confirm with team who owns the reconstruction protocols and how a change to one is validated).

Figure [](#fig-ch28-crc) puts iterations and filters on one trade-off.

```{.figure #fig-ch28-crc src="book/figures/plots/ch28/crc.py" caption="OSEM on the phantom, iteration by iteration. Left, the likelihood and the noise both keep rising. Right, each rod's contrast against the noise: the contrast stops growing long before the noise does, and a post-filter (hollow markers) moves an image to the left at some cost in contrast." alt="Left: log-likelihood over iteration 1 rising steeply to about 4,000 by iteration 4 and slowly to 5,400 at 32, and background noise rising almost linearly from 7% to 81%. Right: contrast recovery against background noise for the 12, 8 and 5 mm rods; the large rods plateau near 1.23 from about 15% noise, the small rod peaks near 0.96 and falls slightly; hollow markers for filtered images sit at 7 to 23% noise with lower contrast." width="100%" inputs="measurements/ch28/reconstruct.txt"}
```

## Limits of this reconstruction: 2D, no TOF, no resolution model

`tools/recon` is 2D, for an axially uniform object, without time of flight or a detector resolution
model, and in numpy. A real reconstruction's next steps are fully 3D or rebinned data, time-of-flight
kernels, resolution modeling in the system matrix, and a compiled projector on many cores or a GPU.
They change the projector and the model, not the structure: a projector with its adjoint, an update
with the corrections in the model, subsets that each span the views. The tests carry over, and
Chapter 29 starts by moving the projector to C++ and running the same tests on both.

::: box-regulated
- **The reconstruction makes the image.** Its output is every image, and nobody checks it pixel
  by pixel, so here it is a tool of class T3 (TL-31), qualified by its tests on known data and its
  measurements on the simulator. In a product the reconstruction is usually a software item of
  its own, with its own safety class, requirements and verification (assumption: confirm with
  team where your reconstruction sits in the architecture and which class it has).
- **A wrong model gives a plausible image.** Hazard H-13 names the ways: a backprojector that is
  not the adjoint, lines at the wrong radius, pre-corrected data, gaps read as zeros. The controls
  are tests that fail for each of them (RC-41, RC-42), and the residual is whether the model fits
  the scanner, which only phantoms show.
- **The settings are part of the device.** The number of iterations and subsets, the filter, the
  pixel size and the effective radius of the lines each change the image. Each is recorded with
  the image it made, and a change to one is a change to validate, not a configuration tweak.
- **Requirements for an algorithm are testable properties.** SRS-REC-001 to SRS-REC-003 do not say
  "the image shall be good". They say what can be checked on every build: the adjoint, the
  model, the subsets. What "good" means is the image-quality specification of Chapter 30.
:::

::: box-mistakes
- **A backprojector that is almost the adjoint.** It looks right and converges to the wrong
  image. Run the dot-product test on every change of either.
- **A constant sensitivity.** Pixels near the edge and on the lines of the gaps lie on fewer
  measured lines. Backproject `m`.
- **One angle per view.** MiniDAQ's views interleave two angles half a view apart; use each bin's
  own.
- **The lines at the front faces.** Photons interact inside the crystals. Measure the effective
  radius with a point source.
- **Correcting the data before an iterative reconstruction.** Subtracted, divided and clipped
  data is not Poisson, and its gaps are read as zeros. Put the corrections in the model.
- **Contiguous subsets, or the full sensitivity over k.** A subset must span the half turn, and
  each needs its own sensitivity.
- **More iterations are better.** After the contrast is recovered they only add noise.
- **Judging a reconstruction from one image.** The CRC of one realization varied by 0.1. Use
  several, and the noiseless case for the model.
:::

::: box-askteam
1. Which reconstruction does the product use (OSEM, a regularized method, time of flight,
   resolution modeling), in 2D, rebinned or fully 3D, and on which hardware?
2. How are the corrections passed to it: in the model, applied to the data, or some of each?
3. How was the scanner's geometry calibrated, including the depth of interaction, and where is
   the effective radius kept?
4. Which numbers of iterations and subsets, and which filters, are validated, for which
   protocols? Who may change them?
5. Does the reconstruction have a dot-product test, and does it run on every build?
6. How is the reconstruction verified against phantoms, and how often?
7. Where does the reconstruction sit in the architecture, and which safety class does it have?
:::

## Exercises {.unnumbered}

**Exercise 28.1 (M): A backprojector that is the adjoint of its projector.** *Goal:* write the
backprojection and the sensitivity that MLEM needs for a given projector, so that the pair is
exactly a matrix and its transpose. *Time:* 60 minutes. The starter, the acceptance tests and the
hints are in `exercises/ch28/e1_adjoint/`.

**Exercise 28.2 (M): The corrections in the model.** *Goal:* reconstruct counts with multiplicative
and additive corrections per bin, with the corrections in the model, and measure what correcting the
data first costs. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch28/e2_model/`.

**Exercise 28.3 (E): Ordered subsets.** *Goal:* speed up MLEM with subsets, chosen and weighted so
that 4 iterations of 5 subsets reach what 20 iterations of MLEM reach. *Time:* 45 minutes. The
starter, the acceptance tests and the hints are in `exercises/ch28/e3_subsets/`.

**Exercise 28.4 (M): When to stop OSEM, from a noise target.** *Goal:* choose the number of
iterations the way the chapter does, from the noise of a uniform region after each iteration, and
refuse subsets too small to be fair. *Time:* 1 hour. The starter, the acceptance tests and the hints
are in `exercises/ch28/e4_stopping/`.

## MiniDAQ milestone: the reconstruction {.unnumbered}

::: box-milestone
**Goal.** `tools/recon` reconstructs a 2D image from a run with OSEM and the corrections of
Chapter 27 in its model, its projector is proven the adjoint, its geometry is measured with a
point source, and its contrast and noise are measured on a phantom. **Start:** tag `ch27`.
**End:** tag `ch28`.
:::

1. Write change request CR-0014 and ADR 0023; add SRS-REC-001 to SRS-REC-003 (SRS version 17),
   hazard H-13 with RC-41 and RC-42, and tool TL-31; update the architecture description
   (version 14).
2. Add `project.bin_lines` and `project.Projector` with the tests of class `Projection`: the two
   angles of a view, the adjoint, a disc's chords, an off-center sinusoid.
3. Add `mlem` with the tests of class `Reconstruction`: the likelihood, MLEM as one subset, the
   speed of subsets, noiseless data, unmeasured bins, the subsets.
4. Add `chain`, the corrections of Chapter 27 as steps on whole runs, and the measurement
   `measurements/ch28/reconstruct.py`, which reuses Chapter 27's runs.
5. Add Exercises 28.1 to 28.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; the trace matrix shows SRS-REC-001 to SRS-REC-003 verified; the point source comes out
within 1% of its distance from the axis at the measured radius; the phantom's background is flat
within 5% with all corrections; every starter of the chapter fails. Tag `ch28`.

## Summary {.unnumbered}

- The counts of each bin are Poisson with mean `m A x + b`: the system matrix for the geometry,
  `m` for the normalization, attenuation and live fraction, `b` for the randoms and scatter.
- Each bin has its own line. MiniDAQ's views interleave two angles, and the lines are at an
  effective radius of 156 mm, not the 150 mm of the front faces: there the point source came out
  3.6% too close to the axis, at 156 mm within 0.3%.
- Joseph's projector, matrix-free, with the backprojection its exact adjoint, proven by the
  dot-product test on every build. In numpy, 54 ms forward and 44 ms back for one 2D sinogram.
- MLEM multiplies the image by the backprojected ratio of measured to expected counts over the
  sensitivity. With the corrections in the model the counts stay as measured and unmeasured bins
  take no part. Pre-corrected data biased a low-count background 2.3 times as much and turned the
  gaps into stripes.
- OSEM with 8 interleaved subsets, each with its own sensitivity, reaches in one iteration what
  MLEM reaches in 8.
- On the phantom, the contrast is reached by iteration 3 to 8 and the noise grows from 19.5% at
  iteration 4 to 80.6% at 32. One image's CRC varies by 0.1 between realizations; the scatter
  estimate adds about 0.08 to the largest rod's. The iterations, subsets and filter are protocol
  settings.
- TL-31, hazard H-13 with RC-41 and RC-42, and SRS-REC-001 to SRS-REC-003 put the reconstruction
  under the same change control as the acquisition.

## Further reading {.unnumbered}

- L. A. Shepp and Y. Vardi, "Maximum likelihood reconstruction for emission tomography", *IEEE
  Transactions on Medical Imaging* 1(2), 1982: the MLEM algorithm for emission tomography.
- K. Lange and R. Carson, "EM reconstruction algorithms for emission and transmission
  tomography", *Journal of Computer Assisted Tomography* 8(2), 1984: the derivation and the
  properties of the update, including the monotone likelihood.
- H. M. Hudson and R. S. Larkin, "Accelerated image reconstruction using ordered subsets of
  projection data", *IEEE Transactions on Medical Imaging* 13(4), 1994: OSEM, and how to choose
  the subsets.
- P. M. Joseph, "An improved algorithm for reprojecting rays through pixel images", *IEEE
  Transactions on Medical Imaging* 1(3), 1982: the projector of this chapter.

