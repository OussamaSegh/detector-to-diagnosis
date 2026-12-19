# Count-rate performance and dead time {#ch11}

::: box-why
Activity in the field of view is highest right after injection and falls over the following
hours. The DAQ must behave predictably across that range, and say how it behaved. Two numbers
decide it: the count-rate curve, and the activity at which some part of the chain saturates
first. Both are measured with NEMA NU 2, which physicists, regulators and competitors all read.
This chapter models dead time and pile-up, uses the noise-equivalent count rate to choose the
windows, and finds which part of MiniDAQ saturates first.
:::

**A day in the life.** The physicist plans the first count-rate test: a fluorine-18 line source
that starts at 600 MBq and decays overnight. Will the DAQ keep up, and will the counters say so
if it does not? You model the front end with the electronics engineer's 1 µs block dead time,
simulate the NEMA phantom from 5 to 1000 MBq, and replay the singles through the software at
their real rate. The software saturates near 70 M singles per second, beyond anything the front
end delivers. The Gigabit link saturates first, near 115 MBq, past the NECR peak near 70 MBq.
You add a second link and attach the model to the test plan.

**Before you start.** Chapter 3 (the pipeline and its latency report), Chapter 8 (trues, scatters
and randoms, the simulator), Chapter 9 (the link budget) and Chapter 10 (the sorter, its windows and
its multiples policies). Reading: about 3 hours. Exercises: 11 hours. Milestone: 4 hours.

## Dead time and pile-up

### The intuition

A detector channel is not always ready. After a photon arrives, the channel spends a while
integrating the light, digitizing the pulse and handing the event on: its *dead time* τ. A
second photon in that time is either lost, or its light adds to the first event's energy:
*pile-up*. At 1,000 photons per second and τ = 1 µs, a channel is busy 0.1% of the time. At
500,000 per second it is busy half the time, and the recorded rate no longer follows the
activity.

Which part of the scanner shares one dead time matters as much as τ. MiniDAQ's ring has 18,432
crystals; at 100 MBq of the NEMA-style source each sees about 900 singles per second. But a
block of crystals usually shares a light-sharing readout or an ASIC, and an event anywhere makes
the whole block busy. MiniDAQ's 72 blocks of 256 crystals each see about 230,000 singles per
second at 100 MBq: with a 1 µs block dead time, a busy fraction near 20%. The unit and its dead
time are properties of your front end (assumption: confirm with team); this chapter's 1 µs
block dead time shows the effects, it does not predict the real scanner.

### Two models

Two idealized models, from the counting statistics of Geiger counters (Knoll, Chapter 4),
bracket real electronics:

- **Non-paralyzable.** A recorded event makes the unit dead for τ; events in that time are lost
  and do not extend it. For a Poisson stream of true rate n, m = n / (1 + nτ), which grows
  towards 1/τ.
- **Paralyzable.** Every arriving event, recorded or not, makes the unit dead for τ. An event is
  recorded only if nothing arrived in the τ before it, so m = n e^(−nτ). The recorded rate peaks
  at 1/(eτ) at n = 1/τ, then falls.

A fixed conversion time behaves like the first; a wait for the signal to drop below a threshold
behaves like the second. Real front ends are often a mixture, measured, not assumed. Figure
[](#fig-ch11-models) applies both rules to the same eight photons.

```{.figure #fig-ch11-models src="book/figures/tikz/ch11/deadtime.tex" caption="The two dead-time models on the same arrivals. A non-paralyzable unit is dead for τ after each recorded event; a paralyzable unit is dead for τ after every arrival, so a burst keeps it dead." alt="Eight photon arrivals on a time line, and two rows below them. In the non-paralyzable row, each recorded photon starts a dead period of one tau, photons inside a dead period are crossed out as lost, and five of eight are recorded. In the paralyzable row, every arrival, recorded or not, extends the dead period, so the first four photons make one long dead period, and only three of eight are recorded." width="100%"}
```

```{.figure #fig-ch11-deadtime src="book/figures/plots/ch11/deadtime.py" caption="Left: recorded against true rate for one unit with Poisson arrivals, in units of 1/τ. The paralyzable curve has a maximum of 1/e at nτ = 1, and every lower recorded rate belongs to two true rates. Right: the share of singles lost with a 1 µs dead time per block in MiniDAQ's simulator, against the models evaluated at the average singles rate per block." alt="Left panel: recorded rate against true rate for one unit, both in units of one over tau. The line with no dead time rises straight; the non-paralyzable curve bends towards 1; the paralyzable curve rises to a maximum of 1 over e at a true rate of 1 and then falls. Right panel: the percentage of singles lost against activity from 5 to 1000 MBq, simulated points for both models above the model curves computed from the average block rate, reaching about 71 percent non-paralyzable and 90 percent paralyzable at 1000 MBq." width="100%" inputs="measurements/ch11/countrate.txt"}
```

For nτ ≪ 1 both give m ≈ n(1 − nτ); they part above nτ ≈ 0.2. The right half of Figure
[](#fig-ch11-deadtime) shows what the formulas alone miss: at 100 MBq the simulated loss is
20.9%, against 18.8% (non-paralyzable) from the average block rate. The line source sits 45 mm
off the axis, so the blocks see between 122,000 and 421,000 singles per second. A block's loss,
n²τ/(1 + nτ), grows faster than linearly, so busy blocks lose more than quiet ones save. Applied
to each block's own rate and summed, the models give 20.9% and 23.5%, exactly the simulated
losses. A correction from the average rate underestimates the loss, more so for an off-center
source.

### A worked example

Take one block at n = 500,000 singles per second with τ = 1 µs, so nτ = 0.5.

- Non-paralyzable: m = 500,000 / 1.5 = 333,000 per second; a third of the events are lost.
- Paralyzable: m = 500,000 × e^(−0.5) = 303,000 per second; 39% are lost.

A coincidence needs both singles, so with two independent blocks at this rate it survives with
probability about (m/n)²: 44% and 37%. The measurements show this square law. With the 1 µs block
dead time at 100 MBq and pile-up off, 20.9% of the singles are lost, and the trues fall from
90,700 to 59,300 per second: 65%, against (1 − 0.209)² = 63% (`measurements/ch11/frontend.txt`).
Unequal block rates explain the difference.

### Pile-up

When a lost event's light adds to the recorded one, that event gets the wrong energy. A 511 keV
photon with a 200 keV Compton deposit on top becomes 711 keV, above a 585 keV upper threshold,
and its true is gone. Two scattered photons of 250 keV make a 500 keV event inside the window.
Pile-up removes trues and adds scatters, more as the rate rises. MiniDAQ's model is the worst
case: it adds the whole energy of every lost event, where a real pulse adds only the light inside
the integration window. Even so, pile-up is the largest single loss in this chapter:

| Front end at 100 MBq | Singles lost | Trues/s | Scatter fraction | NECR (k = 1) |
|:---------------------|-------------:|--------:|-----------------:|-------------:|
| no dead time | 0% | 90,733 | 0.332 | 40,746 |
| 1 µs per crystal, with pile-up | 0.1% | 90,473 | 0.332 | 40,613 |
| 1 µs per block, no pile-up | 20.9% | 59,267 | 0.327 | 26,741 |
| 1 µs per block, with pile-up | 20.9% | 38,433 | 0.395 | 15,271 |

: What each part of the front-end model costs at 100 MBq of the NEMA-style source
(`measurements/ch11/frontend.txt`; 1 µs non-paralyzable dead time, the harness's sorter).

The same dead time per crystal costs nothing measurable. Per block it costs a third of the NECR,
and pile-up more than 40% of what is left. The scatter fraction, which should not depend on rate,
rises from 0.33 to 0.40. The readout architecture sets a scanner's count-rate performance long
before the software does. Figure [](#fig-ch11-pileup) shows the mechanism.

```{.figure #fig-ch11-pileup src="book/figures/tikz/ch11/pileup.tex" caption="Pile-up. A second photon arrives inside the first event's integration window; the channel sees one pulse with both photons' light and records one event of the summed energy." alt="Signal against time. A 511 keV pulse rises sharply and decays; a smaller 200 keV pulse starts a little later, inside the shaded integration window of the first. Dashed curves show each pulse alone and a solid curve shows their sum, which the channel records as one event of 711 keV, above the 585 keV upper threshold, so the true it belonged to is lost." width="90%"}
```

::: box-mistakes
- **Ignoring pile-up because the loss counter looks fine.** Pile-up loses no events. It changes
  energies, so it shows as a scatter fraction that grows with the rate, not as a lost count.
:::

### MiniDAQ's dead-time stage

`sim::DeadTime` plays the front-end electronics, so it belongs in the simulator, not in the
pipeline. It applies a dead-time model to the time-ordered singles before sorting:

```{.cpp include="minidaq/include/minidaq/sim/dead_time.hpp" snippet="config"}
```

The stage keeps one busy state per unit. An event arriving while its unit is busy is lost; with
pile-up its energy is added to the recorded event, and the paralyzable model restarts the dead
time:

```{.cpp include="minidaq/src/sim/dead_time.cpp" snippet="push"}
```

Two details make the stage exact. A later event may still pile up on a recorded one, so the
stage holds every recorded event until its unit has been idle for τ, and releases held events
strictly in arrival order; the output stays time-ordered. And the dead time is the half-open
interval [t, t + τ), so an event at exactly t + τ is recorded. The tests (SRS-DTM-001 to 008)
check both models by hand and against the formulas on Poisson streams, that chunking does not
change the output, and that every single is counted as recorded or lost.

### Correcting for dead time

Correction inverts the model, from the recorded m back to the true n:

```{.cpp include="minidaq/src/sim/dead_time.cpp" snippet="theory"}
```

The non-paralyzable inverse is n = m / (1 − mτ), valid for m < 1/τ. The paralyzable one has no
closed form short of the Lambert W function. On the branch n < 1/τ the curve is increasing and
concave, so Newton's method from n = m climbs monotonically to the root. Above the maximum
1/(eτ) there is no solution, and the function returns NaN rather than a plausible number.

The correction amplifies a relative error ε in m to (m/n)(dn/dm) ε in n: a factor 1 + nτ for the
non-paralyzable model, 1/(1 − nτ) for the paralyzable one, unbounded at the maximum (Exercise
11.4). At nτ = 0.5 the factors are 1.5 and 2. A corrected rate is only as good as its assumed τ
and side of the maximum, which is why NEMA tests the count-loss correction in its own right.

## Count rates and the NECR

### What is counted

On a real scanner the split of the prompts into *trues* T, *scatters* S and *randoms* R
(Chapter 8) is estimated: randoms from a delayed window or the singles (Chapter 10), scatters
from the counts outside the object or a model. MiniDAQ's harness knows the truth, and classifies
every prompt by looking up its two singles (`minidaq_sim`, the `classify` snippet of Chapter 10).

The *scatter fraction* SF = S / (T + S) describes the object and the energy window, not the rate,
so the standard measures it at low activity.

### The noise-equivalent count rate

More prompts do not mean a better image. Each scatter puts counts on the wrong line; each random
adds counts that must be subtracted, adding noise without signal. The noise-equivalent count
rate puts that into one number:

  NECR = T² / (T + S + kR)

It is the trues rate of a noise-free acquisition with the same signal-to-noise ratio (Strother,
Casey and Hoffman, 1990). With Poisson counting, the variance of the trues estimate is the sum of
the counts that went into it. A delayed-window randoms estimate is as noisy as the randoms, so
they count twice: k = 2. A smooth estimate (from the singles rates, or a variance-reduced delayed
estimate) adds almost no noise: k = 1. NEMA NU 2 has used both over its editions. A count-rate
curve without its k is meaningless.

```{.cpp include="minidaq/include/minidaq/processing/count_rates.hpp" snippet="rates"}
```

A worked example at 100 MBq without dead time: T = 90,733, S = 45,080 and R = 66,233 per second.
T + S + R = 202,046, and NECR (k = 1) = 90,733² / 202,046 = 40,745 per second, within rounding of
the harness's 40,746. With k = 2 the denominator is 268,279 and the NECR 30,686. Figure
[](#fig-ch11-necr) draws the comparison.

```{.figure #fig-ch11-necr src="book/figures/plots/ch11/necr.py" caption="The NECR as a comparison at 100 MBq without dead time: about 202,000 prompts per second carry the statistical value of about 40,700 noise-free trues (k = 1), or 30,700 when the randoms are subtracted with a delayed window (k = 2)." alt="Three horizontal bars. The top bar, prompts, is split into trues 90.7 thousand, scatters 45.1 thousand and randoms 66.2 thousand per second, about 202 thousand in all. Below it, a bar for the NECR with k equal 1 reaches 40.7 thousand, and one for k equal 2 reaches 30.7 thousand, less than half the trues." width="100%" inputs="measurements/ch11/countrate.txt"}
```

### The count-rate curve

`measurements/ch11/countrate.py` runs `minidaq_sim --nema 1` for thirteen activities from 5 to
1000 MBq and three front-end models, with 10 to 15 million decays per point. It sorts with a 4
ns window, 435 to 585 keV, kill all, sectors at least one apart and a 120 mm field of view, and
prints trues, scatters, randoms, scatter fraction and NECR. The source follows the NEMA NU 2
count-rate phantom: a line of 1.6 mm radius and 700 mm length, 45 mm off the axis of a water
cylinder 203 mm across and 700 mm long. Most of it lies outside MiniDAQ's 118 mm axial field of
view, as in a brain scanner. Figure [](#fig-ch11-phantom) draws it to scale.

```{.figure #fig-ch11-phantom src="book/figures/tikz/ch11/phantom.tex" caption="The NEMA-style count-rate phantom of the harness, to scale: a 700 mm water cylinder, 203 mm across, with a line source 45 mm off the axis, in MiniDAQ's ring with its 118 mm axial field of view." alt="Left, a side view: a long rectangle, the water cylinder 700 mm long, with a line source drawn as a line parallel to the axis 45 mm above it, and the ring as a short band 118 mm wide around its middle, so most of the cylinder sticks out on both sides. Right, the view along the axis: a ring of 24 blocks around a circle of 203 mm, with the source a dot 45 mm above the center." width="100%"}
```

```{.figure #fig-ch11-countrate src="book/figures/plots/ch11/countrate.py" caption="NEMA-style count-rate curves from MiniDAQ's simulator. Left: trues, scatters and randoms without dead time (solid) and with a 1 µs non-paralyzable dead time per block and pile-up (dashed). Right: NECR for the three front ends, k = 1 solid and k = 2 dashed." alt="Left panel, on log axes: trues, scatters and randoms against activity. Without dead time trues and scatters rise linearly and randoms as the square, overtaking the trues near 140 MBq. With dead time all three bend over and fall above about 100 to 300 MBq. Right panel: NECR against activity. Without dead time it peaks near 73 thousand per second around 560 MBq; with either dead-time model it peaks near 16 thousand around 70 MBq; the k equal 2 curves lie lower and peak earlier." width="100%" inputs="measurements/ch11/countrate.txt"}
```

| Front end | Peak, k = 1 | At | Peak, k = 2 | At |
|:--------------------------|---------:|--------:|---------:|--------:|
| no dead time | 73,500/s | 560 MBq | 43,600/s | 430 MBq |
| 1 µs non-paralyzable per block, pile-up | 16,100/s | 73 MBq | 12,700/s | 63 MBq |
| 1 µs paralyzable per block, pile-up | 15,500/s | 67 MBq | 12,300/s | 58 MBq |

: NECR peaks of the count-rate harness (`measurements/ch11/countrate.txt`), interpolated with
a parabola in ln(activity) through the best point and its neighbors (Exercise 11.1), so the
activities are approximate.

In Figure [](#fig-ch11-countrate), without dead time the randoms overtake the trues near 140 MBq,
growing as the square of the activity. The dead-time front end moves the peak from about 560 to
about 70 MBq and lowers it to about a fifth. And k = 2 lowers every peak and moves it earlier.

### Why the NECR peaks

The chapter's first check-yourself question has a subtle answer. Suppose the trues grew exactly
as aA with activity A, the scatters as bA and the randoms as cA². Then

  NECR = a²A² / ((a + b)A + kcA²) = a²A / (a + b + kcA),

which rises towards a²/(kc) and never falls. For this phantom, a = 9.07 × 10^−4^ trues per second
per becquerel and c = 6.6 × 10^−12^ randoms per second per becquerel squared, a limit of about
124,000 per second for k = 1. Randoms alone flatten the curve; they do not bend it down.

The curve falls because the trues grow more slowly than the activity. Without dead time, kill all
discards more windows as the rate rises: at 1000 MBq the harness counts a third fewer trues per
decay than at 100 MBq. With a dead time, each single survives with a live fraction L. A true needs
two singles, so T ∝ A L²; so does a random, so R ∝ A² L². Where randoms dominate, NECR ≈ T² / (kR)
∝ A² L^4^ / (A² L²) = L². Past the peak the NECR falls as the square of the live fraction, faster
with pile-up.

Above the peak, more activity gives a worse image and more dose, so clinical protocols stay
below it. A DAQ that keeps up well past the peak is enough; a faster one buys nothing.

::: box-mistakes
- **Comparing NECR curves with different k.** Always state k and the randoms estimate.
- **Too few counts per point.** At the dead-time peak the harness counts only about 7,500 trues
  per point: a 1.2% statistical uncertainty. Report the counts behind each point, as the `T n`
  column of `countrate.txt` does, before comparing two curves to the percent.
:::

## Choosing the windows

### The time window

The NECR chooses the coincidence window. A wider time window keeps trues whose photons arrive
further apart, but randoms grow linearly with its width. `measurements/ch11/windows.py` sweeps
both windows at 30 and 100 MBq with the dead-time front end (Figure [](#fig-ch11-windows)).

```{.figure #fig-ch11-windows src="book/figures/plots/ch11/windows.py" caption="NECR (k = 1) against the coincidence time window (left) and the lower energy threshold (right), at 30 and 100 MBq with the 1 µs block dead time and pile-up. The dotted lines mark the harness's 4 ns and 435 keV." alt="Left panel: NECR against the time window from 0.5 to 8 ns, falling steadily as the window widens, from about 22 to 11 thousand per second at 100 MBq and from 13.5 to 10.5 at 30 MBq, with a dotted line at 4 ns. Right panel: NECR against the lower energy threshold from 350 to 480 keV, rising to a maximum at 460 keV and falling at 480, at both activities, with a dotted line at 435 keV." width="100%" inputs="measurements/ch11/windows.txt"}
```

| Time window | Trues/s | Randoms/s | NECR (k = 1) |
|------------:|--------:|----------:|-------------:|
| 0.5 ns | 38,767 | 4,000 | 22,216 |
| 1 ns | 39,433 | 8,013 | 21,249 |
| 2 ns | 39,067 | 16,447 | 18,822 |
| 4 ns | 38,433 | 33,207 | 15,271 |
| 8 ns | 37,227 | 64,467 | 11,016 |

: The time window at 100 MBq, energy window 435 to 585 keV (`measurements/ch11/windows.txt`).

The randoms double with every doubling of the window, as R = 2τS~1~S~2~ says; the trues barely
change. From 4 ns to 1 ns the NECR rises 39% at 100 MBq and 11% at 30 MBq, and the trues even
rise slightly, because fewer windows hold three singles for kill all to discard.

Why are the trues all inside 1 ns? Light travels 300 mm per nanosecond. For an annihilation at
distance r from the center, the arrival times differ by at most 2r/c plus the time resolution.
The line source is 45 mm off the axis, so its trues arrive within 0.3 ns, smeared by the
simulator's 300 ps FWHM resolution. An object filling the 120 mm radius field of view needs 0.8
ns plus a margin. The field of view and the time resolution set the window, not habit. MiniDAQ's
τ is the largest accepted |Δt|; some vendors quote the full width 2τ, so check a data sheet's
convention.

### The energy window

The energy window trades the other way. A higher lower threshold rejects photons that scattered
in the patient, but with finite energy resolution also some unscattered 511 keV photons. It also
cuts the singles rate, and with it the randoms.

| Lower threshold | Trues/s | Scatters/s | Randoms/s | SF | NECR (k = 1) |
|---------:|---------:|---------:|---------:|------:|---------:|
| 350 keV | 40,640 | 55,087 | 52,947 | 0.576 | 11,109 |
| 400 keV | 39,040 | 36,780 | 40,333 | 0.485 | 13,122 |
| 435 keV | 38,433 | 25,087 | 33,207 | 0.395 | 15,271 |
| 460 keV | 36,273 | 17,380 | 27,500 | 0.324 | 16,213 |
| 480 keV | 29,553 | 10,653 | 20,173 | 0.265 | 14,465 |

: The lower energy threshold at 100 MBq, time window 4 ns, upper threshold 585 keV
(`measurements/ch11/windows.txt`).

With the simulator's 12% FWHM energy resolution, the NECR is best near 460 keV: 6% above 435 keV
at 100 MBq and 6.5% at 30 MBq. Beyond that the photopeak itself is cut: at 480 keV the trues are
23% below their value at 435 keV.

### Which window matters more

This is the chapter's second check-yourself question. At high activity the time window matters
much more: it controls the randoms, which grow as the square of the activity. From 4 ns to 1 ns
the NECR gains 39% at 100 MBq; the best energy threshold gains 6% at both activities, because
the scatter fraction depends on the object. At 30 MBq the two are comparable: 11% and 6.5%.

Better time resolution allows a narrower window; better energy resolution moves the best
threshold up (assumption: confirm with team your scanner's resolutions). The method carries
over: sweep each window, plot the NECR, and choose at the protocol's activity.

::: box-mistakes
- **Choosing the window at one activity.** The best time window narrows as activity rises. Check
  the choice at the clinical activity.
- **Changing a window without the corrections.** Scatter and randoms corrections, and the
  normalization, are calibrated for a window. A new window needs them recalibrated, and the
  change recorded with the data.
:::

## NEMA NU 2 and what it asks of the DAQ

### The standard

NEMA NU 2, *Performance Measurements of Positron Emission Tomographs*, is the standard used to
specify a clinical PET scanner. It sets no limits; it defines how each figure of merit is
measured, so that scanners can be compared. The table gives the editions; note which one a
published figure used. A brain-dedicated scanner sits between NU 2 and the small-animal NU 4, and
the NU 2 phantoms may not fit a head (assumption: confirm with team which edition and
adaptations specify your scanner).

| Standard | Edition | Note |
|---|---|---|
| NEMA NU 2 | 2024 | current edition |
| NEMA NU 2 | 2018 | still quoted by most published specifications; added time-of-flight resolution |
| NEMA NU 4 | 2008 | small-animal scanners, mouse- and rat-sized phantoms |

The standard's text is copyrighted, and this book does not reproduce it. What follows is each
test's shape and what the DAQ must provide; work from the standard itself.

### The tests

- **Spatial resolution.** Point sources at several positions are reconstructed with a specified
  algorithm, and the point-spread function's widths are reported radially, tangentially and
  axially. The DAQ delivers unfiltered data with exact crystal and time information.
- **Sensitivity.** A line source in metal sleeves of increasing thickness, extrapolated to zero
  attenuation (Bailey et al., 1991): counts per second per unit activity, at the center and off
  axis. The DAQ's rates must be correct at low activity.
- **Scatter fraction, count losses and randoms.** This chapter's test. A long line source in a
  cylinder is measured repeatedly as it decays, so one fill gives the whole curve. Trues are
  separated using the sinogram counts outside a band around the source, randoms from the delayed
  window or the singles. The results are the curves, the peak NECR and its activity, and the
  scatter fraction. The DAQ must record each acquisition's activity, start time, duration,
  counters and window settings: Chapter 10's counters and configuration record.
- **Accuracy of corrections.** How well the scanner's dead-time and randoms corrections recover
  the true rate across the activity range, as a residual error per slice.
- **Image quality and the accuracy of attenuation and scatter corrections.** A body-shaped
  phantom with hot and cold spheres and a lung insert, imaged with the clinical protocol.
  Every correction of the chain is in this result.
- **Time-of-flight resolution.** The coincidence time resolution (see the table). The DAQ must
  deliver each coincidence's time difference at full resolution.

### What MiniDAQ's harness is and is not

The harness is a NEMA-*style* test. It uses the phantom's shape and source and reports the same
curves, but its rates come from the ground truth, not the standard's sinogram analysis; the
phantom is water rather than polyethylene, and the dead time is an assumption. Because the truth
is known, it separates the losses of the front end, the sorter's policy and the windows, which a
real measurement cannot. Run on a model of your scanner's front end, it predicts the test before
it runs and explains it afterwards.

## The end-to-end throughput budget

### The chain

Between crystal and disk, an event passes a chain of stages, each with a capacity:

1. **The front end** records singles with its dead time: the detector's limit.
2. **The readout link** carries the singles: 14.8 M per second for one Gigabit link at 182 words
   per packet, 148 M for 10 GbE (Chapter 9).
3. **The acquisition software** decodes, time-orders and sorts them, measured below.
4. **Memory**, between the stages. At 70 M singles per second and 8 bytes each, one copy is 560
   MB/s: well within one core's bandwidth, but not free once several stages share it.
5. **The disk** stores the coincidences: about 1.4 M prompts per second at 400 MBq without dead
   time, plus the delayed ones. Chapter 12's format decides the bytes per event.

Each stage's load grows with the activity in its own unit, so a budget compares stages at the
activity they share, not their capacities (Exercise 11.5). Figure [](#fig-ch11-chain) shows the
chain with the capacities this chapter measures.

```{.figure #fig-ch11-chain src="book/figures/tikz/ch11/chain.tex" caption="The chain from crystal to disk and the capacity of each stage for the NEMA-style source, in singles per second. The pair stage, the coincidence sorter, saturates first among the software stages." alt="A row of boxes joined by arrows: detector, front end, readout link, decode, sort, pair, write and disk. A brace over decode to write marks the acquisition software. Under each box its capacity: the front end with a 1 microsecond block dead time records below 49 million per second; a Gigabit link carries 14.8 million and a 10 GbE link 148 million; decode about 330 million; sort about 96 million; pair about 70 million, highlighted as the first to saturate; write and disk depend on the list-mode format of Chapter 12." width="100%"}
```

### Measuring the software

A software stage's capacity depends on the data (how many singles pass the energy window, how
many windows hold several), on the other stages and on the batching. Measure it in the running
pipeline, with realistic data.

`sim::ReplaySource` delivers a recorded stream (written with `minidaq_sim --words`) on the
wall-clock schedule of Chapter 4's paced source, restarting with shifted time stamps so the
stream stays in order. `minidaq_latency --words FILE` runs the pipeline with it and prints each
stage's busy fraction (batch service time over wall time), its stalls and idles, and the
source's drops. `measurements/ch11/bottleneck.py` sweeps the activity:

| Activity | Singles/s | Dropped (%) | Decode (%) | Sort (%) | Pair (%) | p99 (ms) |
|----:|----:|----:|----:|----:|----:|---:|
| 20 MBq | 3.3 M | 0 | 1.4–1.6 | 3.5–3.7 | 4.0–4.2 | 1.3 |
| 100 MBq | 16.7 M | 0 | 6.7–6.8 | 19.1–19.6 | 22.9–23.0 | 1.0–1.7 |
| 200 MBq | 33.4 M | 0 | 10.8–11.0 | 35.5–36.6 | 45.3–45.7 | 0.8–2.1 |
| 300 MBq | 50.1 M | 0 | 15.1–15.4 | 50.9–53.4 | 70.2–72.9 | 1.5–5.0 |
| 400 MBq | 66.8 M | 0.06–0.17 | 19.0–19.8 | 68.1–69.0 | 97.3–97.5 | 6.5–12.3 |

: Busy percentages of MiniDAQ's stages, and the end-to-end latency's 99th percentile, with the
NEMA-style stream replayed in real time, two runs of 3 s per activity, no dead time
(`measurements/ch11/bottleneck.txt`; Xeon at 2.30 GHz, 4 vCPU, GCC 13.3, -O2; the write
stage discards its input and stays at or below 0.1%).

The pair stage, the coincidence sorter, saturates first. Fitted through the origin, its busy
percentage reaches 100% at about 70 M singles per second, or 420 MBq of this source (Exercise
11.3). At 400 MBq it is 97% busy, the source starts to drop words, and the 99th-percentile
latency jumps from about 2 ms to about 10 ms. The sort stage comes next, at about 96 M. The
replay source's own busy time (23% at 20 MBq, about 65% from 100 MBq up) is not a pipeline
limit; a real source is a network card. Figure [](#fig-ch11-bottleneck) shows the fit.

```{.figure #fig-ch11-bottleneck src="book/figures/plots/ch11/bottleneck.py" caption="How busy each software stage is against the singles rate (two runs per activity), with a line through the origin fitted to each: the pair stage reaches 100% at about 70 M singles per second, the sort stage at about 96 M." alt="A scatter plot of busy percentage against singles per second from 0 to 110 million, with a dashed fitted line per stage. The pair stage's points rise steepest, reaching 97 percent at 67 million, and its line crosses 100 percent at about 70 million. The sort stage's line crosses 100 percent at about 96 million. The decode stage rises slowly, to 20 percent at 67 million, and would reach 100 percent only at about 330 million." width="75%" inputs="measurements/ch11/bottleneck.txt"}
```

Chapter 10's benchmark gave the sorter alone 68 M singles per second, 31 M inside the energy
window. Here about 63% of the singles fall outside it, so the pair stage's 70 M is about 26 M
inside, with five threads on four cores. A capacity carries over only with its data mix and
machine.

### The budget

| Stage | Capacity, singles/s | Full at, no dead time | Full at, 1 µs per block |
|:------|------:|------:|------:|
| NECR peak | | 560 MBq | 70 MBq |
| one Gigabit link | 14.8 M | 89 MBq | 115 MBq |
| one 10 GbE link | 148 M | 886 MBq | never |
| pair stage (sorter) | 70 M | 420 MBq | never |
| sort stage | 96 M | 570 MBq | never |

: The throughput budget of MiniDAQ for the NEMA-style source. Without dead time the singles
rate is 0.167 per decay; with the 1 µs block dead time and pile-up it is the recorded rate of
`countrate.txt`, which never exceeds 49 M per second up to 1000 MBq. The activities are
approximate, read from the measured curves; the link capacities are from Chapter 9.

Read it from the top. The dead time puts the NECR peak near 70 MBq and caps the singles below 49
M per second, which this sorter always keeps up with. One Gigabit link saturates at about 115
MBq, too close to the peak for a test that starts far above it. With a 10 GbE link, or several
Gigabit links, no software stage saturates with this front end. Without dead time, the sorter
would be the first software limit, at about six times this NECR peak. A 30% margin, a common
rule, makes it "full" at about 290 MBq. The disk's load depends on Chapter 12's format; Exercise
11.5 adds it with one line. Figure [](#fig-ch11-budget) shows the budget as curves.

```{.figure #fig-ch11-budget src="book/figures/plots/ch11/budget.py" caption="The budget as curves: the singles rate the front end delivers against the activity, without dead time and with the 1 µs block dead time and pile-up, against the capacity of each stage." alt="A log-log plot of singles per second against activity from 5 to 1000 MBq. Without dead time the rate is a straight line, 0.167 singles per decay, that crosses the Gigabit link's 14.8 million near 90 MBq, the pair stage's 70 million near 420 MBq and the sort stage's 96 million near 570 MBq. With the block dead time the curve bends away and stays below 49 million up to 1000 MBq, crossing only the Gigabit link's line, near 115 MBq." width="80%" inputs="measurements/ch11/countrate.txt"}
```

A budget like this is a design document: a faster front end moves the peak up and brings the
link and the sorter closer. Write down its assumptions (machine, build, data, dead time), as
Chapter 5's performance budget does, and measure again when any changes.

::: box-mistakes
- **Measuring capacity with synthetic data.** Uniform random energies put a different share of
  singles in the energy window than a patient does, and the sorter's work depends on that share.
  Replay a realistic stream.
- **Budgeting the average.** Rates vary in time too. The first minutes after injection, and a
  bolus passing through the field of view, are the peak. Budget for the peak with a margin, and
  make the counters report when the margin is gone.
:::

::: box-regulated
Count-rate performance is part of the device's specified performance, and the DAQ produces
the data it is measured from.

- **The performance specification is a requirement.** Peak NECR, its activity, the scatter
  fraction and the accuracy of the dead-time and randoms corrections are stated in the technical
  documentation and verified with the standard's tests. The DAQ settings used for that
  verification (windows, policy, dead-time correction) are the ones the device ships with, and
  changing them changes verified performance (IEC 62304 change control, Chapter 14).
- **Corrections are software with requirements.** The dead-time correction, its valid range and
  its behavior above the maximum (MiniDAQ returns NaN, not a guess) are requirements with tests
  (SRS-DTM-001 to 008, SRS-CNT-001). What the device does when the correction is out of range is
  a hazard question for the risk file (ISO 14971, Chapter 15).
- **Saturation must be visible.** A stage that cannot keep up must say so in its counters and in
  the acquisition record, so that a scan acquired past a limit can be recognized afterwards. The
  budget's margins, and how they were measured, belong in the verification records.
- **Simulations support; they do not replace.** A NEMA-style simulation is evidence for design
  decisions. Performance claims come from measurements made as the standard prescribes, and your
  quality system says what it accepts as verification evidence for them.

:::

::: box-askteam
1. What is our dead time, per which unit (crystal, block, ASIC, board), and is it closer to
   paralyzable or non-paralyzable? How is pile-up rejected or corrected?
2. Which NEMA standard, edition and adaptations specify our scanner? What are its peak NECR, the
   activity at the peak and its scatter fraction?
3. Which coincidence time window and energy window are used clinically, how were they chosen,
   and is the window quoted as τ or 2τ?
4. Which NECR convention (k = 1 or 2) and randoms estimate do the team's count-rate reports use?
5. Which stage of the real chain saturates first today (front end, link, sorter, disk), at what
   activity, and how would the operator know?
:::

## Exercises {.unnumbered}

**Exercise 11.1 (M): Count-rate curves and the NECR peak.** *Goal:* measure trues, scatters,
randoms, the scatter fraction and the NECR against activity with MiniDAQ's simulator, with and
without dead time, and find the activity of the NECR peak. *Time:* 3 hours. Starter, acceptance
tests and hints: `exercises/ch11/e1_count_rate/`.

**Exercise 11.2 (M): Dead time and pile-up in a block detector.** *Goal:* add a dead-time model
to the simulator's output, one dead time per block, non-paralyzable or paralyzable, with
optional pile-up, and check the recorded rate against the two models. *Time:* 2 hours. Starter,
acceptance tests and hints: `exercises/ch11/e2_dead_time/`.

**Exercise 11.3 (H): Find the first bottleneck.** *Goal:* raise the rate through MiniDAQ's
pipeline until something gives; find which stage gave first, at which rate and how you know, and
document it as a measurement report. *Time:* 4 hours, half of it measuring. Starter, acceptance
tests and hints: `exercises/ch11/e3_bottleneck/`.

**Exercise 11.4 (E, extra): Correcting a measured rate for dead time.** *Goal:* invert both
models, with the paralyzable model's two branches and its maximum, and derive how much the
correction amplifies the uncertainty of the measured rate. *Time:* 1 hour. Starter, acceptance
tests and hints: `exercises/ch11/e4_dead_time_correction/`.

**Exercise 11.5 (E, extra): An end-to-end throughput budget.** *Goal:* write the chain's budget
as code: give each stage a load that grows with the activity in its own unit, then find which
stage saturates first and where, with and without a margin. *Time:* 1 hour. Starter, acceptance
tests and hints: `exercises/ch11/e5_throughput_budget/`.

## MiniDAQ milestone: a count-rate test harness {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ produces NEMA-style count-rate curves. It has a front-end dead-time and
pile-up model, the NECR and scatter fraction, a harness that sweeps the activity, a window
study, and a measurement of which software stage saturates first with a realistic stream.
**Start:** tag `ch10`. **End:** tag `ch11`.
:::

1. Add `sim/dead_time.hpp` and `.cpp`: `DeadTimeModel`, `DeadTimeUnit`, `DeadTimeConfig`,
   `validate`, the analytical `recorded_rate` and `true_rate`, and the `DeadTime` stage with
   `DeadTimeStats`, with `test_dead_time.cpp` (SRS-DTM-001 to 008).
2. Add `processing/count_rates.hpp` with `CountRates` (prompts, scatter fraction, NECR for a
   given k) and `test_count_rates.cpp` (SRS-CNT-001).
3. Give `minidaq_sim` the options `--deadtime`, `--tau`, `--pileup`, `--deadtime-unit` and
   `--nema`, a dead-time line in its report and one `countrate` line for scripts.
4. Add `sim/replay_source.hpp` (`ReplaySource`, with `test_replay_source.cpp`, SRS-SIM-020
   and 021). Give `minidaq_latency` the options `--words` and `--speed`, and print the
   per-stage utilization table after the latency table.
5. Add `measurements/ch11/countrate.py`, `windows.py`, `frontend.py` and `bottleneck.py`,
   with their results committed next to them.

**Definition of done.** `ci/run_all.sh` is green on all six presets;
`tools/static_analysis.sh` reports nothing; the dead-time stage matches both formulas on
Poisson streams and gives the same output however its input is chunked; each measurement is
regenerated by one command, and its header names the machine and the seed; the count-rate
curves show a peak for every front end, and the bottleneck table names the first stage to
saturate. Tag `ch11`.

## Summary {.unnumbered}

- Dead time is non-paralyzable, n/(1 + nτ), or paralyzable, n e^(−nτ) with a maximum 1/(eτ);
  the unit that shares it matters as much as τ (21% of singles
  lost per block at 100 MBq), and coincidences lose as its square. Pile-up
  also raises the scatter fraction.
- Corrections invert the models, amplify errors by 1 + nτ or 1/(1 − nτ), and refuse rates above
  the maximum.
- NECR = T²/(T + S + kR); state k. It peaks because dead time, pile-up and multiples rejection
  lose trues faster than activity adds them.
- The NECR chooses the windows: 1 ns instead of 4 ns gains 39% at 100 MBq, the best energy
  threshold 6%.
- MiniDAQ's first software bottleneck is the pair stage at about 70 M singles per second, far
  beyond the NECR peak near 70 MBq. A budget compares stages at a shared activity, with a margin.

## Further reading {.unnumbered}

- National Electrical Manufacturers Association, *NEMA NU 2-2024: Performance Measurements of
  Positron Emission Tomographs*, NEMA, 2024, the current edition; most published scanner
  specifications still quote NU 2-2018, so check which edition a number was measured to; and *NEMA
  NU 4-2008: Performance Measurements of Small Animal Positron Emission Tomographs*, NEMA, 2008.
- S. C. Strother, M. E. Casey and E. J. Hoffman, "Measuring PET scanner sensitivity:
  relating countrates to image signal-to-noise ratios using noise equivalent counts", *IEEE
  Transactions on Nuclear Science* 37(2) (1990) 783–788.
- G. F. Knoll, *Radiation Detection and Measurement*, 4th ed., Wiley, 2010: Chapter 4 on
  counting statistics and dead time.
- S. R. Cherry, J. A. Sorenson and M. E. Phelps, *Physics in Nuclear Medicine*, 4th ed.,
  Elsevier Saunders, 2012: the chapters on PET performance and count-rate behavior.
