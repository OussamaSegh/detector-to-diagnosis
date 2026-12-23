# Image reconstruction: from sinogram to image with OSEM {#ch28}

::: box-why
Compared with a CT of the same phantom, hot rods near the edge sit about 3 mm too close to the
center: lines were drawn between crystal front faces, but photons are absorbed millimeters inside.
You will not write the product's reconstruction, but you will review, feed, test and release it.
This chapter builds a small iterative one in 2D Python with Chapter 27's corrections. On the way it
meets an image 3.6% too small from a wrong radius, a backprojector that was not its projector's
transpose, and noise that grows after contrast stops improving.
:::

**Before you start.** Chapter 8 (PET physics: lines of response, attenuation), Chapter 12 (the
sinogram and its binning), Chapter 27 (the corrections and `tools/recon`), and a matrix and its
transpose. Reading: about 3 hours. Exercises: 4 hours.
Milestone: 5 hours. If time is short, do Exercises 28.1 and 28.2.

## The problem

### A model of the data

A decay in pixel j is detected in bin i with probability `a_ij`, the system matrix A. With activity
`x_j`, a perfect scanner's mean trues are `(A x)_i`. Chapter 27's normalization, attenuation and
live fraction multiply it (`m_i`), randoms and scatter add (`b_i`):

$$\bar y_i = m_i \, (A x)_i + b_i$$

The counts `y_i` are independent Poisson with mean `ybar_i`; given y, m, b and A, find x. Two
features decide what follows: a bin with many counts is more certain and should weigh more, and the
corrections are part of the mean, not the data. `y` stays as measured.

### Analytic or iterative

Filtered backprojection inverts the line integrals of a noiseless sinogram exactly: ramp-filter each
projection, smear it back, add the views. It is linear and fast, but needs pre-corrected data with
negative bins, and weighs every bin alike, so low-count images streak.
Figure [](#fig-ch28-backprojection) builds it up: a few views make a star, many unfiltered views a
1/r blur, which the ramp removes.

```{.figure #fig-ch28-backprojection src="book/figures/plots/ch28/backprojection.py" inputs="tools/recon/project.py" caption="Backprojection, view by view, with the chapter's projector: a rod and a point forward-projected over 192 views without noise, then smeared back from 1, 4, 16 and 192 views, and last from 192 ramp-filtered views. Without the filter the sum is the object blurred by 1/r; with it, the object comes back." alt="Six square images in a row on a dark background. The object: a disk upper right and a small bright point lower left. One view summed: two vertical bright bands through the two objects. Four views: a pattern of crossing bands, brightest where they meet at the objects. Sixteen views: a star of thin rays around each object. All 192 views summed: two bright spots, each with a wide halo fading outward. All 192 views ramp-filtered: a sharp disk and a sharp point on a dark background, like the object."}
```

Maximum-likelihood expectation maximization, MLEM (Shepp and Vardi, 1982; Lange and Carson, 1984),
finds the image whose expected counts make the measured ones most probable. Its ordered-subsets
version, OSEM (Hudson and Larkin, 1994), made it fast enough for the clinic. This chapter builds
OSEM with the corrections in the model (ADR 0023).

## The lines of a sinogram

### Each bin's own line

Each bin's line is `x cos(phi) + y sin(phi) = s`. MiniDAQ's ring has N = 384 crystals at angles
`(i + 1/2) 2 pi / N`. The pair (i, j) with `k = i + j + 1` and `d = j - i` has its normal at
`k pi / N` and lies at `s = R cos(d pi / N)`. Chapter 12's binning puts it in view v and radial bin
`r = d - N / 2`, so `s = -R sin(pi r / N)`.

Within a view, k is `2v` for odd r and `2v + 1` for even r: each of the 192 views interleaves two
angles half a view apart. Using the header's mean angle would be up to `pi / (2N)` off, 0.23
degrees, or 0.4 mm at 100 mm. `bin_lines` gives every bin its own angle:

```{.python include="tools/recon/project.py" snippet="lines"}
```

### Where the photons interact

R is not the front face's 150 mm: a 511 keV photon interacts millimeters inside the crystal.
`measurements/ch28/reconstruct.py` reconstructs a point source at (40, -25) mm in air at two radii:

| Lines at radius | x found | y found | Distance from the axis, found / true |
|---|---:|---:|---:|
| 150 mm | 38.58 | -24.11 | 0.9645 |
| 156 mm | 40.11 | -25.06 | 1.0028 |

: A point source at (40, -25) mm, OSEM with 8 subsets, 10 iterations, 1 mm pixels
(`measurements/ch28/reconstruct.txt`, section 1).

At the front faces the point is 3.6% too close to the axis; at 156 mm, which the chapter uses,
within 0.3%. A real scanner's effective radius is measured the same way
(ask your team how your scanner's geometry is calibrated, and whether the
reconstruction models the depth of interaction).

## A projector and its adjoint

### Joseph's method

For 192 views of 227 bins and a 128 x 128 image, A has 43,584 rows and 16,384 columns, almost
all of them 0. A projector computes `A x` without storing A. Siddon's method (1985) uses each line's exact
length in every pixel. Joseph's method (1982), used here, steps one column (or row) at a time,
interpolating between the two nearest pixels. The core of `_weights` in `tools/recon/project.py`:

```{.python include="tools/recon/project.py" from="if along_x:   # one step per column" to="w = np.where((o >= 0)"}
```

The weights are computed once per view: 89 MB, built in 0.5 s. A forward projection then takes
57 ms and a backprojection 49 ms (`measurements/ch29/projector.txt`). That is fine in 2D but far too slow in 3D; Chapter 29 moves the projector to
C++. Figure [](#fig-ch28-joseph) shows the steps.

```{.figure #fig-ch28-joseph src="book/figures/tikz/ch28/joseph.tex" caption="Joseph's method on a small grid. The line takes one step per column; at each step it reads the image between the two nearest pixel centers of that column and weights it by the step's length." alt="A grid of 7 by 5 pixels with their centers as dots. A rising line crosses it; in each column a dot marks where the line passes, joined by a dotted segment to the two nearest pixel centers above and below. Notes say each step takes the interpolated image times the step length, and that back() uses the same weights in reverse." width="75%"}
```

### The adjoint and the dot-product test

MLEM needs A and its exact transpose `A^T`, the backprojection. A nearly-right backprojection
silently changes the fixed point. A test proves it without forming the matrix. For any x and y,

$$\langle A x, y \rangle = \langle x, A^T y \rangle$$

and with random x and y the sides agree to rounding only for the adjoint
(`Projection.test_the_backprojector_is_the_adjoint`, every build). In Exercise 28.1 the adjoint of
a two-bin splat gathers from the same two bins:

```{.python include="exercises/ch28/e1_adjoint/solution/adjoint.py" snippet="back"}
```

A nearest-bin backprojection fails the test by 0.25%, yet converges right on a centered disc,
which is why the test exists. Two more tests pin the geometry: a disc projects to its chords, and an
off-center object lies on `s = x0 cos(phi) + y0 sin(phi)` in every view.

## MLEM

### The update

The log-likelihood of the counts, without the terms independent of x, is

$$L(x) = \sum_i \big( y_i \log \bar y_i - \bar y_i \big), \qquad \bar y_i = m_i (A x)_i + b_i$$

MLEM's multiplicative update backprojects the measured-to-expected ratio, weighted by `m`, and
divides by the sensitivity, the backprojection of `m`:

$$x_j \leftarrow \frac{x_j}{s_j} \sum_i m_i \, a_{ij} \, \frac{y_i}{\bar y_i}, \qquad s_j = \sum_i
m_i \, a_{ij}$$

Pixels on lines with too few expected counts grow, and the others shrink, until the backprojected
ratio equals the sensitivity. The box collects the properties a reviewer can test, with the
projector's tests above and the corrections' test below.

::: {.box-steps #steps-ch28 title="On the job: test a reconstruction"}
1. **Run the dot-product test** on the projector and its backprojection, on every build ("The
   adjoint and the dot-product test").
2. **Pin the geometry:** a disc projects to its chords, and an off-center object lies on its
   sinusoid in every view.
3. **Check MLEM's properties:** a non-negative image stays non-negative, the likelihood never
   decreases (Lange and Carson), and without `b` the expected total equals the measured total
   after every iteration.
4. **Check that unmeasured bins take no part** ("The corrections in the model").
:::

The sensitivity is not a constant: edge pixels and pixels on gap lines reach fewer measured bins.
In Exercise 28.1 a corner pixel keeps 27.8 of its 36 views' weight; dividing by 36 takes it to 0.77
of its value in one iteration from the truth, and to 0.15 after 30.

### The corrections in the model

`tools/recon/mlem.py` implements MLEM and OSEM together (OSEM below; with one subset it is MLEM).
The docstring of `osem` states the update; its loop is:

```{.python include="tools/recon/mlem.py" from="groups = subsets(" to="return x"}
```

The corrections sit in the expected counts, the ratio's weight and the sensitivity; `y` is never
divided, subtracted or clipped. A bin with `m = 0` (a gap, a dead crystal) takes no part:
`Reconstruction.test_unmeasured_bins_take_no_part` puts 1,000 counts in each and sees no change.
Figure [](#fig-ch28-loop) shows where each correction enters.

```{.figure #fig-ch28-loop src="book/figures/tikz/ch28/loop.tex" caption="One MLEM update. The measured counts are never changed: the corrections live in the expected counts, in the weighting of the ratio, and in the sensitivity." alt="A loop: image x, forward to the expected counts m A x plus b, the ratio of measured y to expected, backprojected with the weights m, divided by the sensitivity A transpose m, which multiplies x. A note says m holds normalization, attenuation and live fraction, b holds randoms and scatter, and a bin with m equal to 0 takes no part." width="90%"}
```

### What pre-correction costs

Exercise 28.2 also runs plain MLEM on pre-corrected data, `(y - b) / m`, and finds two failures. At
low counts (at most 1.3 trues and 2 randoms per bin) `y - b` is often negative, and clipping to 0
made the sum 1.70 times the unclipped one. Over 20 realizations the excess went outside the object,
at 2.3 times the model-based background. The object came out 7% low, where the model-based mean
was within 0.7%. And a gap bin can only be set to 0, which MLEM reads as a measurement: with every
sixth radial bin unmeasured the disc came out in stripes, with a standard deviation of 1.08 against 0.023.

## OSEM

### Subsets of the views

OSEM splits the views into k subsets and updates after each. An iteration costs the same as MLEM's
but makes k updates, and while each subset is fair they do about as much as k MLEM iterations:

| Updates | MLEM | OSEM | MLEM gain | OSEM gain | MLEM CRC | OSEM CRC |
|---:|---:|---:|---:|---:|---:|---:|
| 8 | 8 | 1 | -36 | 0 | 0.77 | 0.78 |
| 16 | 16 | 2 | 3,111 | 3,117 | 1.13 | 1.14 |
| 1 | 1 | | -295,185 | | 0.10 | |

: MLEM and OSEM with 8 subsets on the phantom of the next section; the log-likelihood relative
to OSEM's first iteration, and the CRC of the 12 mm rod. The MLEM and OSEM columns are numbers of
iterations (section 3 of the measurement).

One OSEM iteration of 8 subsets reaches 8 MLEM iterations at the cost of one.

A fair subset spans the half turn: each of MiniDAQ's 8 holds every eighth view, 7.5 degrees apart
(`mlem.subsets`), with its own sensitivity, since attenuation and gaps make `m` vary by view. In
Exercise 28.3 (36 views, 5 subsets), interleaved subsets with their own sensitivities came within
0.39% rms of 20 MLEM iterations in 4. Contiguous blocks or the full sensitivity over 5 each put it
more than 3% away, and both together 21%.

OSEM's likelihood can fall between iterations, and with noisy data it need not converge to the
maximum-likelihood image. So the number of subsets is a setting validated like the iterations.
Figure [](#fig-ch28-subsets) shows interleaved subsets.

```{.figure #fig-ch28-subsets src="book/figures/tikz/ch28/subsets.tex" caption="OSEM's subsets, drawn with 24 view directions in 4 subsets; MiniDAQ uses 192 views in 8. Every k-th view goes into a subset, so each subset spans the whole half turn." alt="Four circles, each crossed by six lines through its center at angles 30 degrees apart, offset by 7.5 degrees from one circle to the next, in four colors. Labels name subset 1 with views 0, 4, 8 and so on through subset 4 with views 3, 7, 11." width="80%"}
```

### How many subsets

Why not one subset per view? The measurement ran the next section's phantom with 1 (MLEM), 2, 4,
8, 16, 32 and 64 interleaved subsets:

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

: OSEM with k interleaved subsets after the same number of image updates. The columns are the
log-likelihood relative to the first iteration of 8 subsets, the background noise (CoV), and the
CRC of two rods. Section 6 of `measurements/ch28/reconstruct.txt` also has 2 and 4 subsets and the
tables at equal iterations and at equal noise.

Up to 16 subsets the image depends only on the number of updates. After 32 updates, every row has 19.5 to
19.7% noise and a CRC of 1.23 to 1.24, and the likelihoods differ by 6 of the 4,000 gained. At 32
subsets of 6 views the rows part. At 64 subsets of 3 views, one pass is 984 below MLEM with 5
points more noise.

Take equal noise, the 19.5% of 4 iterations of 8 subsets. Every k up to 32 then gives a CRC of 1.22
to 1.24 for the 12 mm rod and 0.87 to 0.90 for the 5 mm rod. Subsets buy time (32 updates took 32
passes as MLEM, 4 with 8 subsets, 2 with 16) and cost granularity: with 64 the first stop is at 39%
noise. MiniDAQ's 8 subsets can stop at 4 iterations; Exercise 28.4 chooses from a noise target.

## A phantom, iteration by iteration

### The data

`measurements/ch28` uses Chapter 27's phantom (an active cylinder of radius 80 mm in water of
radius 90 mm, 20 MBq for 5 s). It adds three hot rods of radius 12, 8 and 5 mm at four times the
background, each simulated as its own run. The 2D sinogram sums slices 20 to 74: 1,044,524 prompts,
684,140 trues. `b`, 366,418 counts, is the singles randoms plus the tail-scaled scatter; `m` is the
normalization times the water outline's attenuation.

A rod's contrast recovery coefficient, `CRC = (rod / background - 1) / (4 - 1)`, is 1 at the true
contrast. The noise is the background's coefficient of variation away from the rods.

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

The large rods reach their contrast by iteration 3, the smallest by 8. Then noise keeps growing:
four times as much at 32 as at 4. Early iterations recover low spatial frequencies, later ones high
frequencies, mostly noise. So reconstruction stops early, often followed by a smoothing filter.
Figure [](#fig-ch28-montage) shows it in images.

```{.figure #fig-ch28-montage src="book/figures/plots/ch28/montage.py" caption="A phantom like the measurement's, simulated in numpy at about its counts and reconstructed with the chapter's own projector and osem(), 8 subsets. The shape is there by iteration 2 and the small rod by iteration 4; after that, mostly noise is added." alt="Eight panels. The phantom: a disc with three bright rods of 12, 8 and 5 mm. Its sinogram: three sinusoids over a broad band. Reconstructions at iterations 1, 2, 4, 8, 16 and 32, with background noise of about 8, 11, 20, 35, 56 and 78%: the rods sharpen by iteration 4 and the background becomes grainier with every iteration." width="100%" inputs="tools/recon/mlem.py"}
```

### How certain is one image?

CRCs above 1 look like a fault, so the measurement checked two things:

| Realization | Background noise | CRC 12 mm | CRC 8 mm | CRC 5 mm |
|---|---:|---:|---:|---:|
| a | 19.5% | 1.24 | 1.27 | 0.87 |
| b | 20.3% | 1.11 | 0.99 | 1.03 |
| a, trues only | | 1.15 | 1.16 | 0.97 |
| b, trues only | | 1.03 | 1.02 | 1.15 |

: Two independent realizations of the phantom at iteration 4, and their trues alone (section 2b
of the measurement).

One image's CRC varies by about 0.1 between realizations. The trues alone give the 12 mm rod a CRC
0.09 and 0.08 lower: Chapter 27's scatter estimate, 14% high, takes too much from the background.
Noiseless data give the object's contrast (`test_noiseless_data_give_the_object`). A claim about
contrast or noise needs several realizations, which is what Chapter 30 does.

### The model without each correction

Leaving out each term shows what it does. The background's mean in rings, over the four rings'
mean (flat gives 1.000):

| Model | 0 to 10 mm | 20 to 30 mm | 40 to 50 mm | 60 to 70 mm | CRC 12 mm |
|---|---:|---:|---:|---:|---:|
| all corrections | 1.007 | 0.977 | 0.978 | 1.037 | 1.24 |
| no attenuation | 0.657 | 0.729 | 0.994 | 1.620 | 1.53 |
| no scatter | 1.091 | 1.037 | 0.977 | 0.895 | 0.82 |
| no normalization | 0.940 | 0.959 | 0.996 | 1.105 | 1.26 |
| none | 0.705 | 0.801 | 1.027 | 1.466 | 0.99 |

: The background's profile after 4 iterations of 8 subsets (section 4 of the measurement).

Without attenuation the center is 0.66 and the edge 1.62. Without scatter the center is too high
and the contrast too low. Without normalization the profile tilts by about 16%. With all corrections, it is
flat within 4% to 70 mm. Figure [](#fig-ch28-model) draws the rows.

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

A 4 mm filter halves the noise at iteration 4 at a cost of 0.12 of the smallest rod's CRC; iteration 32 with
the same filter keeps 0.86 at 23.4% noise. The right combination depends on the lesions and the
noise a reader accepts. So iterations, subsets and filter are protocol settings, validated with
Chapter 30's measurements (ask your team who owns the reconstruction protocols and
how a change to one is validated). Figure [](#fig-ch28-crc) shows the trade-off.

```{.figure #fig-ch28-crc src="book/figures/plots/ch28/crc.py" caption="OSEM on the phantom, iteration by iteration. Left, the likelihood and the noise both keep rising. Right, each rod's contrast against the noise: the contrast stops growing long before the noise does, and a post-filter (hollow markers) moves an image to the left at some cost in contrast." alt="Left: log-likelihood over iteration 1 rising steeply to about 4,000 by iteration 4 and slowly to 5,400 at 32, and background noise rising almost linearly from 7% to 81%. Right: contrast recovery against background noise for the 12, 8 and 5 mm rods; the large rods plateau near 1.23 from about 15% noise, the small rod peaks near 0.96 and falls slightly; hollow markers for filtered images sit at 7 to 23% noise with lower contrast." width="100%" inputs="measurements/ch28/reconstruct.txt"}
```

## Limits of this reconstruction: 2D, no TOF, no resolution model

`tools/recon` is 2D numpy, without time of flight or a resolution model. Real reconstructions add 3D,
TOF kernels, resolution modeling and compiled projectors on many cores or a GPU (Chapters 29 and
48). These change the projector and the model, not the structure, and the tests carry over.

::: box-regulated
- **The reconstruction makes the image.** Here it is a class T3 tool (TL-31); in a product it is
  usually a software item with its own safety class (ask your team where your
  reconstruction sits in the architecture and which class it has).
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
- **Reporting iterations without subsets.** "4 iterations" means nothing without k; record updates
  or both numbers.
- **Comparing images at equal iterations.** Compare at equal noise, where the subsets changed
  nothing.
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
exactly a matrix and its transpose. *Time:* 60 minutes. Files: `exercises/ch28/e1_adjoint/`.

**Exercise 28.2 (M): The corrections in the model.** *Goal:* reconstruct counts with multiplicative
and additive corrections per bin, with the corrections in the model, and measure what correcting the
data first costs. *Time:* 60 minutes. Files:
`exercises/ch28/e2_model/`.

**Exercise 28.3 (E): Ordered subsets.** *Goal:* speed up MLEM with subsets, chosen and weighted so
that 4 iterations of 5 subsets reach what 20 iterations of MLEM reach. *Time:* 45 minutes. Files:
`exercises/ch28/e3_subsets/`.

**Exercise 28.4 (M): When to stop OSEM, from a noise target.** *Goal:* choose the number of
iterations the way the chapter does, from the noise of a uniform region after each iteration, and
refuse subsets too small to be fair. *Time:* 1 hour. Files: `exercises/ch28/e4_stopping/`.

## MiniDAQ milestone: the reconstruction {.unnumbered}

::: box-milestone
**Goal.** `tools/recon` reconstructs a 2D image from a run with OSEM and the corrections of
Chapter 27 in its model. Its projector is proven the adjoint, and its geometry is measured with a
point source. Its contrast and noise are measured on a phantom. **Start:** tag `ch27`.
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

**Definition of done.** `ci/run_all.sh` is green on all six presets, and static analysis reports
nothing. The trace matrix shows SRS-REC-001 to SRS-REC-003 verified. The point source comes out
within 1% of its distance from the axis at the measured radius. The phantom's background is flat
within 5% with all corrections, and every starter of the chapter fails. Tag `ch28`.

## Summary {.unnumbered}

- Counts are Poisson with mean `m A x + b`; keep the corrections in the model, never in the data.
- Measure the effective radius with a point source (156 mm, not the faces' 150 mm).
- The backprojection must be the exact adjoint; the dot-product test proves it on every build.
- Interleaved subsets with their own sensitivities make one OSEM iteration of 8 subsets worth 8 of
  MLEM.
- Contrast settles by iteration 3 to 8 while noise keeps growing; iterations, subsets and filter
  are protocol settings.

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

