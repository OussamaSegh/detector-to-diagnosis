# Time of flight {#ch39}

::: box-why
Every coincidence carries the difference of its photons' arrival times, and every reconstruction
so far has thrown it away. That difference places the annihilation within a few centimeters along
its line, so the reconstruction converges faster and gives a quieter image. It also trusts the time
base to a few hundred picoseconds. This chapter adds time of flight to the reconstruction tool and
refuses it for runs whose clocks the monitor did not vouch for.
:::

**A day in the life.** With time of flight, the image quality phantom is smoother and its hot
spheres come up after two iterations instead of four. A week later, a large patient's scan shows a
faint streak crossing the liver and ending outside the body; without time of flight, nothing. The
run's record says the time base monitor was at alarm for 40 seconds, on six blocks fed by one
fan-out buffer. The reconstruction script had never read the record.

**Before you start.** Chapter 8 (time of flight in physics), Chapter 12 (the list-mode format and
the histogrammer's TOF bins), Chapter 26 (the timing calibration), Chapters 28 and 29 (OSEM and the
C++ projector) and Chapter 38 (the time base monitor). Reading: about 3 hours. Exercises: 7 hours.
Milestone: 4 hours. If time is short, do Exercise 39.2.

## What time of flight adds to a line

Chapter 8 gave the physics: a measured time difference τ places the annihilation at

ℓ = c τ / 2

from the line's middle, 15 mm for every 100 ps. Everybody gets the factor of two wrong once: each
photon's path changes by ℓ, so their difference changes by 2ℓ.

The error of τ is the coincidence time resolution (CTR, Chapter 8). Along the line it is a Gaussian
of FWHM c · CTR / 2: 45 mm for 300 ps, 75 mm for 500 ps, against a chord of 200 mm for MiniDAQ's
phantom and 400 mm for an adult's abdomen (Figure [](#fig-ch39-line)).

```{.figure #fig-ch39-line src="book/figures/tikz/ch39/line.tex" caption="What time of flight adds to a line of response. Without it, the event is anywhere on the chord through the object; with it, the time difference τ = t~a~ − t~b~ places the event c τ / 2 from the line's middle, towards b when τ is positive, within a Gaussian of FWHM c Δt / 2 (45 mm at 300 ps)." alt="Two scanner rings side by side, each with a patient disc and a line of response between crystals a and b. Left, titled without time of flight: the whole chord through the patient is highlighted, labeled the event is somewhere on the whole chord. Right, titled with time of flight: a Gaussian curve sits on the line, centered a distance c tau over 2 from the middle towards b, with its width marked 45 mm; notes say tau equals t a minus t b, tau positive means nearer b, and a Gaussian of FWHM c delta t over 2, 45 mm at 300 ps." width="95%"}
```

What that buys is less noise: each line's noise spreads over a few centimeters instead of its
whole chord. Chapter 8's estimate of the gain in signal-to-noise ratio, √(D / Δx), is 2.1 for
200 mm and 300 ps, at the center of a uniform object at convergence. MiniDAQ's simulated scanner
gives less.

Time of flight does not improve spatial resolution; it changes the statistics of the estimate, not
its sharpness (assumption: confirm with team what the product's timing resolution is and how it is
specified).

### What MiniDAQ already has

Most of what time of flight needs exists. The list mode (Chapter 12) stores `dt_ps`, the later
single's time less the earlier's, with `crystal_a` the earlier single. The histogrammer
(`minidaq::sino::Histogrammer`) bins τ with `minidaq_listmode sino --tof-bins K --tof-bin-ps w`. The
simulator draws each pair's time error with `--ctr` FWHM, 300 ps by default. The timing calibration
(Chapter 26) and the time base monitor (Chapter 38) keep the clocks where they belong.

What was missing: the projector of Chapters 28 and 29 spreads each line over its whole length, and
nothing reads the time base verdict. CR-0032 and ADR 0038 add both to the reconstruction tool,
`tools/recon` (TL-31). No shipped program and no data format changes.

### List mode or sinograms

**List mode** reconstruction evaluates a kernel for each event's own τ: exact, but a second
algorithm beside Chapter 28's OSEM. **TOF sinograms** keep the TOF bins as a third axis, and only
the projector changes. ADR 0038 takes the sinograms. τ is then known only to the bin's width, 100 ps
or 15 mm, small against the kernel's 45 mm, and the change stays in one class with a reference
implementation already in place (RC-43 of Chapter 29).

## The sign of τ

The sign of τ says which way along the line to go, and four places can flip it: the list mode, the
histogrammer's choice of ends, the projector's walk, and the image's y axis. A flip in any one puts
every event on the wrong side of its line's middle. The image still shows roughly the right object,
smeared as if by poor timing, and nothing crashes.

MiniDAQ fixes the sign in the histogrammer and makes everything else follow it:

- Each sinogram bin has two endpoints, a and b. Endpoint a is the bin's lower transaxial crystal,
  unless the bin's angle wrapped past 180 degrees (`lor_bin()`, Chapter 12), when it is the upper.
- τ = t~a~ − t~b~, whichever single came first. A positive τ means b's photon arrived first, so the
  annihilation is nearer b.
- Bin k of K, each w wide, holds τ in [(k − K/2) w, (k + 1 − K/2) w): with K odd, the middle bin is
  centered on zero.
- Along the direction (−sin φ, cos φ) of the bin's own angle φ, endpoint a lies at negative ℓ, and
  ℓ = c τ / 2.

The last rule was found, not chosen: it follows from how `lor_bin()` numbers views and radial bins,
and the end-to-end test below established it. The tool's Python binning (`tools/recon/sinogram.py`)
mirrors the histogrammer's integer arithmetic, so an event on a bin's edge lands in the same bin:

```{.python include="tools/recon/sinogram.py" snippet="tof-bins"}
```

So τ is −dt when the list mode's crystal a is the histogrammer's endpoint a, and +dt otherwise. A
delayed coincidence (Chapter 10) has its 100 ns delay removed first.

A convention is tested through the whole chain, because each piece can match its own description
while the descriptions disagree. `EndToEnd.test_tof_bins_agree_with_the_histogrammer` simulates a
point source at (60, −30) mm, bins it into 5 TOF bins of 250 ps with both the C++ histogrammer and
the Python binning, and requires them to agree count for count. Then, in each view, it compares the
mean position over the TOF bins with the source's position from geometry. The test requires a slope
within 0.08 of 0.95 and measured 0.98 (five wide bins cut the tails). A flipped sign gives −1, a
missing factor of two 2 or 0.5.

## A projector with time of flight

Chapter 29's `JosephProjector` walks each line one row or column at a time. Time of flight adds one
quantity per step, the position `t` along the line:

```{.cpp include="recon/src/joseph.cpp" snippet="walk"}
```

It costs one multiplication and one addition per step, measured from the foot of the line's
normal, which is the line's middle because both ends are on the ring.

### The kernel

For a step at t, the probability that its event lands in TOF bin j is the integral of the timing
Gaussian over the bin. With the bin's edges along the line at e~j~ and e~j+1~ and σ the Gaussian's
standard deviation along the line,

p~j~(t) = ½ [erf((e~j+1~ − t) / (√2 σ)) − erf((e~j~ − t) / (√2 σ))].

Three details matter:

- σ along the line is the CTR's σ times c / 2, the same factor of two as the position:
  σ = CTR / 2.3548 · c / 2, 19.1 mm for 300 ps.
- The edges along the line are the histogrammer's edges in τ, (j − K/2) w, times c / 2.
- Integrate, do not sample. The density at the bin's center times its width works only when bins
  are much narrower than the kernel (Exercise 39.2).

K bins need K + 1 calls of erf, and the probabilities sum to one because the sum telescopes.

Figure [](#fig-ch39-kernel) shows what the kernel does to one count in the image.

```{.figure #fig-ch39-kernel src="book/figures/plots/ch39/kernel.py" inputs="tools/recon/project.py" caption="One count backprojected with this chapter's projectors. Without time of flight it spreads along the whole line; with it, along a Gaussian centered on its bin, 40 mm from the line's middle, whose width is set by the CTR. TOF bins of 50 ps, so that the bin does not hide the kernel." alt="Four square images with a dotted circle of 120 mm radius. The first shows a bright straight line crossing the whole circle at 30 degrees. The next three show the same line reduced to a short bright segment centered 40 mm from the line's middle, about 90 mm long at a CTR of 600 ps, 45 mm at 300 ps and 22 mm at 150 ps." width="100%"}
```

```{.cpp include="recon/src/joseph.cpp" snippet="kernel"}
```

Only bins within six standard deviations are computed (probability above 10^−9^): about 16 of 21
bins of 100 ps at a line's middle.

### Forward and back

The forward projection of a line is K numbers. A step's two pixels share its position, so the
kernel is computed once per step:

```{.cpp include="recon/src/joseph.cpp" snippet="tof-forward"}
```

The back projection must be the exact adjoint, or OSEM converges to something else (Chapter 28),
so it uses the same kernel:

```{.cpp include="recon/src/joseph.cpp" snippet="back"}
```

The threads work as in Chapter 29, so the result does not depend on their number.

The numpy reference, `tools/recon/project.py`, computes the kernel of every step as one array of
shape (lines, steps, K). Numpy has no erf, so the tool uses Abramowitz and Stegun's formula 7.1.26,
within 1.5 × 10^−7^; forward and back share the values, so the adjoint holds to rounding.

```{.python include="tools/recon/project.py" snippet="tof"}
```

### What the tests check

The tests check properties that need no trust in the projector's own numbers:

- **The adjoint.** For random x and y, ⟨A x, y⟩ = ⟨x, A^T^ y⟩ to 10^−6^ relative, for both
  implementations (`TofProjector.BackIsTheAdjointOfForward`).
- **The sum over TOF bins.** A line's K bins add up to its projection without time of flight, for
  an object well inside the bins (`TheTofBinsAddUpToTheProjectionWithoutTof`); near the outer
  edges it loses its tails, as the histogrammer does. This ties the new projector to the old,
  validated one.
- **A point lies where its time of flight says.** Forward-project one pixel at (27, −23) mm; in
  every view, the mean position over the TOF bins is the pixel's position along that line, to
  1.5 mm (`APointLiesWhereItsTimeOfFlightSays`). With the end-to-end binning test, this fixes the
  sign from data to image.
- **The threads do not change the result**, and a projector with impossible timing (zero bins, a
  negative width or resolution) is refused when it is built.
- **The numpy and C++ projectors agree** to 10^−6^ relative, in both directions (`TofSameAsNumpy`):
  RC-43 extended to time of flight.

These are SRS-REC-007's tests. OSEM itself did not change; the multiplicative corrections get a
trailing axis (`mult[..., None]`), and randoms, flat in τ, are split over the bins by w / W.

## What time of flight gives

`measurements/ch39/tof.py` reconstructs with Chapter 28's OSEM, 8 subsets and 21 TOF bins of 100 ps
(2.1 ns, 315 mm along a line, the ring's diameter), on the machine named in
`measurements/ch39/tof.txt`.

### The timing resolution

A point source at the center, in air, for three settings of `--ctr`:

| Set, ps FWHM | Measured, ps FWHM | Prompts |
|---:|---:|---:|
| 200 | 207 | 67,954 |
| 300 | 307 | 67,450 |
| 500 | 497 | 67,292 |

The widths, from 20 ps bins, are within a few percent of the set values. The depth of interaction
adds about 65 ps in quadrature, 4 ps at 500 ps (Chapter 31). A real scanner's CTR is measured this
way (NEMA NU 2), and the timing calibration should report it (assumption: confirm with team where
the product's CTR comes from and how it is kept current).

### Noise at equal counts

The same data, reconstructed with and without time of flight: a uniform cylinder of radius 100 mm
in air, with a rod of radius 10 mm at (50, 0) mm at four times the background, about 2.8 million
prompts, simulated at 300 ps and at 500 ps. Each iteration is measured four ways: the rod's
**contrast recovery** (its excess over the background, divided by the true three, after an 8 mm
filter); the **noise** of the filtered background; the **background variability** of Chapter 30
(15 regions of radius 8 mm, unfiltered); and the **pixel noise** unfiltered.

At 300 ps, without time of flight and with it:

| Iteration | Contrast recovery | Noise, 8 mm filter | Background variability | Pixel noise, unfiltered |
|---:|---:|---:|---:|---:|
| 1 | 0.69 / 0.97 | 2.3% / 2.2% | 1.78% / 1.96% | 4.1% / 5.9% |
| 2 | 0.96 / 1.02 | 2.5% / 2.7% | 2.75% / 2.30% | 6.9% / 10.2% |
| 4 | 1.04 / 1.02 | 3.5% / 3.2% | 3.53% / 2.52% | 12.5% / 17.0% |
| 8 | 1.03 / 1.01 | 4.4% / 3.4% | 4.09% / 2.57% | 21.8% / 26.5% |
| 12 | 1.03 / 1.01 | 4.8% / 3.4% | 4.32% / 2.55% | 29.3% / 32.8% |

`measurements/ch39/tof.txt` has every iteration and the 500 ps run. Four things stand out.

**Time of flight converges faster.** After one iteration the rod has 97% of its contrast with time
of flight and 69% without, which needs three. For a clinical protocol this is the largest effect
(assumption: confirm with team how the product's protocol was chosen).

**At equal contrast, the background is quieter.** After 12 iterations the background variability
is 2.55% against 4.32%, a factor of 1.69; the filtered noise 3.4% against 4.8%, a factor of 1.39.
With time of flight both stop growing after about five iterations (Figure [](#fig-ch39-noise)).

**The unfiltered pixel is noisier with time of flight**: 32.8% against 29.3% at the twelfth
iteration. Time of flight puts each line's information into fewer pixels, so the image is rougher
at high frequencies and quieter at a lesion's scale. The first version of this measurement compared
raw pixel noise and concluded that time of flight makes images worse. Compare at the task's scale.

**The gain is below the estimate.** √(D / Δx) is 2.11 at 300 ps, and still 2.06 averaged over the 15
off-center regions (Exercise 39.4). The real reason is scale: the measures are finer than the 45 mm
localization, and the gain falls with scale, 1.69 for 16 mm regions, 1.39 for an 8 mm filter, below
1 for one pixel.

At 500 ps the filtered noise falls by 1.26 and the background variability by 1.11 after 12
iterations, against an estimate of 1.63. For the first six iterations the variability is even
higher with time of flight, whose image is further along; the curves meet at the sixth (3.00% and
2.99%). The two runs are separate simulations, so their images without time of flight differ too.

```{.figure #fig-ch39-noise src="book/figures/plots/ch39/noise.py" caption="The background variability of the cylinder at each OSEM iteration, without and with time of flight, at 300 ps and 500 ps. At 300 ps it stops growing after about five iterations with time of flight and keeps climbing without; at 500 ps the curves meet at the sixth iteration and the gain after it is small." alt="Two line plots side by side, background variability in percent against the OSEM iteration from 1 to 12. Left, timing resolution 300 ps: without TOF rises from 1.8 to 4.3 percent; TOF 300 ps rises from 2.0 to about 2.6 percent by iteration 4 and stays flat. Right, timing resolution 500 ps: without TOF rises from 1.3 to 3.5 percent; TOF 500 ps starts higher, 1.5 percent, meets the curve without TOF at iteration 6 near 3.0 percent, stays below it after, and ends at 3.1 percent." width="100%" inputs="measurements/ch39/tof.txt"}
```

After the first iteration the background's mean agrees within 0.7% at 300 ps and 0.2% at 500 ps:
time of flight changes the noise, not the activity. About 5% of the prompts, nearly all randoms,
fall outside the 21 TOF bins, and the per-bin randoms estimate accounts for them.

## What it asks of the time base

Anything else that adds to τ moves events along their lines, 15 mm for every 100 ps. What does it
cost when a block clock moves?

### A clock off, in an image

The measurement simulates a point source at (40, −25) mm and offsets some blocks' time stamps
afterwards, as a late block clock would:

```{.python include="measurements/ch39/tof.py" snippet="block-clock"}
```

Each case is reconstructed with 5 iterations, without and with time of flight at 300 ps. The
measure is the share of the image within 8 mm of the source.

| Offset, ps | Block 29, without TOF | Block 29, with TOF | A quarter, without TOF | A quarter, with TOF |
|---:|---:|---:|---:|---:|
| 0 | 100.0% | 100.0% | 100.0% | 100.0% |
| 100 | 100.0% | 100.0% | 100.0% | 100.0% |
| 250 | 100.0% | 100.0% | 100.0% | 99.1% |
| 400 | 100.0% | 99.6% | 100.0% | 86.0% |
| 800 | 100.0% | 99.5% | 100.0% | 82.0% |

Without time of flight nothing happens. With it, the answer depends on how many lines the offset
touches. Block 29 is in 2% of the source's coincidences, and moving those costs 0.4% of the image
near the source. A quarter of the scanner, the 18 blocks one branch of a clock tree might feed
(Chapter 38), touches 38%; at 400 ps the image loses 14% near the source, at 800 ps 18% (Figure
[](#fig-ch39-clock)).

```{.figure #fig-ch39-clock src="book/figures/plots/ch39/clock.py" caption="The share of a point source's image within 8 mm of the source, without and with time of flight at 300 ps, against the clock offset of block 29 alone and of a quarter of the scanner. Without time of flight nothing changes; with it, an offset of a quarter of the scanner moves 14% of the image away at 400 ps." alt="Line plot of the image within 8 mm of the source, in percent, against the clock offset from 0 to 800 ps. The curves without TOF stay at 100 percent for both cases. TOF with block 29 alone falls only to 99.5 percent at 800 ps. TOF with a quarter of the scanner, 18 blocks, stays near 100 percent up to 250 ps, then falls to 86 percent at 400 ps and 82 percent at 800 ps." width="85%" inputs="measurements/ch39/tof.txt"}
```

Only 14%, because OSEM finds the image that explains all lines together, and a displaced event's
line still passes through the source. The rest becomes a faint smear on one side, and that smear is
the danger: in a patient it lands on tissue with its own activity, and no reader can tell it apart.

A single block off by 400 ps, Chapter 38's day in the life, barely changes a point source's image.
It matters more for an object near that block and for quantitation, which is why ADR 0037 says a
time-of-flight scanner needs tighter limits.

### Refusing time of flight on a time base nobody vouched for

For a run whose time base moved, ADR 0038 refuses time of flight rather than correct the times: a
correction is a change with its own verification, the monitor's offsets carry tens of picoseconds of
error, and nothing corrects the interval in which the clock moved. A run without time of flight is
valid; a wrongly corrected one is an image that looks right. The rule is in one function:

```{.python include="tools/recon/chain.py" snippet="tof-guard"}
```

Three cases refuse, each with a message that says what to do instead:

- **No verdict at all.** A run whose monitor was off, or from a server before 2.0, has no `timing`
  in its record. The day in the life took absence of evidence as evidence of absence.
- **An interval at alarm.** The message names the blocks, for the service engineer.
- **A board's clock lost its lock** (RC-54 of Chapter 38). A relock on the same phase is harmless,
  but the record cannot tell.

`count` refuses `null`, a string or a negative number: an unknown number of lock losses is not
zero. A simulation passes, since its clocks are what the simulator was told.

The guard is SRS-REC-008, and with the sign convention it is RC-55, a new protective measure for
hazard H-13, "a reconstruction whose model differs from the measurement". It cannot see what the
monitor cannot (Chapter 38), and it trusts the record: the record's signature (Chapter 25) covers a
hand-edited one, and the configuration review a monitor set so loosely that nothing alarms.

## What it costs

One projection of 128 × 128 pixels onto all 192 views, with 21 TOF bins:

| Projector | Threads | Forward, s | Back, s |
|---|---:|---:|---:|
| without TOF | 1 | 0.022 | 0.023 |
| without TOF | 4 | 0.009 | 0.007 |
| TOF, 21 bins | 1 | 0.977 | 0.983 |
| TOF, 21 bins | 4 | 0.265 | 0.294 |

That is 43 to 44 times the time without time of flight on one thread, dominated by about 17 erf
calls per step. On four cores the forward projection scales better with time of flight (3.7
against 2.4), and the back projection about the same (3.3). The sinograms are K times larger: for
MiniDAQ's 2D sinogram (192 views of 227 radial bins), about 7 MB instead of 0.35 MB; a clinical 3D
TOF sinogram is gigabytes.

Tabulating the kernel, single precision, a tighter cut-off or list mode would each be faster, and
each is an approximation whose effect on the image must be measured (Chapter 29). MiniDAQ needs
none yet.

::: box-mistakes
- **The earlier single as endpoint a.** It makes τ always positive and hides the sign in which
  crystal is a; the histogrammer fixes a by geometry.
- **Splitting randoms over the TOF bins as if the bins covered the window.** Each bin gets w / W.
:::

## What this leaves out

List-mode TOF reconstruction, per-pair timing resolution, TOF scatter estimation and joint
attenuation and activity estimation (MLAA) are left out; the reviews in the further reading cover
each.

::: box-regulated
- **Risk control.** ISO 14971 clause 7.1: RC-55 is a protective measure for H-13's TOF sequences;
  its effectiveness is verified by the end-to-end test of the sign and by the guard's tests. It
  relies on RC-53 and RC-54 (Chapter 38) for what they detect, and inherits their residual: a
  constant offset from the start reaches a TOF image as a displacement, controlled by the timing
  calibration of Chapter 26.
- **Requirements.** IEC 62304 clause 5.2: SRS-REC-007 (the projector's kernel, bins and sign) and
  SRS-REC-008 (the guard), each with its tests, in SRS version 35.
- **Tool validation.** The reconstruction tool is a tool, TL-31, validated for its intended use by
  its tests (ISO 13485 clause 4.1.6, Chapter 16). The tests of the TOF projector are added to its
  validation; the measurement is evidence of performance, not of correctness.
- **Change control.** CR-0032 with its impact analysis: no software item of MiniDAQ changes, no
  data format changes, and the C++ library's interface gains additions only.
- **Claims.** A claim about the image quality of time of flight in a product's labeling is a
  performance claim, made with clinical or phantom data under a standard protocol (NEMA NU 2), not
  with a simulation like this chapter's.
- **Records of this chapter.** CR-0032, ADR 0038, SRS version 35, H-13 with RC-55,
  `measurements/ch39/`.
:::

::: box-askteam
1. What is our scanner's coincidence time resolution, how is it measured, and does the
   reconstruction use one value or one per crystal pair?
2. Does our reconstruction work in list mode or with TOF sinograms? How many TOF bins, of what
   width, and why?
3. Where in our code is the sign of τ fixed, and which test goes from data to image?
4. What timing limits does our time base monitor need for time of flight, per block and per board,
   and who decided them?
5. What does our reconstruction do with a run whose time base alarmed: refuse time of flight,
   correct it, or warn? Who signs that decision?
6. How many iterations does our clinical protocol use with time of flight, and was that chosen at
   equal contrast or at equal iterations?
7. How do we compare images with and without time of flight in verification: which metric, at
   which scale?
8. What does the labeling claim about time of flight, and what data support it?
:::

## Exercises {.unnumbered}

**Exercise 39.1 (E): Where along the line.** *Goal:* place an annihilation along its line of
response from the two arrival times, and find the TOF bin the histogrammer puts it in. *Time:* 1
hour. The starter, the acceptance tests and the hints are in `exercises/ch39/e1_where_on_the_line/`.

**Exercise 39.2 (M): The TOF kernel.** *Goal:* the weights with which a projector with time of
flight spreads a point on a line over the line's TOF bins, checked against a simulation of the
timing error. *Time:* 2 hours. The starter, the acceptance tests and the hints are in
`exercises/ch39/e2_tof_kernel/`.

**Exercise 39.3 (H): Block clock offsets from a point source.** *Goal:* measure each block's clock
offset from the coincidences of a point source at a known place, the measurement behind a timing
calibration. *Time:* 3 hours. The starter, the acceptance tests and the hints are in
`exercises/ch39/e3_block_offsets/`.

**Exercise 39.4 (M): How much time of flight should gain, and where.** *Goal:* the estimate of the
gain at every point of a uniform cylinder, from the chords of the lines through it, and for the
measurement's regions. *Time:* 1 hour. The starter, the acceptance tests and the hints are in
`exercises/ch39/e4_tof_gain/`.

## MiniDAQ milestone: time of flight on a trusted time base {.unnumbered}

::: box-milestone
**Goal.** The reconstruction tool reconstructs with time of flight, in its numpy reference and its
C++ projector, with the histogrammer's bins and sign; it refuses time of flight for a run whose
time base was not shown to hold.
**Start:** tag `ch38`. **End:** tag `ch39`.
:::

1. Write change request CR-0032 and ADR 0038; add SRS-REC-007 and SRS-REC-008 (SRS version 35), and
   RC-55 to H-13 with the TOF failures in its sequence.
2. Add the TOF binning to `tools/recon/sinogram.py` and the end-to-end test of the sign against the
   histogrammer.
3. Add `TofProjector` to `tools/recon/project.py`, with its tests: the adjoint, the sum over the TOF
   bins, a point where its time of flight says, a reconstruction of noiseless data.
4. Add `recon::Tof` and the TOF walk, kernel, forward and back to `JosephProjector`; bind them as
   `recon_cpp.TofProjector`; add the C++ tests and the comparison with numpy.
5. Add `check_time_base_for_tof` and `tof_sinograms` to `tools/recon/chain.py`, with their tests.
6. Measure (`measurements/ch39/`) and add Exercises 39.1 to 39.4.

**Definition of done.** `recon_tests`, `tools.recon` and `tools.recon_cpp` pass, including the
end-to-end test of the sign; `docs.srs`, `docs.trace`, `docs.changes` and `docs.risk` pass; the
sanitizer and static analysis builds are clean; every starter of the chapter fails. Tag `ch39`.

## Summary {.unnumbered}

- τ places an annihilation c τ / 2 from its line's middle, within 45 mm at 300 ps; the sign is
  fixed in the histogrammer and tested end to end.
- TOF sinograms change only the projector, whose kernel is integrated over each bin, the same
  forward and back.
- At 300 ps, time of flight reached the rod's contrast in one iteration instead of three and
  lowered the background variability by 1.69; compare at equal contrast and the task's scale.
- With time of flight, 18 blocks off by 400 ps moved 14% of a point's image away.
- The tool refuses time of flight without a clean time base verdict (RC-55); it costs about 44
  times a projection without.

## Further reading {.unnumbered}

- M. Conti, "State of the art and challenges of time-of-flight PET", *Physica Medica* 25(1), 2009:
  the gain, its estimate and its limits.
- S. Vandenberghe, E. Mikhaylova, E. D'Hoe, P. Mollet and J. S. Karp, "Recent developments in
  time-of-flight PET", *EJNMMI Physics* 3, 2016 (open access): detectors, reconstruction and
  clinical results.
- D. R. Schaart, "Physics and technology of time-of-flight PET detectors", *Physics in Medicine and
  Biology* 66(9), 2021: what limits the CTR and how it is measured.
- W. W. Moses, "Time of flight in PET revisited", *IEEE Transactions on Nuclear Science* 50(5),
  2003.

