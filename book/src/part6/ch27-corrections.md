# Corrections: normalization, randoms, scatter, attenuation, dead time and decay {#ch27}

::: box-why
Faint rings and a hot center appear in one scanner's brain images. A new protocol lowered the energy
window from 435 to 410 keV, and the month-old normalization used the old window. Six corrections lie
between counted coincidences and becquerels per milliliter, and each fails quietly if an input is
missing or belongs to another scan. This chapter records those inputs in MiniDAQ and measures a
corrections tool against the simulator's truth: an estimator 31% wrong, a scatter fit 2.4 times the
truth, and a normalization check.
:::

**Before you start.** Chapter 8 (PET physics: annihilation, Compton scatter, attenuation) and Chapter
10 (the coincidence sorter, its windows and the kill-all rule). Chapter 11 (count rates and dead
time), Chapter 12 (the list-mode file, its run record and the sinogram) and Chapter 26
(calibration). You need Python 3 with numpy. Reading: about 3 hours. Exercises: 5 hours. Milestone:
6 hours. If time is short, do Exercises 27.1 and 27.2.

## From counts to activity

### The measurement model

One sinogram bin records P prompt coincidences: trues, scatters whose line misses the
annihilation, and randoms from two annihilations (Chapter 8). On average,

$$P = n \, L \, (A \, T + S) + R$$

where T is the trues a perfect scanner would record, and

- n is the normalization: two crystal efficiencies times a geometric factor;
- A is the attenuation: the probability that both photons leave the body, exp(-mu d) for a chord d
  through a uniform medium;
- L is the live fraction, the same for trues and scatters;
- S is the scatter, before the normalization (ask your team whether your scanner's
  scatter model includes the normalization or not; MiniDAQ's tool divides by n before subtracting
  S);
- R is the randoms, already counts of the scanner's own crystals.

Solving for T gives the order of the corrections:

$$T = \frac{(P - R) / (n \, L) - S}{A}$$

Then multiply by the decay factor. A statistical reconstruction puts these factors into its system
model instead (Chapter 28), with the same numbers. Figure [](#fig-ch27-chain) lays out the chain.

```{.figure #fig-ch27-chain src="book/figures/tikz/ch27/chain.tex" caption="From counts to activity. Solving the measurement model for the trues gives the order of the corrections, and each correction needs something the acquisition must record." alt="The formula P equals n times L times (A T plus S) plus R, solved for T. Below, a chain of boxes: prompts, minus randoms, divided by normalization and live fraction, minus scatter, divided by attenuation, times the decay factor, giving trues at the reference time. Under each step what it needs: singles per crystal or delayeds; a normalization scan and singles per block; the tails outside the object; the outline or a CT or MR image; frame times and the tracer." width="100%"}
```

### What each correction needs

| Correction | Needs from the acquisition | MiniDAQ records it in |
|---|---|---|
| Randoms | each crystal's singles in the energy window, or the delayed coincidences; the coincidence window | the run record (`corrections`); the list mode (delayed flag) |
| Normalization | a normalization scan with the same energy window, coincidence window and calibration | the normalization scan's own run record |
| Scatter | the prompts outside the object (the tails); the energy window, for the scatter model | the list mode; the run record |
| Attenuation | the outline of the object, or a CT or MR image | outside the DAQ |
| Dead time | each block's rate of singles of every energy | the run record (`corrections`) |
| Decay | the start and length of the frame, the tracer | the run record (times); the protocol |

: What each correction needs, and where MiniDAQ records it.

Until this chapter the run record lacked the singles rates and the windows, which three of these
need.

### The singles counter

After the calibration and photopeak monitor (Chapter 26), one more line in the decode stage counts
the singles:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="decode-count"}
```

Per crystal it counts singles inside the sorter's energy window, for the randoms; per block every
valid single, for the dead time:

```{.cpp include="minidaq/include/minidaq/processing/singles_counter.hpp" from="class SinglesCounter {" to="[[nodiscard]] Snapshot snapshot() const;"}
```

With one writer, each count is a relaxed load and store, not a read-modify-write; a snapshot is
exact once the pipeline stops (SRS-COR-001). Its cost was within the run-to-run spread: 27 to 28 M
singles/s with it, 22 to 29 M without (`measurements/ch27/singles-counter-cost.txt`). At the end of
the run the service writes the counts and the sorter's settings:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="corrections-record"}
```

The record object itself is built here:

```{.cpp include="minidaq/src/control/corrections_record.cpp" from="nlohmann::json corrections_record" to="}  // namespace"}
```

The 18,432 counts go into the record, not the polled status. MDQ-L1 version 3 specifies the
`corrections` object, and older readers ignore it (SRS-COR-002).

## The corrections tool

### Reading the list mode in Python

MiniDAQ's corrections tool, `tools/recon`, uses numpy only, like `tools/calib`: its output becomes
part of the image (TL-30, class T3), and every library would need qualifying. It is the second
independent list-mode reader, after Chapter 12's crash tool, and checks magic, version, record size
and every CRC and sequence number. It reads records as one numpy structured type: the MDQ-L2
record of release 3.0 (Chapter 41) or MDQ-L1:

```{.python include="tools/recon/listmode.py" snippet="record"}
```

A damaged block raises `FormatError` naming it, as a test proves.

### Binning that agrees bin for bin

The corrections work per crystal, so the tool bins the Chapter 12 sinogram itself; each view and
radial bin holds exactly one transaxial crystal pair:

```{.python include="tools/recon/sinogram.py" snippet="pairs"}
```

The test `EndToEnd` requires the Python binning to equal `minidaq_listmode sino` (the C++
histogrammer) in every bin, and the true trues, scatters and randoms to add up to the prompts. Comparing two
implementations finds a rounded radial coordinate, a wrapped view or a ring pair in the wrong
slice.

### The simulator's truth

With `--truth-sino PREFIX`, `minidaq_sim` writes prompts, delayeds, trues, scatters and randoms as
separate sinograms, and the truth file gains each crystal's efficiency (`--efficiency-spread`,
SRS-SIM-023). `measurements/ch27/corrections.py` simulates a scanner with a 5% efficiency spread, a
normalization scan of a cylinder in air, and a head-like phantom. The phantom is an active cylinder
of radius 80 mm in water of radius 90 mm, at 20 MBq for 5 s. The script compares each correction
with the truth.

## Randoms

### Two estimators

For crystals with singles rates s_a and s_b and a window tau, a single of a pairs with any single
of b in the 2 tau around it:

$$R_{ab} = 2 \, \tau \, s_a \, s_b$$

The factor 2 is the commonest mistake: the other single may come first. Two estimators:

- **The delayed window** of Chapter 10, shifted by 100 ns: nothing true falls in it.
- **The singles rates:** `2 tau S_a S_b / t` per pair, with S each crystal's singles and t the run's
  length. It has no noise of its own, since each crystal has thousands of singles.

### The singles that were already paired

The tool's first singles estimate, computed as written, was 31% too high:

```{.text include="measurements/ch27/corrections.txt" from="Run: 5.000 s" to="Per bin:"}
```

The reason is MiniDAQ's sorter. A paired single cannot also be in a random pair: with a third
single in the window, kill-all (Chapter 10) discards all three. Here 13.5% of singles were paired.
Taking each crystal's prompts off its singles first leaves -1.8%. The body of
`randoms_from_singles` (`tools/recon/corrections.py`, whose docstring gives the reasoning) is:

```{.python include="tools/recon/corrections.py" from="mrd = header.max_ring_difference if" to="return 2.0 * window_ps"}
```

Oliver and Rafecas (2016, in Further reading) subtract each detector's prompts in the same way, with
a factor for pile-up as well. A textbook estimator is wrong for a sorter whose rules it ignores, by
an amount that depends on the rate. The delayed window is 7.1% high: the kill-all bias Chapter 10
measured.
Figure [](#fig-ch27-randoms) compares the three.

```{.figure #fig-ch27-randoms src="book/figures/plots/ch27/randoms.py" caption="Three randoms estimates against the simulator's truth in the patient-like scan. The textbook singles formula is 31% high for a sorter with the kill-all rule; taking the paired singles off first brings it to within 2%." alt="Horizontal bars of the error against the true randoms: delayed window plus 7.1%, singles estimate with all singles plus 31.1%, singles estimate with the paired singles subtracted minus 1.8%, with the counts of each estimate in parentheses." width="75%" inputs="measurements/ch27/corrections.txt"}
```

### Noise

Randoms average 0.028 per bin here, so subtracting raw delayeds adds 0.175 rms of Poisson noise.
A scanner that relies on delayeds smooths them first through per-crystal fan sums; Exercise 27.2
builds that variance reduction.

## Normalization

### Efficiencies and geometry

Measuring every line's n directly needs hundreds of millions of counts. A component-based
normalization needs far fewer: crystal efficiencies, and geometric factors shared by every view.
MiniDAQ's tool measures both from one scan of a cylinder in air. A crystal's efficiency comes from
its fan sum (prompts minus delayeds):

```{.python include="tools/recon/corrections.py" snippet="fansum"}
```

For a centered cylinder, a fan sum over its ring's mean is the relative efficiency. The geometric
factors are what remains once efficiencies and chords are divided out:

```{.python include="tools/recon/corrections.py" snippet="geometric"}
```

Exercise 27.1 builds the general form for a source not every crystal sees alike.

### How many counts

The measurement's normalization scan gave:

```{.text include="measurements/ch27/corrections.txt" from="6 runs:" to="## 2."}
```

The efficiencies came out 3.4% rms wrong, near the Poisson error of 1,040 counts (3.1%); a bin's,
averaged over ring pairs, 1.4%. For 1% per crystal it takes 10,000 counts each: 92 million coincidences,
about 290 s at 10 MBq simulated. A real normalization scan takes hours
(ask your team how long yours is and how often it is repeated).

### A normalization belongs to its settings

An efficiency depends on the energy window (a low-gain crystal loses a different share at the
edge), the coincidence window and mode, and the calibration table. So the tool compares the run
records; `incompatibilities` in `tools/recon/corrections.py` first checks that both have them:

```{.python include="tools/recon/corrections.py" from="for key in SETTINGS:" to="return problems"}
```

It refuses any difference, or a missing `corrections` object, and names each (SRS-COR-003). This
risk control (RC-40) relies on the record holding the settings (RC-39).

## Attenuation

### Wherever along the line

If the photons travel a and b through tissue of coefficient mu, the pair survives with probability
exp(-mu (a + b)), and a + b is the whole chord wherever the annihilation was. So attenuation
correction is one large factor per line. Water at 511 keV has mu = 0.096 per cm (NIST XCOM): a line
through an 18 cm head is corrected by exp(1.73) = 5.6. Figure [](#fig-ch27-attenuation) shows why
the position drops out.

```{.figure #fig-ch27-attenuation src="book/figures/tikz/ch27/attenuation.tex" caption="Both photons must leave the body. Their survival depends on the whole chord a + b and not on where along it the annihilation was, so attenuation correction is one factor per line of response." alt="A ring of crystals around an elliptical water region. A line of response crosses it through an annihilation point; the two parts of the chord inside the water are marked a and b. Notes give the survival probability as e to the minus mu times (a plus b), mu of water at 511 keV as 0.096 per cm, a head's factor of 5.6, and 10% too many counts for an outline 5 mm too large." width="75%"}
```

The tool models a water cylinder, averaged over each slice's oblique ring pairs:

```{.python include="tools/recon/corrections.py" snippet="attenuation"}
```

### The outline is a model

A scanner with a CT converts its image to coefficients at 511 keV. One without models the head from
emission or MR data as water plus, at best, a skull (ask your team which attenuation
correction your scanner uses). An outline 5 mm too large adds 10 mm of water to a central line:
exp(0.096) = 1.10, 10% too many counts (Exercise 27.3). No software test can tell whether the
outline is the patient's: that is part of H-12's residual risk.

## Scatter

### The tails

Scatter fills the projection smoothly, inside and outside the object. Outside, with randoms
subtracted, the tails hold only scatter. Tail fitting extends a shape fitted there under the
object. The classic Gaussian in s failed:

```{.text include="measurements/ch27/corrections.txt" from="True scatter fraction" to="Each cell"}
```

The 33 mm Gaussian gave 2.4 times the true scatter, almost 4 times at the center. The tails are
short (water ends at 90 mm, the field of view at 113 mm). Windowed scatter falls off within about 15
mm of the edge, and a Gaussian that falls that fast is too peaked inside. The shape must come from a
model of the object, a single scatter simulation or a Monte Carlo (ask your team
which scatter model your reconstruction uses). The measurement uses the phantom simulated on a
perfect scanner, averaged over views, scaled to the tails. The end of `tail_fit_scatter` in
`tools/recon/corrections.py` does the scaling:

```{.python include="tools/recon/corrections.py" from="shape = np.broadcast_to(np.asarray(shape" to="return scale * shape, sigma"}
```

### The fit that ran low

The first scale, a least-squares fit to the normalized data, gave 0.78 times the true scatter,
though the shape matched within 1%. In the end slices the normalization is a few percent of the
center's, so a bin holds mostly 0 and now and then 1/n, and least squares averaged huge values and
zeros. The scale is now the Poisson maximum likelihood, `sum(P) / sum(n S)`; a unit test with
sensitivities from 0.01 to 1 shows least squares 1.5 times as noisy.

### What the tails cannot do

Two limits remain. The tails hold nearly six randoms per scatter count (23,976 against 4,173); the
randoms estimate is 2.3% low there, and those 544 counts become scatter: 1.14 times the truth, 1.01
with the true randoms. And one slice's tails hold about 66 scatters among 431 prompts, so a scale
per slice is 42% noisy, one for all slices 14%. A patient's tails are also cut by the bed and
shoulders; the model and the scale need validation with phantoms (Chapter 30). Figure [](#fig-ch27-scatter)
plots the four estimates.

```{.figure #fig-ch27-scatter src="book/figures/plots/ch27/scatter.py" caption="Scatter estimates by tail fitting over the true scatter, at five positions across the projection. The Gaussian is fitted where the tails are and is wrong everywhere else; the model's shape is right, and its remaining 14% comes from the randoms left in the tails." alt="Ratio of estimate to true scatter on a log scale against s from 0 to 95 mm. The Gaussian runs from 3.8 at the center down to 0.76 at 80 mm. The model with a scale per slice and with one scale stay near 1.15. The model with the true randoms subtracted stays near 1.0. The tail region near 95 mm is shaded." width="85%" inputs="measurements/ch27/corrections.txt"}
```

## Dead time and decay

### Dead time

For a non-paralyzable dead time tau (Chapter 11) and recorded rate m, the true rate is
n = m / (1 - m tau) and the live fraction 1 - m tau. For a paralyzable unit m = n exp(-n tau),
solved for n below the maximum. A coincidence needs both blocks live:

```{.python include="tools/recon/corrections.py" snippet="deadtime"}
```

The rate m counts every single, whatever its energy. With `--deadtime`, the measurement compares
the estimated live fraction with the trues dead time actually cost:

```{.text include="measurements/ch27/corrections.txt" from="## 5." to="Trues binned"}
```

At 109 kHz per block a single is live 97.8% of the time and a coincidence 95.7%. The estimate agrees
to 0.03%, inside the 0.37% counting error, but this is the easy case, since it uses the simulator's own model.
Figure [](#fig-ch27-factors) draws the live fractions and the decay factor.

```{.figure #fig-ch27-factors src="book/figures/plots/ch27/factors.py" caption="Two multiplicative factors. Left, the decay factor of a 10-minute fluorine-18 frame, exact and to the frame's start only. Right, the live fractions for a 200 ns non-paralyzable dead time, with the measured point; a coincidence needs both blocks live." alt="Left: decay factor against frame start from 0 to 120 minutes, two rising curves; at 60 minutes the exact one gives 1.5072 and the frame-start one 1.4606, 3.1% low. Right: live fraction against recorded singles per block from 0 to 1000 kHz, a straight line for a block and a steeper curve for a coincidence, with the measured point at 109 kHz at 0.978 and 0.957." width="100%" inputs="measurements/ch27/corrections.txt"}
```

The model's kind and tau come from the electronics and a count-rate measurement (Chapter 11); a
wrong kind is right only at low rates (Exercise 27.4). The record holds whole-run totals, so a
dynamic study needs per-frame singles not yet recorded (ADR 0022).

### Decay

A frame's counts are scaled to a reference time. Take a frame from t0 to t0 + T and the decay constant
lambda = ln 2 / half-life. The factor is exp(lambda t0) times lambda T / (1 - exp(-lambda T)) for
the decay during the frame:

```{.python include="tools/recon/corrections.py" snippet="decay"}
```

For fluorine-18, half-life 109.77 minutes (NIST's value), a 10-minute frame starting 60 minutes
after the reference gets 1.5072; the frame's start alone gives 1.4606, 3.1% low. `expm1` keeps
the digits for short frames.

## Everything together

The box gives the corrections in order. The measurement applies the first four: its run
has no dead time, and its activity is not decay-corrected.

::: {.box-steps #steps-ch27 title="On the job: correct a run's counts"}
1. **Subtract the randoms**, estimated from the singles or the delayed window ("Randoms").
2. **Normalize** with efficiencies from a scan made with the run's settings ("Normalization").
3. **Subtract the scatter**, scaled to the tails ("Scatter").
4. **Correct for attenuation** along each line ("Attenuation").
5. **Correct for dead time and decay** to the reference time ("Dead time and decay").
:::

The measurement shows the central slices' radial profile after each step, which must end flat
inside the source:

```{.text include="measurements/ch27/corrections.txt" from="| Step |" to="Outside the source"}
```

The prompts rise by 60% from center to edge, because central chords cross more water. Randoms and
normalization change little; scatter, which fills the center most, steepens it; attenuation makes
it flat: 1.9% rms, against 1.1% for the true trues. The difference is the 14% high scatter. The
normalization's error shows only as noise and patterns in an image (Chapter 28).
Figure [](#fig-ch27-profile) draws the profiles.

```{.figure #fig-ch27-profile src="book/figures/plots/ch27/profile.py" caption="The radial profile of the phantom's central slices after each correction, scaled to a mean of 1. Only the attenuation correction makes it flat, to 1.9% rms against the truth's 1.1%; the drop at 75 mm is the detector's resolution at the source's edge, in the truth too." alt="Profile against s from 0 to 75 mm for six steps. Prompts as measured, minus randoms and normalized rise from about 0.85 at the center to 1.25 at 60 mm; minus scatter is steeper, 0.79 to 1.32. Attenuation corrected is flat near 1 to 60 mm, then drops to 0.70 at 75 mm, following the dotted truth." width="85%" inputs="measurements/ch27/corrections.txt"}
```

Figure [](#fig-ch27-brain) applies the model to a head-shaped slice, reconstructed with Chapter 28's
OSEM three ways. Without attenuation correction the edge is too hot and the center too cold; without
scatter correction the background rises and the lesion's contrast falls.

```{.figure #fig-ch27-brain src="book/figures/plots/ch27/brain.py" inputs="tools/recon/project.py tools/recon/mlem.py" caption="The corrections on a synthetic head slice: attenuation, a smooth scatter of 25% of the trues, uniform randoms of 10%, Poisson noise at about 3 million trues, OSEM with 8 subsets and 6 iterations. The image without attenuation correction is scaled to the same mean over the brain, so that its shape is compared, not its level." alt="Top row: the attenuation map, an oval of water with a brighter skull ring; the attenuation factors, a sinogram brightest where lines cross the most head; the measured noisy sinogram; and the object, with a bright cortex ring, two deep gray structures, dark ventricles and one small hot lesion. Bottom row: three OSEM images, with every correction, without attenuation correction where the outer ring is too bright, and without scatter correction where the background is raised; and a profile through the lesion comparing the object with the three images." width="100%"}
```

The tests prove each correction computes what it claims on known data. Whether the models fit a
patient is the validation of the image chain (Chapter 30).

::: box-regulated
- **The corrections tool makes part of the image.** It is a class T3 tool (TL-30), like the
  calibration procedure, with its tests, the bin-for-bin comparison and the measurement as evidence.
  In many products the corrections are a software item of the reconstruction; where the line runs
  is a decision to record (ask your team).
- **Corrections from the wrong inputs are a hazard.** H-12 (corrections computed from inputs that
  do not belong to the data) refines the preliminary hazard of wrong quantitative values. Its
  controls are the run record's inputs (RC-39) and the tool's refusal of a normalization with other
  settings (RC-40). Its residual is the models: outline, scatter shape, dead-time kind.
- **The run record is an interface.** Its `corrections` object is specified (MDQ-L1, version 3),
  versioned (`format: 1`) and tested on both sides: the C++ test checks that the service writes it,
  the Python test that the tool reads and checks it.
- **Each estimator's assumptions are requirements on the acquisition.** The singles estimate of the
  randoms assumes the kill-all rule and an energy window shared with the sorter; the normalization
  assumes the scan's settings are the run's. Write them down where the next person changing the
  sorter will find them: in the SRS, the ADR and the tool's docstrings.
:::

::: box-mistakes
- **Comparing in normalized units.** S / n per bin blows up where n is small; compare estimates
  with the truth in counts.
- **Units.** mu in 1/cm with lengths in mm is a factor of 10 in the exponent.
:::

::: box-askteam
1. Which corrections does your reconstruction apply, in which order, and which are in the system
   model rather than applied to the data?
2. How are the randoms estimated: delayed window, singles, or both? Has the estimator been checked
   against your sorter's rules at clinical count rates?
3. How is the normalization measured, how long does the scan take, how often is it repeated, and
   what makes it invalid (a new energy window, a new calibration, a replaced block)?
4. Where does the attenuation map come from, and how is a mismatch between the map and the patient
   detected?
5. Which scatter model is used, and how is its scale fitted? What happens when the tails are cut by
   the bed or the field of view?
6. What dead-time model does the front end have, measured how, and up to which count rate is the
   correction validated?
7. Which settings of the acquisition does the reconstruction read, and from where? What happens if
   one is missing?
:::

## Exercises {.unnumbered}

**Exercise 27.1 (M): Crystal efficiencies from a normalization scan.** *Goal:* find each crystal's
relative efficiency from the coincidences of a normalization scan, for a source whose projection you
know, and normalize another scan with it. *Time:* 90 minutes. Files:
`exercises/ch27/e1_normalization/`.

**Exercise 27.2 (M): The randoms of every line.** *Goal:* estimate the randoms of every line from
the singles rates and from the delayed coincidences with their noise removed. *Time:* 90 minutes.
Files: `exercises/ch27/e2_randoms/`.

**Exercise 27.3 (E): A head outline and the decay of a frame.** *Goal:* compute the attenuation
correction of an elliptical head outline, off center and turned, and the decay factor of a frame.
*Time:* 60 minutes. Files:
`exercises/ch27/e3_attenuation/`.

**Exercise 27.4 (M): The kind of dead time, and its tau, from a decaying source.** *Goal:* find a
unit's dead-time model and tau from the recorded rates of a decaying source, and invert each model
for the true rate. *Time:* 60 minutes. Files:
`exercises/ch27/e4_dead_time/`.

## MiniDAQ milestone: the corrections and their inputs {.unnumbered}

::: box-milestone
**Goal.** Every run record carries what the corrections need from the acquisition. A
corrections tool computes normalization, randoms, attenuation, scatter, dead time and decay from
the list mode and the record. It refuses a normalization with other settings, and is measured
against the simulator's truth. **Start:** tag `ch26`. **End:** tag `ch27`.
:::

1. Write change request CR-0013 and ADR 0022. Add SRS-COR-001 to SRS-COR-003 and SRS-SIM-023 (SRS
   version 16), hazard H-12 with RC-39 and RC-40, and tool TL-30; update the MDQ-L1 specification
   (version 3) and the architecture description (version 13).
2. Add `processing/singles_counter` and its tests, count in the decode stage, and measure the cost
   with the pipeline benchmark.
3. Add `control/corrections_record` and write it into the run record at the end of every run; test
   it through the service.
4. Give `minidaq_sim` crystal efficiencies, an extended source for normalization scans and truth
   sinograms.
5. Add `tools/recon` with its tests, including the binning against `minidaq_listmode sino` bin for
   bin, the measurement `measurements/ch27/corrections.py`, and Exercises 27.1 to 27.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets, and static analysis reports
nothing. The trace matrix shows SRS-COR-001 to SRS-COR-003 verified. The measurement's randoms
estimate is within 3% of the truth, and the corrected profile of the phantom is flat within 2% rms.
The tool refuses a normalization from another energy window, and every starter of the chapter
fails. Tag `ch27`.

## Summary {.unnumbered}

- Prompts are `n L (A T + S) + R`: subtract randoms, divide by normalization and live fraction,
  subtract scatter, divide by attenuation, multiply by decay.
- MiniDAQ records what only the acquisition knows in the run record's `corrections` object.
- Randoms from the singles must leave out the singles already paired: +31.1% without, -1.8% with.
- A normalization belongs to its windows and calibration; the tool refuses a mismatch.
- Tail fitting needs a model's shape, scaled by Poisson likelihood. The models are H-12's residual
  risk.

## Further reading {.unnumbered}

- D. L. Bailey, D. W. Townsend, P. E. Valk and M. N. Maisey (editors), *Positron Emission
  Tomography: Basic Sciences*, Springer, 2005: the chapters on data corrections and quantification,
  for each correction of this chapter in more depth.
- S. R. Cherry, J. A. Sorenson and M. E. Phelps, *Physics in Nuclear Medicine*, 4th edition,
  Elsevier Saunders, 2012: the PET chapters, for the measurement model and the sources of each
  correction.
- M. E. Casey and E. J. Hoffman, "Quantitation in positron emission computed tomography: 7. A
  technique to reduce noise in accidental coincidence measurements and coincidence efficiency
  calibration", *Journal of Computer Assisted Tomography* 10(5), 1986: the variance reduction of
  Exercise 27.2 and the fan-sum efficiencies of Exercise 27.1.
- R. D. Badawi and P. K. Marsden, "Developments in component-based normalization for 3D PET",
  *Physics in Medicine and Biology* 44(2), 1999: the factors of a component-based normalization and
  how each is measured.
- C. W. Stearns, D. L. McDaniel, S. G. Kohlmyer, P. R. Arul, B. P. Geiser and V. Shanmugam, "Random
  coincidence estimation from single event rates on the Discovery ST PET/CT scanner", IEEE Nuclear
  Science Symposium Conference Record, 2003, vol. 5, 3067–3069: a singles estimate on a clinical
  scanner, with its corrections for the system clock and for events lost at high rates.
- J. F. Oliver and M. Rafecas, "Modelling random coincidences in positron emission tomography by
  using singles and prompts: a comparison study", *PLoS ONE* 11(9), 2016, e0162096: a singles
  estimate that takes each detector's prompts off its singles.

