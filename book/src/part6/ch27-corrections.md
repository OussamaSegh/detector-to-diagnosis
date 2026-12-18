# Corrections: normalization, randoms, scatter, attenuation, dead time and decay {#ch27}

::: box-why
A PET image is meant to show activity in becquerels per milliliter, and a scanner counts
coincidences. Six corrections lie between the two: crystal efficiencies, random pairs, scattered
photons, absorption in the patient, events missed at high rates, and the tracer's decay. The
physicists compute them, not the DAQ, from what the acquisition recorded, and each fails quietly if
a number it needs is missing or belongs to another scan. This chapter builds those inputs into
MiniDAQ and a Python corrections tool measured against the simulator's truth. You will see an
estimator 31% wrong because of your own sorter's rule, a fit that gave 2.4 times the true scatter,
and the check that stops a normalization from correcting a scan with other settings.
:::

**A day in the life.** On Monday the clinical team reports faint rings and a slightly hot center in
one scanner's brain images since last week; the quality-control phantom shows it too. The DAQ's
logs are clean. By Tuesday the physicist finds why: a new protocol lowered the energy window's lower
edge from 435 to 410 keV, and the normalization scan was a month old, taken with the old window. A
low-gain crystal loses a different share of its events at the edge, so the old normalization no
longer divides out the pattern. The fix takes a day: every run record names its windows, window mode
and calibration table, and the tool refuses a normalization whose settings differ, naming each
difference.

**Before you start.** Chapter 8 (PET physics: annihilation, Compton scatter, attenuation), Chapter
10 (the coincidence sorter, its windows and the kill-all rule), Chapter 11 (count rates and dead
time), Chapter 12 (the list-mode file, its run record and the sinogram) and Chapter 26
(calibration). You need Python 3 with numpy. Reading: about 3 hours. Exercises: 5 hours. Milestone:
6 hours. If time is short, do Exercises 27.1 and 27.2.

## From counts to activity

### The measurement model

Take one line of response, one sinogram bin. During a scan it records P prompt coincidences. Some
are true: both photons came from one annihilation on the line and arrived unscattered. Some are
scattered: a photon changed direction in the patient, so the recorded line misses the annihilation.
Some are random: two photons of different annihilations arrived within the coincidence window. On
average,

$$P = n \, L \, (A \, T + S) + R$$

where T is what you want, the trues a perfect scanner would record from the activity on the line,
and

- n is the normalization: the line's efficiency, the product of its two crystals' efficiencies and
  a geometric factor (solid angle, angle of incidence, axial position);
- A is the attenuation: the probability that both photons leave the body, exp(-mu d) for a chord d
  through a uniform medium, in general the exponential of minus mu integrated along the line;
- L is the live fraction: the share of coincidences the electronics were not busy for, the same for
  trues and scatters;
- S is the scatter, before the normalization (assumption: confirm with team whether your scanner's
  scatter model includes the normalization or not; a model that works in normalized units divides
  the data by n before it subtracts S, as MiniDAQ's tool does);
- R is the randoms, which arrive after the normalization: they are already counts of the scanner's
  own crystals.

Solving for T gives the order of the corrections:

$$T = \frac{(P - R) / (n \, L) - S}{A}$$

Subtract the randoms, divide by the normalization and the live fraction, subtract the scatter,
divide by the attenuation. Finally multiply by the decay factor, which refers the frame's counts to
the reference time. A statistical reconstruction puts these factors into its system model instead
(Chapter 28), but needs the same numbers.

Figure [](#fig-ch27-chain) lays the chain out with what each step needs.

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

Until this chapter the run record lacked the singles rates and the windows. Without them there is no
randoms estimate from the singles, no rate for the dead-time correction, and nothing ties a
normalization to the runs it may correct.

### The singles counter

The decode stage already passes every single through the calibration and the photopeak monitor
(Chapter 26). One more line counts them:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="decode-count"}
```

The counter keeps two kinds of count. Randoms come from singles that could have made a coincidence,
so per crystal it counts calibrated singles inside the sorter's energy window. Dead time comes from
everything that kept a block busy, so per block it counts every valid single:

```{.cpp include="minidaq/include/minidaq/processing/singles_counter.hpp" snippet="counter"}
```

Its one writer is the decode thread, so each count is a relaxed atomic load and store, not a
read-modify-write. Any thread may take a snapshot, exact once the pipeline has stopped
(SRS-COR-001). Its cost was not measurable on the Chapter 5 benchmark: 27 to 28 M singles/s with it
and 22 to 29 M without, the run-to-run spread (`measurements/ch27/singles-counter-cost.txt`).

At the end of the run the service adds the counts and the sorter's settings to the run record:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="corrections-record"}
```

```{.cpp include="minidaq/src/control/corrections_record.cpp" from="nlohmann::json corrections_record" to="}  // namespace"}
```

The 18,432 counts go into the record only, not the status a client polls every second. The record is
the contract with the corrections tool: version 3 of the MDQ-L1 specification describes the
`corrections` object, and a reader that does not know it ignores it (SRS-COR-002).

## The corrections tool

### Reading the list mode in Python

The corrections are the physicists' code, usually Python. MiniDAQ's tool, `tools/recon`, uses numpy
only, like `tools/calib`: its output becomes part of the image (TL-30, class T3), and every library
would be one more item to qualify. It is the second independent reader of the list-mode format,
after Chapter 12's crash tool. It checks the file's magic, version, record size and header CRC, and
each block's CRC and sequence number. It reads the records as one numpy structured type: the MDQ-L2
record of release 3.0 (Chapter 41) or the MDQ-L1 record of older files:

```{.python include="tools/recon/listmode.py" snippet="record"}
```

A reader that skipped the checks would read a damaged block as coincidences. This one raises
`FormatError` and names the block, and a test damages a block to prove it.

### Binning that agrees bin for bin

The tool bins the coincidences into the Chapter 12 sinogram itself, because the corrections work
per crystal and need each bin's crystal pair. In MiniDAQ's sinogram each view and radial bin holds
exactly one transaxial crystal pair:

```{.python include="tools/recon/sinogram.py" snippet="pairs"}
```

Two implementations of one binning are two chances to disagree. The test `EndToEnd` bins
`minidaq_sim`'s list mode with `minidaq_listmode sino` (the C++ histogrammer) and with the Python
tool, and requires them equal in every bin. It also requires the five truth sinograms to add up to
the prompts. Comparing two implementations finds what testing each against its own expectations
misses: a rounded radial coordinate, a wrapped view, a ring pair in the wrong slice.

### The simulator's truth

A correction measured against itself proves nothing. `minidaq_sim` knows what each coincidence was.
With `--truth-sino PREFIX` it writes prompts, delayeds, trues, scatters and randoms as separate
sinograms through the same histogrammer, and the crystal truth file gains each crystal's efficiency
(`--efficiency-spread`, SRS-SIM-023). The measurement, `measurements/ch27/corrections.py`,
simulates:

- a scanner whose crystal efficiencies spread by 5%;
- a normalization scan of a cylinder in air;
- a head-like phantom: a uniform active cylinder of radius 80 mm in water of radius 90 mm, at 20 MBq
  for 5 s.

Each correction is compared with the truth.

## Randoms

### Two estimators

A random coincidence is two singles of different annihilations within the window. For crystals with
singles rates s_a and s_b and a window tau, a single of a pairs with any single of b in the 2 tau
around it:

$$R_{ab} = 2 \, \tau \, s_a \, s_b$$

The factor 2 is the commonest mistake: the other single may come before or after. There are two
estimators:

- **The delayed window.** The sorter opens a second window shifted by 100 ns, far beyond any true
  pair's time difference. Nothing true falls in it, and on average it records as many randoms as the
  prompt window. MiniDAQ's sorter has had it since Chapter 10.
- **The singles rates.** Compute `2 tau S_a S_b / t` for every pair, with S each crystal's singles of
  the run and t its length. No second window, and no noise of its own, since each crystal has
  thousands of singles.

### The singles that were already paired

The tool's first singles estimate, computed as written, was 31% too high:

```{.text include="measurements/ch27/corrections.txt" from="Run: 5.000 s" to="Per bin:"}
```

The reason is a rule of MiniDAQ's own sorter. A single in a prompt coincidence cannot also be in a
random pair: if a third single falls into the pair's window, the kill-all rule of Chapter 10
discards all three; if not, the single is used. Either way paired singles add no randoms, and here
13.5% of singles were paired. Taking each crystal's prompts off its singles before the product
leaves -1.8%:

```{.python include="tools/recon/corrections.py" snippet="randoms"}
```

The literature calls this correcting the singles estimate for singles in coincidence (Stearns and
others, 2003, in Further reading; read their derivation before you rely on it). The lesson: a
textbook estimator is wrong for a sorter whose rules it ignores, by an amount that depends on the
count rate. The delayed window, which goes through the same sorter, is 7.1% high: the kill-all bias
Chapter 10 measured. A random that kill-all discards from a prompt window, because it also held the
true partner, still counts in the same opener's delayed window.

Figure [](#fig-ch27-randoms) compares the three.

```{.figure #fig-ch27-randoms src="book/figures/plots/ch27/randoms.py" caption="Three randoms estimates against the simulator's truth in the patient-like scan. The textbook singles formula is 31% high for a sorter with the kill-all rule; taking the paired singles off first brings it to within 2%." alt="Horizontal bars of the error against the true randoms: delayed window plus 7.1%, singles estimate with all singles plus 31.1%, singles estimate with the paired singles subtracted minus 1.8%, with the counts of each estimate in parentheses." width="75%" inputs="measurements/ch27/corrections.txt"}
```

### Noise

Randoms are few per bin: 0.028 on average in this run, so a bin almost always held 0 or 1 delayed.
Subtracting raw delayeds bin by bin is unbiased but adds their full Poisson noise, 0.175 rms on a
mean of 0.028. The singles estimate has none of it. A scanner that relies on the delayeds smooths
them first: a line's randoms factorize into a value per crystal, fixed by each crystal's fan sum of
delayeds. Exercise 27.2 builds that variance reduction and shows why the textbook formula fails when
crystals meet only part of the ring.

## Normalization

### Efficiencies and geometry

A line's normalization n is everything that makes it count differently from its neighbor for the
same activity. Measuring every line directly needs hundreds of millions of counts. A
component-based normalization splits n into factors that need far fewer: each crystal's efficiency,
and geometric factors shared by every view of a ring scanner. MiniDAQ's tool measures both from one
scan of a cylinder in air that fills the field of view.

A crystal's efficiency comes from its fan sum, the coincidences it took part in (prompts minus
delayeds):

```{.python include="tools/recon/corrections.py" snippet="fansum"}
```

For a centered cylinder every crystal of a ring sees the source alike, so a fan sum over its ring's
mean is the crystal's relative efficiency. The ring's mean goes to the geometric factors: what
remains once the efficiencies and the source's chords are divided out:

```{.python include="tools/recon/corrections.py" snippet="geometric"}
```

Exercise 27.1 builds the general form, for a source not every crystal sees alike, and shows why the
one-step ratio works for MiniDAQ but not a small scanner.

### How many counts

```{.text include="measurements/ch27/corrections.txt" from="6 runs:" to="## 2."}
```

The crystal efficiencies came out 3.4% rms wrong: the Poisson error of fan sums of 1,040 counts
(3.1%) plus a little. A bin's efficiency averages over its slice's ring pairs, so it was 1.4% wrong.
For 1% per crystal the scan needs 10,000 counts per crystal: 92 million coincidences for 18,432
crystals, about 290 s at 10 MBq in the simulation. A real normalization scan takes hours
(assumption: confirm with team how long yours is and how often it is repeated).

### A normalization belongs to its settings

A crystal's efficiency is the share of its photons that reach the data. That share depends on the
energy window (a low-gain or poor-resolution crystal loses a different share at the edges), the
coincidence window and its mode, and the calibration table. The day in the life applied a 435 keV
normalization to 410 keV data. So the tool compares the two run records before normalizing:

```{.python include="tools/recon/corrections.py" snippet="compatible"}
```

It refuses a normalization with another energy window, coincidence window, window mode or
calibration table, or with no `corrections` object, and names each difference (SRS-COR-003). This
risk control (RC-40) is possible because the run record holds the settings (RC-39).

## Attenuation

### Wherever along the line

Both photons must leave the body. If one travels a and the other b through tissue of coefficient mu,
the pair survives with probability exp(-mu a) exp(-mu b) = exp(-mu (a + b)). And a + b is the whole
chord, wherever the annihilation was. So attenuation correction in PET is one factor per line,
exp(mu (a + b)) for a uniform medium, and it is large. Water at 511 keV has mu = 0.096 per cm (NIST
XCOM), so a line through the center of an 18 cm head is corrected by exp(1.73) = 5.6.

Figure [](#fig-ch27-attenuation) shows why the position along the line drops out.

```{.figure #fig-ch27-attenuation src="book/figures/tikz/ch27/attenuation.tex" caption="Both photons must leave the body. Their survival depends on the whole chord a + b and not on where along it the annihilation was, so attenuation correction is one factor per line of response." alt="A ring of crystals around an elliptical water region. A line of response crosses it through an annihilation point; the two parts of the chord inside the water are marked a and b. Notes give the survival probability as e to the minus mu times (a plus b), mu of water at 511 keV as 0.096 per cm, a head's factor of 5.6, and 10% too many counts for an outline 5 mm too large." width="75%"}
```

MiniDAQ's tool models the phantom as a water cylinder, and averages over each slice's ring pairs,
whose oblique lines cross more water:

```{.python include="tools/recon/corrections.py" snippet="attenuation"}
```

### The outline is a model

A cylinder of water is not a head. A scanner with a CT converts the CT image to coefficients at 511
keV. A scanner without one models the head from the emission data or an MR image: an outline filled
with water plus, at best, a skull (assumption: confirm with team which attenuation correction your
scanner uses). An outline 5 mm too large all round adds 10 mm of water to a central line: exp(0.096)
= 1.10, 10% too many counts. Exercise 27.3 computes an elliptical outline, off center and turned,
and the error of a circle in its place. The attenuation model is part of H-12's residual risk: no
software test can tell whether the outline is the patient's.

## Scatter

### The tails

A scattered coincidence lies on a line that misses the annihilation, so scatter fills the projection
smoothly, inside and outside the object. Outside there are no trues; with randoms subtracted, the
tails hold only scatter. Tail fitting fits a shape to the tails and extends it under the object.

The classic shape is a Gaussian in s. It failed:

```{.text include="measurements/ch27/corrections.txt" from="True scatter fraction" to="Each cell"}
```

The fitted Gaussian was 33 mm wide and gave 2.4 times the true scatter under the object, almost 4
times at the center. This phantom's tails are short: the water ends at 90 mm, the field of view at
113 mm. The scatter the energy window keeps falls off within about 15 mm of the water's edge, since
a photon that landed far outside lost too much energy to pass the window. A Gaussian narrow enough
to fall that fast is too peaked inside. The shape must come from a model of the object: a single
scatter simulation from the activity and attenuation images, or a Monte Carlo (assumption: confirm
with team which scatter model your reconstruction uses). The measurement uses the simplest model:
the same phantom simulated on a perfect scanner, its scatter averaged over views, scaled to the
tails:

```{.python include="tools/recon/corrections.py" snippet="tails"}
```

### The fit that ran low

The first scale was a least-squares fit to the normalized data, and gave 0.78 times the true
scatter, even in the tails. The shape was right: its tails over its interior matched the truth within
1%. The fit was wrong. In the scanner's end slices few ring pairs contribute, and the normalization
is a few percent of the center's. Such a bin holds 0 counts mostly and 1/n now and then. Least
squares weighted those bins like the central ones, so the scale averaged huge values and zeros:
unbiased in theory, badly noisy in practice. The scale is now the Poisson maximum likelihood, the
tail counts over the counts the shape predicts there, `sum(P) / sum(n S)`. A unit test with bin
sensitivities from 0.01 to 1 checks that its error is the Poisson error of the tail counts. Least
squares is 1.5 times as noisy on the same data.

### What the tails cannot do

Two limits remain. First, the tails hold nearly six randoms per scatter count (23,976 against
4,173). The singles randoms estimate is 2.3% low there, and those 544 counts become scatter: 1.14
times the true scatter. With the true randoms subtracted the estimate is 1.01. Second, one slice's
tails hold about 66 scatters among 431 prompts, so a scale per slice is 42% noisy. One scale for all
slices is 14% per slice, at the cost of trusting the model's axial shape. A patient's tails are also
cut by the bed and shoulders. A scatter correction is a model with a measured scale, and both need
validation with phantoms (Chapter 30).

Figure [](#fig-ch27-scatter) plots the four estimates across the projection.

```{.figure #fig-ch27-scatter src="book/figures/plots/ch27/scatter.py" caption="Scatter estimates by tail fitting over the true scatter, at five positions across the projection. The Gaussian is fitted where the tails are and is wrong everywhere else; the model's shape is right, and its remaining 14% comes from the randoms left in the tails." alt="Ratio of estimate to true scatter on a log scale against s from 0 to 95 mm. The Gaussian runs from 3.8 at the center down to 0.76 at 80 mm. The model with a scale per slice and with one scale stay near 1.15. The model with the true randoms subtracted stays near 1.0. The tail region near 95 mm is shaded." width="85%" inputs="measurements/ch27/corrections.txt"}
```

## Dead time and decay

### Dead time

A block busy with one event misses the next (Chapter 11). For a non-paralyzable dead time tau and a
recorded rate m, the true rate is n = m / (1 - m tau), so the live fraction m / n is 1 - m tau. For
a paralyzable unit m = n exp(-n tau), which the tool solves for n below the maximum. A coincidence
needs both blocks live, so its live fraction is the product of the two:

```{.python include="tools/recon/corrections.py" snippet="deadtime"}
```

The rate m is every single the block recorded, whatever its energy; that is why the counter counts
per block outside the window too. The simulator models dead time when asked (`--deadtime`). The
measurement compares the live fraction from the per-block singles with the trues dead time actually
cost:

```{.text include="measurements/ch27/corrections.txt" from="## 5." to="Trues binned"}
```

At 109 kHz per block a single is live 97.8% of the time and a coincidence 95.7%. The estimate agrees
with the two runs to 0.03%, well inside the 0.37% the trues' counting allows. That is the easy case:
the correction uses the simulator's own model.

Figure [](#fig-ch27-factors) draws the live fractions against the rate, and the decay factor of the next section.

```{.figure #fig-ch27-factors src="book/figures/plots/ch27/factors.py" caption="Two multiplicative factors. Left, the decay factor of a 10-minute fluorine-18 frame, exact and to the frame's start only. Right, the live fractions for a 200 ns non-paralyzable dead time, with the measured point; a coincidence needs both blocks live." alt="Left: decay factor against frame start from 0 to 120 minutes, two rising curves; at 60 minutes the exact one gives 1.5072 and the frame-start one 1.4606, 3.1% low. Right: live fraction against recorded singles per block from 0 to 1000 kHz, a straight line for a block and a steeper curve for a coincidence, with the measured point at 109 kHz at 0.978 and 0.957." width="100%" inputs="measurements/ch27/corrections.txt"}
```

The model's kind (non-paralyzable, paralyzable, or a real front end's mixture) and its tau come from
the electronics' design and a count-rate measurement (Chapter 11). A wrong kind is right at low rates
and wrong at high ones. Exercise 27.4 finds both from a decaying source. The record holds whole-run
totals, so a dynamic study needs per-frame singles that MiniDAQ does not record yet (ADR 0022).

### Decay

The tracer decays during the scan, so a frame's counts are scaled to the activity at a reference
time, usually the scan's start or the injection. For a frame from t0 to t0 + T and decay constant
lambda = ln 2 / half-life, the factor is exp(lambda t0) for the decay before the frame, times
lambda T / (1 - exp(-lambda T)) for the decay during it:

```{.python include="tools/recon/corrections.py" snippet="decay"}
```

For fluorine-18, half-life 109.77 minutes (NIST's value), a 10-minute frame starting 60 minutes after
the reference gets 1.5072. Correcting to the frame's start alone gives 1.4606, 3.1% low. `expm1`
keeps the digits for a frame much shorter than the half-life, where 1 - exp(-lambda T) subtracts two
numbers close to 1.

## Everything together

The measurement's last section applies the corrections in turn to the phantom and shows the radial
profile of the central slices after each step. A correctly corrected uniform cylinder is flat inside
the source:

```{.text include="measurements/ch27/corrections.txt" from="| Step |" to="Outside the source"}
```

The prompts rise by 60% from the source's center to its edge, because central chords cross more
water. Subtracting randoms and normalizing change little, since both are nearly uniform here.
Subtracting scatter makes the profile steeper, since scatter fills the center most. Dividing by the
attenuation makes it flat: 1.9% rms, against 1.1% for the truth's trues under the same normalization
and attenuation (the columns' Poisson noise). The difference is the scatter estimate, 14% high,
which leaves the center a few percent low. The truth rows are the same with the measured
normalization or the true efficiencies, so the normalization's error does not show at this scale. It
shows as noise and patterns in an image (Chapter 28).

Figure [](#fig-ch27-profile) draws the rows of the table as profiles.

```{.figure #fig-ch27-profile src="book/figures/plots/ch27/profile.py" caption="The radial profile of the phantom's central slices after each correction, scaled to a mean of 1. Only the attenuation correction makes it flat, to 1.9% rms against the truth's 1.1%; the drop at 75 mm is the detector's resolution at the source's edge, in the truth too." alt="Profile against s from 0 to 75 mm for six steps. Prompts as measured, minus randoms and normalized rise from about 0.85 at the center to 1.25 at 60 mm; minus scatter is steeper, 0.79 to 1.32. Attenuation corrected is flat near 1 to 60 mm, then drops to 0.70 at 75 mm, following the dotted truth." width="85%" inputs="measurements/ch27/corrections.txt"}
```

The cylinder is the easiest case for every correction. Figure [](#fig-ch27-brain) applies the same
model to a head-shaped slice and reconstructs it with Chapter 28's OSEM three times: fully
corrected, without attenuation correction, and without scatter correction. Without attenuation
correction the brain's edge is too hot and its center too cold, as in the profile above. Without
scatter correction the background rises and the lesion's contrast falls.

```{.figure #fig-ch27-brain src="book/figures/plots/ch27/brain.py" inputs="tools/recon/project.py tools/recon/mlem.py" caption="The corrections on a synthetic head slice: attenuation, a smooth scatter of 25% of the trues, uniform randoms of 10%, Poisson noise at about 3 million trues, OSEM with 8 subsets and 6 iterations. The image without attenuation correction is scaled to the same mean over the brain, so that its shape is compared, not its level." alt="Top row: the attenuation map, an oval of water with a brighter skull ring; the attenuation factors, a sinogram brightest where lines cross the most head; the measured noisy sinogram; and the object, with a bright cortex ring, two deep gray structures, dark ventricles and one small hot lesion. Bottom row: three OSEM images, with every correction, without attenuation correction where the outer ring is too bright, and without scatter correction where the background is raised; and a profile through the lesion comparing the object with the three images." width="100%"}
```

No software test can give two things: a patient whose outline is not a cylinder, and a scatter model
that is not the patient's. The tests prove each correction computes what it claims on data with a
known answer. Whether the models fit a patient is the validation of the image chain, with phantoms
and the methods of Chapter 30.

::: box-regulated
- **The corrections tool makes part of the image.** Its output is applied to every study and nobody
  checks it line by line, so it is qualified as a tool of class T3 (TL-30), like the calibration
  procedure: its tests on known data, the comparison with `minidaq_listmode` bin for bin, and the
  measurement against the simulator's truth are its evidence. In many products the corrections are
  part of the reconstruction software, a software item of its own with its class; where the line
  between tool and product runs is a decision to record (assumption: confirm with team).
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
- **A textbook estimator for your sorter.** `2 tau S_a S_b` counts randoms that your sorter's rules
  can never record. Check every estimator against a simulation of your own sorter.
- **Forgetting the 2 in 2 tau.** The other single may come first.
- **A normalization from another energy window.** Efficiencies depend on the window, the
  coincidence window and the calibration. Refuse the mismatch in the tool, not in a checklist.
- **Subtracting raw delayeds per bin.** Unbiased, and it doubles the variance of the randoms
  (their noise grows by √2). Smooth them or use the singles.
- **A Gaussian for short tails.** Tail fitting needs the shape inside the object; the tails alone
  cannot give it.
- **Least squares on normalized counts.** A bin of low sensitivity holds zeros and rare huge values.
  Fit counts with a Poisson likelihood.
- **Comparing in normalized units.** S / n per bin blows up where n is small; compare estimates
  with the truth in counts.
- **Units.** mu in 1/cm with lengths in mm is a factor of 10 in the exponent.
- **Decay to the frame's start.** The activity falls during the frame too.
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
know, and normalize another scan with it. *Time:* 90 minutes. The starter, the acceptance tests and
the hints are in `exercises/ch27/e1_normalization/`.

**Exercise 27.2 (M): The randoms of every line.** *Goal:* estimate the randoms of every line from
the singles rates and from the delayed coincidences with their noise removed. *Time:* 90 minutes.
The starter, the acceptance tests and the hints are in `exercises/ch27/e2_randoms/`.

**Exercise 27.3 (E): A head outline and the decay of a frame.** *Goal:* compute the attenuation
correction of an elliptical head outline, off center and turned, and the decay factor of a frame.
*Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch27/e3_attenuation/`.

**Exercise 27.4 (M): The kind of dead time, and its tau, from a decaying source.** *Goal:* find a
unit's dead-time model and tau from the recorded rates of a decaying source, and invert each model
for the true rate. *Time:* 60 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch27/e4_dead_time/`.

## MiniDAQ milestone: the corrections and their inputs {.unnumbered}

::: box-milestone
**Goal.** Every run record carries what the corrections need from the acquisition, and a
corrections tool computes normalization, randoms, attenuation, scatter, dead time and decay from
the list mode and the record, refuses a normalization with other settings, and is measured
against the simulator's truth. **Start:** tag `ch26`. **End:** tag `ch27`.
:::

1. Write change request CR-0013 and ADR 0022; add SRS-COR-001 to SRS-COR-003 and SRS-SIM-023 (SRS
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

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; the trace matrix shows SRS-COR-001 to SRS-COR-003 verified; the measurement's randoms
estimate is within 3% of the truth, the corrected profile of the phantom is flat within 2% rms,
and the tool refuses a normalization from another energy window; every starter of the chapter
fails. Tag `ch27`.

## Summary {.unnumbered}

- Prompts are `n L (A T + S) + R`. The corrections, in order: subtract the randoms, divide by the
  normalization and the live fraction, subtract the scatter, divide by the attenuation, multiply by
  the decay factor.
- MiniDAQ records what the acquisition alone knows: each crystal's singles in the energy window,
  each block's singles, the windows and the window mode, the prompts and delayeds, in the run
  record's `corrections` object. The counter's cost is not measurable on the pipeline benchmark.
- `tools/recon` (TL-30, numpy only) reads the list mode with every check, bins it exactly as the
  C++ histogrammer does, and computes each correction; the simulator's truth sinograms measure
  each one.
- Randoms from the singles must leave out the singles already paired: +31.1% without, -1.8% with.
  The delayed window was +7.1% (the kill-all bias) and much noisier per bin.
- The component-based normalization from six 5 s scans at 10 MBq: crystal efficiencies 3.4% rms,
  bins 1.4%. A normalization belongs to its energy window, coincidence window, window mode and
  calibration, and the tool refuses one that does not match.
- A Gaussian tail fit gave 2.4 times the scatter for a head's short tails; a model's shape scaled by
  Poisson likelihood gave 1.14, and the excess is the randoms in the tails. One scale per slice was
  42% noisy.
- After all corrections the phantom's profile is flat within 1.9% rms, against 1.1% for the truth's
  own noise. The models (outline, scatter shape, dead-time kind) are the residual of H-12, for the
  validation of Chapter 30.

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
  Science Symposium Conference Record, 2003, vol. 5, 3067–3069: a singles estimate corrected for the
  singles in coincidence.

