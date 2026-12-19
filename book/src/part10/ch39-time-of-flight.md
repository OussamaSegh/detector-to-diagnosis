# Time of flight {#ch39}

::: box-why
Every coincidence MiniDAQ writes carries the difference of its two photons' arrival times, and
every reconstruction so far has thrown it away. That difference places the annihilation within a
few centimeters along its line instead of anywhere on the chord. The reconstruction converges
faster and gives a quieter image at the same counts. It also trusts the scanner's time base to a
few hundred picoseconds. This chapter adds time of flight to the reconstruction tool and refuses it
for runs whose clocks the monitor did not vouch for.
:::

**A day in the life.** The physicist reconstructs the same image quality phantom twice from one
list-mode file, without and with time of flight. The second image is smoother, and its hot spheres
come up after two iterations instead of four. A week later, a large patient's scan shows a faint
bright streak crossing the liver and ending outside the body. The image without time of flight
shows nothing. The run's record says the time base monitor was at alarm for 40 seconds, on six
blocks fed by one fan-out buffer. The reconstruction script had never read the record.

**Before you start.** Chapter 8 (time of flight in physics), Chapter 12 (the list-mode format and
the histogrammer's TOF bins), Chapter 26 (the timing calibration), Chapters 28 and 29 (OSEM and the
C++ projector) and Chapter 38 (the time base monitor). Reading: about 3 hours. Exercises: 7 hours.
Milestone: 4 hours. If time is short, do Exercise 39.2.

## What time of flight adds to a line

Chapter 8 gave the physics: an annihilation at a distance ℓ from the middle of its line sends one
photon ℓ further than the other, so they arrive with a time difference of 2ℓ / c. A measured
difference τ therefore places the annihilation at

ℓ = c τ / 2,

15 mm for every 100 ps. Everybody gets the factor of two wrong once: each photon's path changes by
ℓ, so their difference changes by 2ℓ.

A measured τ is not exact. Its error is the coincidence time resolution (CTR) of Chapter 8, close
to a Gaussian of a few hundred picoseconds full width at half maximum (FWHM). Along the line, that
is a Gaussian of FWHM c · CTR / 2: 45 mm for 300 ps, 75 mm for 500 ps. Without time of flight the
event is anywhere on the chord: 200 mm for MiniDAQ's phantom, 400 mm for an adult's abdomen. With
it, the event is within a few centimeters of one place (Figure [](#fig-ch39-line)).

```{.figure #fig-ch39-line src="book/figures/tikz/ch39/line.tex" caption="What time of flight adds to a line of response. Without it, the event is anywhere on the chord through the object; with it, the time difference τ = t~a~ − t~b~ places the event c τ / 2 from the line's middle, towards b when τ is positive, within a Gaussian of FWHM c Δt / 2 (45 mm at 300 ps)." alt="Two scanner rings side by side, each with a patient disc and a line of response between crystals a and b. Left, titled without time of flight: the whole chord through the patient is highlighted, labeled the event is somewhere on the whole chord. Right, titled with time of flight: a Gaussian curve sits on the line, centered a distance c tau over 2 from the middle towards b, with its width marked 45 mm; notes say tau equals t a minus t b, tau positive means nearer b, and a Gaussian of FWHM c delta t over 2, 45 mm at 300 ps." width="95%"}
```

What that buys is less noise. Without time of flight, each line's noise spreads over its whole
chord and adds up in every pixel it crosses. With it, the noise spreads over a few centimeters.
Chapter 8's estimate of the gain in signal-to-noise ratio is √(D / Δx), with D the object's size
and Δx the localization: 2.1 for 200 mm and 300 ps. That holds for the center of a uniform object
at convergence. This chapter measures what MiniDAQ's simulated scanner gives, which is less.

Time of flight does not improve spatial resolution. A Gaussian of 45 mm says nothing about a 5 mm
lesion that the lines' crossing angles do not already say. It changes the statistics of the
estimate, not its sharpness. Scanners with a CTR of a few tens of picoseconds, where Δx approaches
a lesion's size, are research instruments (assumption: confirm with team what the product's timing
resolution is and how it is specified).

### What MiniDAQ already has

Most of what time of flight needs was built earlier, because the data had to carry τ before
anybody could use it:

- **The list mode** (MDQ-L1, Chapter 12, and MDQ-L2 since Chapter 41) stores `dt_ps` for every
  coincidence: the later single's time less the earlier's, a signed integer of picoseconds.
  `crystal_a` is the earlier single.
- **The histogrammer** (`minidaq::sino::Histogrammer`, Chapter 12) bins τ into TOF bins with
  `minidaq_listmode sino --tof-bins K --tof-bin-ps w`, a third dimension of the sinogram.
- **The simulator** draws each pair's time error from a Gaussian of `--ctr` FWHM, 300 ps by
  default.
- **The timing calibration** (Chapter 26) removes each crystal's fixed delay; **the time base
  monitor** (Chapter 38) watches that the blocks' clocks stay where the calibration left them.

What was missing came after the histogrammer. The projector of Chapters 28 and 29 spreads each
line's counts over its whole length, and nothing reads the time base verdict before a
reconstruction. CR-0032 and ADR 0038 add both to the reconstruction tool, `tools/recon` (TL-31).
No shipped program and no data format changes.

### List mode or sinograms

A reconstruction can use time of flight in two forms. **List mode** works event by event: each
coincidence has its own line and τ, and the projector evaluates a kernel centered on exactly that
τ. It is exact, but it is a second algorithm next to Chapter 28's sinogram OSEM, with its own
subsets, corrections and tests. **TOF sinograms** keep the histogrammer's TOF bins as a third
axis, and the projector gives each step of a line a weight for each bin. OSEM, its subsets and the
corrections stay as they are; only the projector changes.

ADR 0038 takes the sinograms. The bins cost a little precision: τ is known only to the bin's
width, 100 ps or 15 mm, small against the kernel's 45 mm. In exchange, the change stays in one
class with a reference implementation and a comparison already in place (RC-43 of Chapter 29). And
existing list-mode data can be reconstructed as they are.

## The sign of τ

Before any kernel, a convention. The sign of τ says which way along the line to go, and at least
four places can flip it:

- the list mode, which stores the later time less the earlier;
- the histogrammer, which must decide which end of a line is which;
- the projector, which walks each line in some direction;
- the image, whose y axis points up in one convention and down in another.

A flip in any one puts every event on the wrong side of its line's middle. The result is still an
image of roughly the right object, smeared as if by poor timing. Nothing crashes.

MiniDAQ fixes the sign in the histogrammer and makes everything else follow it:

- Each sinogram bin has two endpoints, a and b. Endpoint a is the bin's lower transaxial crystal,
  unless the bin's angle wrapped past 180 degrees (`lor_bin()`, Chapter 12), when it is the upper.
- τ = t~a~ − t~b~, whichever single came first. A positive τ means b's photon arrived first, so the
  annihilation is nearer b.
- Bin k of K, each w wide, holds τ in [(k − K/2) w, (k + 1 − K/2) w): with K odd, the middle bin is
  centered on zero.
- Along the direction (−sin φ, cos φ) of the bin's own angle φ, endpoint a lies at negative ℓ, and
  ℓ = c τ / 2.

The last rule is the one the projector uses, and it was found, not chosen. It follows from how
`lor_bin()` numbers views and radial bins, and the end-to-end test below established it. The
tool's Python binning (`tools/recon/sinogram.py`) mirrors the histogrammer, including the integer
arithmetic of the bin index, so both put an event on a bin's edge in the same bin:

```{.python include="tools/recon/sinogram.py" snippet="tof-bins"}
```

The list mode's `dt_ps` is always positive for a prompt, and `crystal_a` is the earlier single. So
τ is −dt when the list mode's crystal a is the histogrammer's endpoint a, and +dt otherwise. A
delayed coincidence (Chapter 10) has a second single 100 ns late by construction. The delay comes
off first, and what is left spreads evenly over the window, as randoms should.

How do you test a convention? Not piece by piece: each piece can match its own description and the
chain still be wrong, because the descriptions disagree. The test goes through the whole chain.
`EndToEnd.test_tof_bins_agree_with_the_histogrammer` simulates a point source at (60, −30) mm with
`minidaq_sim`. It bins the list mode into 5 TOF bins of 250 ps with both the C++ histogrammer and
the Python binning, and checks they agree count for count. Then, for the line through the source in
each view, it compares the mean position of the counts over the TOF bins with the source's position
ℓ from geometry alone. The points fall on a straight line through zero. The test requires a slope
within 0.08 of 0.95 and measured 0.98; five wide bins cut the Gaussian's tails, pulling the mean
slightly toward the middle. A flipped sign gives −1, a missing factor of two 2 or 0.5. The test
runs with every build.

## A projector with time of flight

Chapter 29's `JosephProjector` walks each line across the image one row or column at a time, and
interpolates between the two pixels the line passes between. Time of flight adds one quantity per
step: where along the line the step is. The walk now passes that position, `t`, with the pixel and
its weight:

```{.cpp include="recon/src/joseph.cpp" snippet="walk"}
```

The position is linear in the step, so it costs one multiplication and one addition per step. It
is measured from the foot of the line's normal. Both ends of a line are on the ring, at the same
distance from the center, so that foot is the line's middle.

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

Neighboring bins share an edge, so K bins need K + 1 calls of erf. For a point well inside the
bins, the probabilities sum to one to rounding, because the sum telescopes.

Figure [](#fig-ch39-kernel) shows what the kernel does to one count in the image.

```{.figure #fig-ch39-kernel src="book/figures/plots/ch39/kernel.py" inputs="tools/recon/project.py" caption="One count backprojected with this chapter's projectors. Without time of flight it spreads along the whole line; with it, along a Gaussian centered on its bin, 40 mm from the line's middle, whose width is set by the CTR. TOF bins of 50 ps, so that the bin does not hide the kernel." alt="Four square images with a dotted circle of 120 mm radius. The first shows a bright straight line crossing the whole circle at 30 degrees. The next three show the same line reduced to a short bright segment centered 40 mm from the line's middle, about 90 mm long at a CTR of 600 ps, 45 mm at 300 ps and 22 mm at 150 ps." width="100%"}
```

```{.cpp include="recon/src/joseph.cpp" snippet="kernel"}
```

The kernel computes only the bins within six standard deviations of t, where the probability is
above 10^−9^. With 21 bins of 100 ps (15 mm each) and σ of 19 mm, that is about 16 bins at a line's
middle and fewer near its ends.

### Forward and back

The forward projection of a line with time of flight is K numbers instead of one. For each step,
the image value times the step's weight is spread over the bins by the step's kernel. A step's two
pixels share its position, so the kernel is computed once per step:

```{.cpp include="recon/src/joseph.cpp" snippet="tof-forward"}
```

The back projection must be the exact adjoint, or OSEM converges to something else (Chapter 28).
For each step it forms the weighted sum of the line's K bins with the same kernel, and adds it to
the step's two pixels:

```{.cpp include="recon/src/joseph.cpp" snippet="back"}
```

The threads work as in Chapter 29. Each takes a contiguous range of lines and writes the forward
projection's lines directly. Each adds its back projection into its own image, and the images are
summed in a fixed order, so the result does not depend on the number of threads.

The numpy reference, `tools/recon/project.py`, does the same with arrays. For each view it
computes the position of every step of every line, and the kernel of every step as one array of
shape (lines, steps, K). Numpy has no erf, so the tool uses Abramowitz and Stegun's formula 7.1.26,
within 1.5 × 10^−7^ of the exact value. Forward and back use the same values, so the adjoint holds
to rounding regardless.

```{.python include="tools/recon/project.py" snippet="tof"}
```

### What the tests check

A projector with time of flight has properties a test can check without trusting its own numbers:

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

These are SRS-REC-007's tests. OSEM itself did not change: `tools/recon/mlem.py` works on any
sinogram whose first axis is the view. The multiplicative corrections get a trailing axis
(`mult[..., None]`). Randoms are flat in τ, so their expected counts are split over the TOF bins by
each bin's share of the window, w / W.

## What time of flight gives

The measurement `measurements/ch39/tof.py` uses the simulator, the Python binning and this
chapter's C++ projectors. It reconstructs with Chapter 28's OSEM, 8 subsets and 21 TOF bins of
100 ps (2.1 ns, 315 mm along a line, the ring's diameter). The machine is named at the top of
`measurements/ch39/tof.txt`.

### The timing resolution

First, what the simulator gives. A point source at the center, in air, for three settings of
`--ctr`:

| Set, ps FWHM | Measured, ps FWHM | Prompts |
|---:|---:|---:|
| 200 | 207 | 67,954 |
| 300 | 307 | 67,450 |
| 500 | 497 | 67,292 |

The width is that of τ over every line through the center, from a histogram of 20 ps bins. It is
within a few percent of the set value. At 200 and 300 ps it is slightly more, because photons
interact at different depths in their crystals. That adds about 65 ps in quadrature, which at
500 ps is 4 ps, below what the bins show. A real scanner's CTR is measured this way (NEMA NU 2
gives the details). The reconstruction needs the value, and the timing calibration should report it
(assumption: confirm with team where the product's CTR comes from and how it is kept current).

### Noise at equal counts

Then the comparison that matters: the same data reconstructed with and without time of flight. The
phantom is a uniform cylinder of radius 100 mm in air, with a rod of radius 10 mm at (50, 0) mm at
four times the background's concentration: about 2.8 million prompts. It is simulated once at
300 ps and once at 500 ps. Each iteration is measured four ways:

- the rod's **contrast recovery**: its mean over the background's, less one, divided by the true
  three, after a Gaussian filter of 8 mm FWHM;
- the **noise** of the filtered image: the relative standard deviation of its background pixels;
- the **background variability** of Chapter 30: the relative standard deviation of the means of 15
  circular regions of radius 8 mm, on the unfiltered image;
- the **pixel noise** of the unfiltered image.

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
of flight and 69% without; without, it takes three. Each event starts near where it belongs, so
OSEM has less to undo. For a clinical protocol this is the largest effect: fewer iterations for
the same contrast (assumption: confirm with team how the product's protocol was chosen).

**At equal contrast, the background is quieter.** After 12 iterations the background variability
is 2.55% with time of flight and 4.32% without, a factor of 1.69. The filtered noise is 3.4% and
4.8%, a factor of 1.39. With time of flight both stop growing after about five iterations; without,
they keep climbing (Figure [](#fig-ch39-noise)).

**The unfiltered pixel is noisier with time of flight**, at every iteration: 32.8% against 29.3% at
the twelfth. This is not a fault; it is the trap of comparing images by one pixel's noise. Time of
flight puts each line's information into fewer pixels. The image converges to something sharper and
rougher at high frequencies, while its noise at the scale of a lesion is lower. Compare at the
scale of the task: a filter matched to the resolution, or regions the size of the lesions. The
first version of this measurement compared raw pixel noise and concluded that time of flight makes
images worse.

**The gain is below the estimate.** √(D / Δx) is 2.11 at 300 ps; the measured factors are 1.39 and
1.69. The estimate is for the center of a uniform object, at the localization's scale, at
convergence. Off-center regions have shorter chords, but that explains little here: averaged over
the 15 regions, the estimate is still 2.06 (Exercise 39.4). The real reason is scale. The measures
are finer than the 45 mm localization, and the gain falls with scale: 1.69 for 16 mm regions, 1.39
for an 8 mm filter, below 1 for one pixel. The estimate gives the order of magnitude; the
measurement goes into a document.

At 500 ps the gain shrinks, as it should: the filtered noise falls by 1.26 and the background
variability by 1.11 after 12 iterations, against an estimate of 1.63. For the first six iterations
the background variability is even higher with time of flight, because that image is further along
in its convergence. The curves meet at the sixth (3.00% and 2.99%) and cross before the seventh. At
equal iterations, early, time of flight at 500 ps seems to hurt; at equal contrast, it helps a
little. The two runs are separate simulations, so their images without time of flight differ too.

```{.figure #fig-ch39-noise src="book/figures/plots/ch39/noise.py" caption="The background variability of the cylinder at each OSEM iteration, without and with time of flight, at 300 ps and 500 ps. At 300 ps it stops growing after about five iterations with time of flight and keeps climbing without; at 500 ps the curves meet at the sixth iteration and the gain after it is small." alt="Two line plots side by side, background variability in percent against the OSEM iteration from 1 to 12. Left, timing resolution 300 ps: without TOF rises from 1.8 to 4.3 percent; TOF 300 ps rises from 2.0 to about 2.6 percent by iteration 4 and stays flat. Right, timing resolution 500 ps: without TOF rises from 1.3 to 3.5 percent; TOF 500 ps starts higher, 1.5 percent, meets the curve without TOF at iteration 6 near 3.0 percent, stays below it after, and ends at 3.1 percent." width="100%" inputs="measurements/ch39/tof.txt"}
```

After the first iteration, the background's mean agrees between the two reconstructions within
0.7% at 300 ps and 0.2% at 500 ps. That checks that time of flight changes the noise and not the
activity. About 5% of the prompts fall outside the 21 TOF bins. Nearly all are randoms, whose τ
spreads over the whole 4 ns window, and the per-bin randoms estimate accounts for them.

## What it asks of the time base

Anything that adds to τ and is not the photons' paths moves events along their lines: 15 mm for
every 100 ps. Chapter 26's calibration removes each crystal's fixed delay, and Chapter 38's monitor
watches that block clocks do not move during a run. What does it cost when they do?

### A clock off, in an image

The measurement simulates a point source at (40, −25) mm. Then it offsets the time stamps of some
blocks' singles after the fact, as a late block clock would have stamped them:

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

Without time of flight, nothing happens: no coincidence leaves the 4 ns window, and the
reconstruction never reads τ. With it, the answer depends on how many lines the offset touches.
Block 29 holds a single of 2% of the source's coincidences; moving those by 60 mm costs 0.4% of the
image near the source. A quarter of the scanner, the 18 blocks one branch of a clock tree might
feed (Chapter 38), touches 38% of the coincidences. At 400 ps the image loses 14% near the source,
at 800 ps 18% (Figure [](#fig-ch39-clock)).

```{.figure #fig-ch39-clock src="book/figures/plots/ch39/clock.py" caption="The share of a point source's image within 8 mm of the source, without and with time of flight at 300 ps, against the clock offset of block 29 alone and of a quarter of the scanner. Without time of flight nothing changes; with it, an offset of a quarter of the scanner moves 14% of the image away at 400 ps." alt="Line plot of the image within 8 mm of the source, in percent, against the clock offset from 0 to 800 ps. The curves without TOF stay at 100 percent for both cases. TOF with block 29 alone falls only to 99.5 percent at 800 ps. TOF with a quarter of the scanner, 18 blocks, stays near 100 percent up to 250 ps, then falls to 86 percent at 400 ps and 82 percent at 800 ps." width="85%" inputs="measurements/ch39/tof.txt"}
```

Why only 14%, when 38% of the coincidences moved by 60 mm? A reconstruction does not place each
event where its τ says; it finds the image that explains all the lines together. A displaced
event's line still passes through the source, and OSEM puts activity only where lines agree. Part
of the displaced counts returns to the point; the rest becomes a faint smear on one side. That
smear is the danger. It looks like activity, or a slightly blurred lesion, in an otherwise fine
image. In a patient it lands on tissue with its own activity, and no reader can tell it apart.

The measurement also shows what does *not* happen. A single block off by 400 ps, Chapter 38's day
in the life, barely changes a point source's image. It matters more for an object near that block,
and for quantitation in every case. That is why Chapter 38's limits are an assumption to confirm
for a time-of-flight scanner, and why ADR 0037 says such a scanner needs tighter ones.

### Refusing time of flight on a time base nobody vouched for

For a run whose time base moved, the reconstruction could correct the times with the monitor's
estimates, or refuse time of flight. ADR 0038 refuses, for three reasons:

- A correction of the data is a change with its own verification.
- The monitor's offsets are estimates, with standard deviations of tens of picoseconds per
  interval.
- Nothing corrects the interval in which the clock moved.

A run without time of flight is valid, with a known loss of noise performance. A run with wrongly
corrected times is an image that looks right.

The rule is in one function, which every reconstruction with time of flight goes through:

```{.python include="tools/recon/chain.py" snippet="tof-guard"}
```

Three cases refuse, each with a message that says what to do instead:

- **No verdict at all.** A run whose monitor was switched off, or from a server before 2.0,
  carries no `timing` in its record. Nobody watched the clocks, so nobody can say they held. The day
  in the life missed exactly this: absence of evidence taken as evidence of absence.
- **An interval at alarm.** The message names the blocks, which a service engineer needs to find
  the board.
- **A board's clock lost its lock** (RC-54 of Chapter 38), whatever the monitor saw. A relock on
  the same phase is harmless, but the record cannot tell the two apart.

`count` also refuses a count that is not a count: `null`, a string, a negative number. An unknown
number of lock losses is not zero.

A simulation passes: its record says so, and its clocks are what the simulator was told. The guard
is SRS-REC-008. With the sign convention, it is RC-55, a new protective measure for hazard H-13, "a
reconstruction whose model differs from the measurement". H-13's sequence now names both a wrong
sign of τ and a run whose block clocks moved.

The guard cannot see what the monitor cannot: a constant offset from the run's start, or a shift
below the warning limit. The timing calibration and daily quality control cover the first; the
monitor's limits, set without time of flight, decide the second. The guard also trusts the record.
A hand-edited record passes, and so does a monitor configured so loosely that nothing alarms. The
record's signature (Chapter 25) addresses the first, the protocol's configuration review the
second.

## What it costs

A projection with time of flight computes a kernel for every step and writes K numbers per line.
One projection of 128 × 128 pixels onto all 192 views, with 21 TOF bins, on the measurement's
machine:

| Projector | Threads | Forward, s | Back, s |
|---|---:|---:|---:|
| without TOF | 1 | 0.022 | 0.023 |
| without TOF | 4 | 0.009 | 0.007 |
| TOF, 21 bins | 1 | 0.977 | 0.983 |
| TOF, 21 bins | 4 | 0.265 | 0.294 |

That is 43 to 44 times the time without time of flight on one thread. The erf calls dominate:
about 17 per step, against one multiplication and one addition per pixel. On four cores the
forward projection scales better with time of flight (3.7 against 2.4): more work per line, same
memory traffic. The back projection, which ends by summing one image per thread, scales about the
same either way (3.3). The sinograms are K times larger. For MiniDAQ's 2D sinogram (192 views of
227 radial bins), that is about 7 MB instead of 0.35 MB in double precision. A fully 3D TOF
sinogram of a clinical scanner is gigabytes.

Well-known remedies exist, none of which MiniDAQ needs yet:

- tabulate the kernel, which depends only on the distance from a bin's center and the bin's width;
- compute it in single precision;
- cut off tighter than six standard deviations;
- in list mode, evaluate one kernel per event instead of per bin.

Each is an approximation whose effect on the image must be measured. Chapter 29's rule holds:
measure before optimizing, and keep the slow, obvious version as the reference. The numpy
projector is far slower, and the C++ one is tested against it to 10^−6^.

::: box-mistakes
- **c τ instead of c τ / 2.** Every conversion from picoseconds to millimeters along a line
  carries the factor ½. A missing one doubles every distance, and the image still looks plausible.
- **A sign that each piece gets right by its own description.** Only a test from simulated data to
  the image fixes the chain.
- **The earlier single as endpoint a.** It makes τ always positive and hides the sign in which
  crystal is a; the histogrammer fixes a by geometry.
- **Sampling the kernel at the bin's center.** Integrate over the bin; with bins as wide as the
  kernel, sampled weights do not even sum to one.
- **A back projection with a different kernel from the forward.** It breaks the adjoint, and OSEM
  converges to something else, slowly enough that nobody notices.
- **Comparing raw pixel noise.** Time of flight is rougher per pixel and quieter at a lesion's
  scale; compare at equal contrast and at the task's scale.
- **Comparing at equal iterations only.** Time of flight converges faster, so early on it can look
  noisier.
- **Splitting randoms over the TOF bins as if the bins covered the window.** Each bin gets w / W.
- **Using time of flight because the data have τ.** They have τ whether or not the clocks held;
  read the time base verdict first.
- **Correcting the times from the monitor's estimate.** That changes the data, needs its own
  verification, and misses the interval in which the clock moved.
:::

## What this leaves out

List-mode TOF reconstruction, per-pair timing resolution, TOF scatter estimation, joint
attenuation and activity estimation (MLAA), TOF consistency conditions and non-Gaussian kernels are
left out. So is the history of the first barium fluoride TOF scanners. The reviews by Conti, by
Vandenberghe and colleagues, and by Schaart in the further reading cover each.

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

- A time difference τ places an annihilation c τ / 2 from its line's middle, 15 mm per 100 ps,
  within a Gaussian of FWHM c · CTR / 2: 45 mm at 300 ps.
- MiniDAQ's list mode and histogrammer already carry τ; CR-0032 adds time of flight to the
  reconstruction tool as TOF sinograms, so only the projector changes.
- The sign is fixed in the histogrammer (τ = t~a~ − t~b~, endpoint a by geometry) and tested end to
  end from a simulated point source to the projector.
- The projector weights each step by a Gaussian integrated over each TOF bin, the same forward and
  back; its bins add up to the projection without time of flight.
- At 300 ps, time of flight reached the rod's contrast in one iteration instead of three and
  lowered the background variability by 1.69 after twelve; at 500 ps the gain was 1.11.
- The unfiltered pixel is noisier with time of flight; compare at equal contrast and at a lesion's
  scale.
- A clock offset does nothing without time of flight. With it, 18 blocks off by 400 ps moved 14% of
  a point's image away.
- The tool refuses time of flight for a run with no time base verdict, an interval at alarm or a
  lost lock (RC-55), and reconstructs it without.
- A projection with time of flight costs about 44 times one without, dominated by erf.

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

