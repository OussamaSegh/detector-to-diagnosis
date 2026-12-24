# PET physics for software engineers {#ch08}

::: box-why
A coincidence sorter is a filter with physics built in: two photons from one decay arrive within a
nanosecond or two, carry about 511 keV each, and land on opposite sides of the ring. Without the
physics you cannot tell a bug from a physics effect. A sorter losing 6% of its trues at high
activity may have a race, or it may see the expected loss to multiples. When the scatter fraction
rises
from 28% to 33% after a firmware update, a simulator that knows every single's truth explains why.
:::

**Before you start.** Chapters 1 and 2, in particular the MDQ-P1 format and the geometry.
High-school physics is enough; the chapter derives what it uses. Python 3 for Exercises 8.1 and 8.2.
Reading: about 3 hours. Exercises: 6 to 8 hours. Milestone: 4 hours.

## From a decay to two photons

A PET tracer is a molecule the body uses, labeled with an atom that emits a positron, which
annihilates with an electron into two 511 keV photons, almost back to back. The scanner sees two
crystals hit at almost the same time and places the decay on the line between them, the *line of
response* (LOR). Millions of corrected LORs reconstruct into an image.
Figure [](#fig-ch08-annihilation) shows the sequence.

```{.figure #fig-ch08-annihilation src="book/figures/tikz/ch08/annihilation.tex" caption="From a decay to a line of response, not to scale. The positron travels a fraction of a millimeter before it annihilates; the two 511 keV photons leave almost back to back and reach two crystals. The scanner records only the two crystals and the two times." alt="Diagram of part of a detector ring with a decay near the center. A fluorine-18 nucleus emits a positron that wanders a short distance and annihilates with an electron. Two wavy photon arrows labeled 511 keV leave in nearly opposite directions and hit two highlighted crystals on opposite sides of the ring. A dashed line between the two crystals is labeled line of response." width="95%"}
```

Three facts drive the DAQ design:

- There are *two* photons, so detection needs a *coincidence*.
- They are *simultaneous*, within about a nanosecond.
- Their *energy is known*, so a photon arriving with much less probably changed direction.

### Tracers, half-lives and activity

Most PET scans use [18F]FDG, fluorine-18-labeled fluorodeoxyglucose, which maps glucose metabolism;
for dementia, fluorine-18 tracers bind to amyloid plaques (florbetapir, florbetaben, flutemetamol)
or tau tangles (flortaucipir), the proteins of Alzheimer's disease. [Activity]{.idx key="activity"}
is decays per second, in becquerel (1 mCi = 37 MBq), and falls exponentially with the
[half-life]{.idx} T½:

A(t) = A~0~ · 2^(−t / T½)

| Isotope | Half-life | Typical use (varies by clinic) |
|---|---|---|
| Fluorine-18 | 109.8 min | FDG, amyloid and tau tracers |
| Carbon-11 | 20.4 min | Research tracers (needs an on-site cyclotron) |
| Gallium-68 | 67.7 min | Oncology tracers, from a generator |
| Oxygen-15 | 2.04 min | Blood flow (water) |

Fluorine-18 emits a positron in about 97% of decays (NNDC or DDEP tables give the exact branching);
here, "activity" means positron decays per second.

**Worked example: why the DAQ sees a falling rate.** A brain FDG scan typically starts 30 to 60
minutes after injecting at most a few hundred megabecquerels (Guedj et al. 2022, the EANM
guideline). Over a 20-minute acquisition the activity falls by 2^(20/109.8) = 1.135, to 88%; trues
fall by that factor, randoms by 1.135² = 1.29, to 78%. Every count-rate dependent setting must hold
across that range. For carbon-11 the factor is 2^(20/20.4) = 1.97.

Decay correction scales counts to a reference time, so it needs accurate start and stop times in a
time base that does not drift (Chapter 12).

::: box-mistakes
- **Mixing up activity at injection, at scan start and at measurement.** Every activity in a log
  or a file needs its reference time.
- **Mixing minutes and seconds.** Keep times in one unit, with the unit in the name, as MiniDAQ
  does with `Picoseconds`.
:::

## Photon interactions

A 511 keV photon can pass without interacting, be *absorbed* (photoelectric effect), or *scatter*
(Compton effect), giving energy to an electron and changing direction. In tissue almost every
interaction at 511 keV is a Compton scatter; in a heavy crystal, absorption is much more likely
(Figure [](#fig-ch08-interactions)).

```{.figure #fig-ch08-interactions src="book/figures/tikz/ch08/interactions.tex" caption="Three things a 511 keV photon can do. Only the absorbed photon deposits its full energy; the scattered one arrives with less energy and from a new direction." alt="Three panels, each with a block of tissue on the left and a crystal on the right. In the first, a photon crosses both without interacting. In the second, the photon crosses the tissue and is absorbed in the crystal, shown as a small burst. In the third, the photon scatters in the tissue through an angle theta, an electron recoils, and the photon continues at an angle with energy E prime equal to 511 keV divided by two minus cosine theta." width="100%"}
```

### Compton scattering

For a photon of energy E scattered through an angle θ:

E′ = E / (1 + (E / m~e~c²)(1 − cos θ))

At 511 keV, E′ = 511 keV / (2 − cos θ): half the energy at 90°, a third (170 keV) straight back.
Klein-Nishina favors small angles at 511 keV: about a quarter of the photons that scatter once keep
more than 435 keV and look almost unscattered. Figure [](#fig-ch08-compton) plots both formulas.

```{.figure #fig-ch08-compton src="book/figures/plots/ch08/compton.py" caption="Compton scattering at 511 keV. Left: the energy a photon keeps after one scatter; a photon scattered by 25° keeps 467 keV and passes a 435 keV threshold. Right: the Klein-Nishina probability per unit angle (normalized to its peak) is largest at small angles. Generated by `book/figures/plots/ch08/compton.py` from the two formulas." alt="Two line charts. Left: energy kept after a scatter against scattering angle from 0 to 180 degrees, falling from 511 keV to 170 keV, with marked points at 25 degrees 467 keV, 90 degrees 256 keV and 180 degrees 170 keV, and a dashed horizontal line at 435 keV. Right: relative probability against angle, rising to a peak near 35 degrees and falling to zero at 180 degrees." width="100%"}
```

MiniDAQ's simulator uses both formulas directly:

```{.cpp include="minidaq/include/minidaq/sim/physics.hpp" snippet="compton"}
```

Klein-Nishina angles are drawn by rejection sampling (propose cos θ uniformly, accept with
probability f / 2):

```{.cpp include="minidaq/src/sim/detector_simulator.cpp" snippet="kn"}
```

Exercise 8.4 proves the sampler right with a chi-square test, and shows why isotropic scattering
gives a too optimistic scatter fraction.

### Attenuation

A photon crosses a distance x without interacting with probability e^(−μx), where μ is the linear
attenuation coefficient. For water at 511 keV, μ = 0.096 per cm (NIST XCOM, coherent scattering
included), so half the photons interact within 7.2 cm.

**Worked example: attenuation along a line of response.** A decay at depth x on a line through 18 cm
of head sends its photons through x and 18 − x. Both escape with probability e^(−μx) · e^(−μ(18−x))
= e^(−μ · 18) = 0.18, wherever the decay is. So attenuation depends only on the line, can be
measured (with CT) and corrected exactly: PET is quantitative. And over 80% of coincidences through
a head's middle lose a photon. Figure [](#fig-ch08-attenuation) draws the argument.

```{.figure #fig-ch08-attenuation src="book/figures/tikz/ch08/attenuation.tex" caption="Attenuation along a line of response. Wherever the decay is on the line, the two photons together cross the full 18 cm, so the probability that both escape is the same: e^−μ·18^ = 0.18." alt="An ellipse representing a head 18 cm across, with a horizontal line of response through it between two crystals. A decay point sits left of center. Dimension arrows mark the distance x from the left edge to the decay and 18 cm minus x from the decay to the right edge. A formula below states that the product of the two escape probabilities equals e to the minus mu times 18, which is 0.18, for every x on the line." width="90%"}
```

MiniDAQ tracks photons through a water cylinder with exponential free paths and an energy-dependent
μ (a scattered photon is attenuated more), using one geometry function:

```{.cpp include="minidaq/include/minidaq/sim/physics.hpp" snippet="cylinder"}
```

### In the crystal

The crystal should stop the photon in one absorption, so that its light measures the full 511 keV.
Stopping power comes from heavy elements (lutetium, Z = 71; bismuth, Z = 83). A photon that Compton
scatters in the crystal and escapes deposits only the recoil energy, up to the *Compton edge*, 341
keV: a continuum below the photopeak.

The simulator models the crystal with an attenuation coefficient (0.087 per mm for LYSO at 511 keV,
for all energies). It adds a *photofraction*, the probability that an interacting photon deposits
its full energy. It exceeds the photoelectric fraction (about a third for LYSO), since a photon
scattered and then absorbed in the same crystal also lands in the photopeak
(Figure [](#fig-ch08-spectrum)). The photofraction of 0.6 is a modeling choice
(ask your team for your scanner's crystals).

```{.figure #fig-ch08-spectrum src="book/figures/plots/ch08/spectrum.py" caption="Energy spectrum of 0.2 s of simulated singles (5 MBq in a water cylinder, `minidaq_sim`, seed 1). Stacked: singles whose photon scattered in the phantom (orange, hatched) and those whose photon did not (blue). The photopeak at 511 keV is blurred by the 12% energy resolution; the blue continuum below 341 keV is Compton scatter in the crystal; most of the orange is scatter in the phantom, which the window removes, but not all of it. Data: `measurements/ch08/spectrum.txt`." alt="Stacked histogram of singles per 10 keV against measured energy from 0 to 800 keV. Blue bars, photons not scattered in the phantom, form a tall photopeak centered on 511 keV and a lower flat continuum from about 100 to 341 keV. Orange hatched bars, photons scattered in the phantom, form a broad hump from about 100 to 500 keV that tails into the photopeak. A shaded band with dashed edges marks the energy window from 435 to 650 keV." width="100%" inputs="measurements/ch08/spectrum.txt"}
```

::: box-mistakes
- **Treating "scattered" as "low energy".** A photon scattered through 25° keeps 467 keV and
  passes any reasonable energy window. Energy windows reduce scatter; they do not remove it.
- **Confusing scatter in the patient with scatter in the crystal.** Only the first moves the line of
  response far; the second blurs it by a crystal or two (inter-crystal scatter).
- **Using the 511 keV attenuation coefficient for a scattered photon.** At 300 keV, water
  attenuates about 23% more.
:::

## The detector chain

A PET scanner is a ring of detector blocks around a bore, several crystals deep along the axis: one
scan covers a slab of the body, the axial field of view. Figure [](#fig-ch08-scanner) shows it with
the cover off.

```{.figure #fig-ch08-scanner src="book/figures/tikz/ch08/scanner.tex" caption="A brain PET scanner with the front cover taken off, drawn, not to scale. A decay in the head sends two photons to two blocks on opposite sides of the ring; the line between the two blocks is the line of response." alt="A drawing of a scanner seen from the front left: a cylindrical gantry housing with a bore, a patient lying on a bed with the head inside the bore. The front face shows the detector ring as 24 colored blocks around the bore; a dashed outline shows that the ring continues along the axis, and a dimension line above marks the axial field of view. A dot in the head sends two wavy photon arrows in opposite directions to two highlighted blocks, joined by a dashed line of response. Labels on the right name the gantry housing, the detector ring of 24 blocks of crystals and SiPMs, the ring's depth along the axis, the two 511 keV photons and the patient bed." width="100%"}
```

Figure [](#fig-ch08-gantry) shows a clinical PET/CT scanner, cover on.

```{.figure #fig-ch08-gantry src="book/figures/photos/pet-ct-gantry.jpg" caption="A clinical PET/CT scanner's gantry and bore, with the bed in front. The detector ring is inside the housing, around the bore; the controls beside it move the bed. Photo: Romainbehar, CC0 1.0." alt="A photograph of a large pale green scanner housing with a wide circular bore in its middle. A white bed with a sheet leads into the bore from the lower right. On the left of the housing are lit control buttons and a red emergency button; small yellow warning labels sit on the bore's rim." width="60%"}
```

A detector turns a photon into numbers in four steps:

1. A *scintillator crystal* absorbs the photon and emits a short flash of visible light.
2. A *photodetector* turns the light into an electrical pulse.
3. A *front-end ASIC* (application-specific integrated circuit) measures the pulse's start and size.
4. A *digitizer and an FPGA* pack them into event words sent over a link.

Each step adds noise to the time and the energy and has a maximum rate (Figure [](#fig-ch08-chain)).

```{.figure #fig-ch08-chain src="book/figures/tikz/ch08/chain.tex" caption="The detector chain. Each box turns its input into something the next one can measure; the FPGA's event words are what the DAQ software receives." alt="A row of five boxes connected by arrows: scintillator (LYSO crystal), photodetector (SiPM), front-end ASIC, FPGA, and the acquisition PC. A 511 keV photon enters the scintillator. Under each box a small drawing shows its output: a flash of light about 40 ns long, an electrical pulse, a time stamp and an energy in ADC units, packed event words in packets, and Ethernet to the coincidence sorter." width="100%"}
```

Figure [](#fig-ch08-module) takes one block apart.

```{.figure #fig-ch08-module src="book/figures/tikz/ch08/module.tex" caption="One detector block, taken apart, drawn, not to scale. The photon is absorbed in one crystal; its flash of light is kept in that crystal by the reflector and reaches the SiPMs under it, with some shared to the neighbors." alt="An exploded three-dimensional drawing of a detector block, layers stacked from top to bottom with dashed lines showing how they sit on each other. On top, an 8 by 8 array of long crystals separated by white reflector lines; a wavy photon arrow enters one crystal of the front row, which is highlighted, with a star-shaped flash halfway down and an arrow pointing down. Below, a thin clear optical coupling layer; below it an 8 by 8 SiPM array whose pixel under the hit crystal is bright and its neighbors lighter. At the bottom, a larger front-end board with an ASIC chip and a connector. Labels name each layer: the 511 keV photon, the crystals a few millimeters wide and about 2 cm long, the flash of about 15,000 optical photons about 40 ns long, the optical coupling, the SiPM array with most light under the hit crystal, and the front-end board whose ASIC measures time and energy." width="80%"}
```

### Scintillators

| Property | LSO/LYSO | BGO |
|---|---|---|
| Density | about 7.1 to 7.4 g/cm³ | 7.13 g/cm³ |
| Light yield | about 30,000 photons/MeV | about 8,000 photons/MeV |
| Decay time | about 40 ns | about 300 ns |
| Intrinsic radioactivity | yes (lutetium-176) | none |
| Typical use | time-of-flight PET | high-sensitivity, non-TOF PET |

The values are typical; take yours from the supplier's data sheet. The *decay time* sets dead time
and pile-up at high rates (Chapter 11). Lutetium's *intrinsic radioactivity*, a few hundred
becquerels per cubic centimeter, gives an empty LYSO scanner singles, which are useful for
calibration.

### Photodetectors

Photomultiplier tubes (PMTs) have a gain around a million but are bulky, need high voltage and fail
in a magnetic field. *Silicon photomultipliers* (SiPMs) are arrays of thousands of tiny avalanche
photodiodes, each fired completely by one photon; they are compact, run at tens of volts and work inside an MR
scanner. Their gain and dark count rate depend strongly on temperature, so the scanner monitors
temperatures and corrects gains (Chapter 26). Figure [](#fig-ch08-sipm) shows why the signal comes
in steps.

```{.figure #fig-ch08-sipm src="book/figures/tikz/ch08/sipm.tex" caption="A SiPM pixel is an array of microcells. Each detected photon fires one cell completely, so the output is the number of fired cells: in steps of one cell for a few photons, smooth for a scintillation flash, and saturating when most cells have fired." alt="Left: a magnified 12 by 12 grid of square microcells, each with a short line for its quench resistor; twelve cells are highlighted as fired, each with a dot for the photon that fired it, and a legend distinguishes fired from ready cells. Right: three pulses drawn on one time axis, with heights marked 1 cell, 2 cells and 3 cells, the height growing in equal steps; a note says that in a flash thousands of cells fire, so the pulse looks smooth, and that when most cells have fired more light adds little, the saturation of Chapter 26." width="85%"}
```

A PMT is a vacuum tube longer than it is wide (Figure [](#fig-ch08-pmt)); a SiPM array of the same face
fits in a few millimeters.

```{.figure #fig-ch08-pmt src="book/figures/photos/photomultiplier.jpg" caption="A photomultiplier tube beside a ruler in centimeters: the photocathode at the left end, the stack of dynodes that multiply the electrons, and the pins at the right. Photo: Jan Helebrant, CC0 1.0." alt="A photograph of a glass vacuum tube about 13 centimeters long lying on its side above a yellow ruler. The left end is a mirrored cylinder, the photocathode; the middle holds a stack of about a dozen metal rings, the dynodes, joined by wires; pins stick out of the right end." width="70%"}
```

### Front-end ASICs and the FPGA

A front-end ASIC measures two values per pulse. The *timestamp* comes from a time-to-digital
converter: a coarse clock counter plus a fine interpolation. The *energy* comes from integrated
charge or *time over threshold* (PETsys's TOFPET2 is a documented example, Chapter 9). An FPGA on
each board packs
event words and sends them, usually over Gigabit or 10 Gigabit Ethernet.

Older scanners formed coincidences in hardware and sent only pairs; many modern systems send every
single and leave the sorter to software (Chapter 10), as MiniDAQ does. Ask which design your scanner
uses.

::: box-mistakes
- **Assuming the ASIC's energy is in keV.** It is in ADC units or time-over-threshold ticks,
  nonlinear and per channel. Energy calibration (Chapter 26) maps it to keV, and the DAQ must know
  which it carries.
- **Forgetting temperature.** SiPM gain drifts with it. Without temperatures recorded with the data,
  some calibration problems cannot be diagnosed.
:::

## Event types and how they scale

Every pair of singles the sorter accepts is a *prompt*. The truth classes are:

- A **true** coincidence: both photons come from one decay, and neither scattered. Its LOR passes
  through the decay.
- A **scattered** coincidence: at least one photon scattered in the patient. Its LOR is wrong,
  often by centimeters.
- A **random** coincidence: two photons from two decays happened to arrive within the window. Its
  LOR has nothing to do with either decay.
- A **multiple**: three or more singles fall within one window. Which pair, if any, to keep is a
  policy decision (Chapter 10).

One pair cannot be classified; only statistics can. A *delayed window* estimates randoms (Chapter
10), and reconstruction estimates scatter from a model. Figure [](#fig-ch08-event-types) draws the
four classes.

```{.figure #fig-ch08-event-types src="book/figures/tikz/ch08/event-types.tex" caption="The four kinds of prompt. Black dots are decays; the colored line is the line of response the sorter assigns. Only the true passes through its decay." alt="Four panels, each showing a detector ring around a head. True: one decay, and a solid line between two hit crystals passes through it. Scattered: one decay, one photon path bends at a scatter point, and the dashed assigned line misses the decay. Random: two decays each send one detected photon, and the dashed line between the two hits passes through neither decay. Multiple: three hit crystals within one window and a question mark over which pair to keep." width="100%"}
```

### How each scales with activity

Trues and scatters come from single decays, so their rates are proportional to the activity A;
randoms need two decays and grow with A². For two detectors with singles rates S~1~ and S~2~ and a
window |Δt| ≤ τ:

R = 2τ S~1~ S~2~

Exercise 8.3 derives and simulates this. Randoms are proportional to τ, and the randoms-to-trues
ratio grows linearly with activity. Figure [](#fig-ch08-rates) scales the simulated rates of the
table below.

```{.figure #fig-ch08-rates src="book/figures/plots/ch08/rates.py" caption="Trues and scatters grow with the activity A, randoms with A². The curves are the 5 MBq simulation of the table below (435 to 650 keV, 4 ns), scaled; dead time, which bends them all at high activity, comes in Chapter 11." alt="Line chart of rate in thousands per second against activity from 0 to 40 MBq. Trues rise along a straight line to about 380 thousand per second at 40 MBq; scatters rise along a straight line to about 137 thousand; randoms rise along a parabola, below scatters at low activity and crossing them near 28 MBq. Markers at 5 MBq show the simulated points." width="75%"}
```

**Worked example: two detectors at 1 M singles/s.** With τ = 4 ns: R = 2 × 4 × 10^−9^ s × 10^6^ /s ×
10^6^ /s = 8,000 randoms per second. Where randoms equal trues, every true comes with a random that
carries no information; Exercise 8.5 finds that activity for MiniDAQ's phantom with a 10 ns window: near 19
MBq.

### Measured with MiniDAQ's simulator

The simulator counts every class by truth. A uniform cylinder of activity (radius 80 mm, length 100
mm) in water (radius 90 mm, length 180 mm), 5 MBq, 1 second, a 4 ns window:

| Energy window | Trues /s | Scatters /s | Randoms /s | Multiples /s | Scatter fraction |
|---|---|---|---|---|---|
| 100 to 1000 keV | 100,427 | 186,472 | 11,043 | 3,982 | 0.650 |
| 435 to 650 keV | 47,362 | 17,098 | 3,007 | 462 | 0.265 |

The *scatter fraction* is S / (T + S). The energy window cuts it from 65% to 27% but halves the
trues: both photons must deposit their full energy, about 0.6² of pairs. Chapter 11's
noise-equivalent count rate (NECR) picks the best window.

::: box-mistakes
- **Testing a sorter at one activity.** Randoms and multiples grow faster than trues: a sorter right
  at 1 MBq can be wrong, or slow, at 20 MBq.
- **Shifting the delayed window too little.** It must be shifted by more than the largest true
  time difference plus the time resolution, or it counts trues.
:::

## Energy, time and position: the resolution budget

*Energy resolution* decides how well the window rejects scattered photons. *Time resolution* decides
how narrow the coincidence window can be and, if good enough, where along the LOR the decay happened
(time of flight). *Spatial resolution* has physical limits no software removes.

### Energy resolution

Energy resolution is the photopeak's full width at half maximum (FWHM) over its energy: about 10 to
12% at 511 keV for LYSO. σ = FWHM / 2.355, so 12% is σ = 26 keV. The simulator scales resolution as
1/√E, as counting statistics would:

σ(E) = R~511~ · √(511 keV · E) / 2.355

Exercise 8.2 turns a resolution into an energy window and shows why it is asymmetric around 511 keV.

### Coincidence time resolution and time of flight

The *coincidence time resolution* (CTR) is the FWHM of t~1~ − t~2~ for trues from a point source at
the center. It is a few hundred picoseconds on modern clinical time-of-flight scanners (Schaart 2021
reviews 200 to 400 ps).

Time of flight places the decay at x = c Δt / 2 from the midpoint. With c = 0.3 mm/ps, a CTR of 300
ps gives 45 mm FWHM instead of anywhere on 18 cm of head. The signal-to-noise gain is roughly √(D /
Δx). It is about 2 for a head (D ≈ 18 cm) at 300 ps, and about 3 for a whole body (D ≈ 40 cm) (Conti
2009).
Figure [](#fig-ch08-tof) compares the two.

```{.figure #fig-ch08-tof src="book/figures/tikz/ch08/tof.tex" caption="Time of flight. The difference in arrival times places the decay at x = cΔt/2 from the midpoint, with an uncertainty of 45 mm FWHM for a CTR of 300 ps, instead of anywhere on the 18 cm of head." alt="A horizontal line of response between crystal 1 and crystal 2 crosses a box labeled 18 cm of head. A decay point lies 40 mm right of the midpoint, with a dimension arrow labeled x equals c delta t over 2. Above it a bell-shaped curve centered on the decay is labeled 45 mm FWHM for a CTR of 300 ps; a flat dashed line spanning the head is labeled without time of flight, equally likely anywhere on the 18 cm of the line." width="100%"}
```

Each simulated single gets half the pair's time variance, so true pairs have the configured CTR:

| Simulated quantity | Configured | Measured (test) |
|---|---|---|
| Energy resolution at 511 keV | 12.0% | 12.0% ± 0.3% |
| CTR | 300 ps | 300 ps ± 10 ps |
| Photons entering the ring, point source at the center | 36.5% (analytic) | within 0.5% |

### Spatial resolution

Four independent effects limit spatial resolution, so they add in quadrature (Moses 2011):

- **Positron range:** a fraction of a millimeter for fluorine-18 (Levin and Hoffman 1999),
  millimeters for higher-energy emitters.
- **Non-collinearity.** The photons deviate from back to back by about 0.5° FWHM. That blurs the
  center by about 0.0022 × D: 0.66 mm for a 30 cm ring, 1.8 mm for an 80 cm whole-body ring.
- **Crystal size.** A crystal of width d contributes about d / 2.
- **Depth of interaction and parallax.** A photon entering a crystal at an angle can interact in the
  next one. Without a depth of interaction (DOI) measurement, the error grows off center
  (Figure [](#fig-ch08-parallax)).

```{.figure #fig-ch08-parallax src="book/figures/tikz/ch08/parallax.tex" caption="Parallax. A photon that enters a crystal at an angle can interact in the next one; without a measurement of the depth of interaction, the line of response is drawn from the wrong crystal." alt="A row of long, narrow crystals seen from the side. A photon arrives at an angle from the lower left, enters one crystal, highlighted in the Part color, near its front face, and interacts deep in the neighboring crystal, highlighted in orange. A dashed line from the orange crystal shows the line of response as recorded, shifted from the true path." width="80%"}
```

**Worked example: the resolution of MiniDAQ's geometry.** With 2.45 mm crystals, a 30 cm
ring, fluorine-18 and a reconstruction factor of about 1.25 (Moses 2011 uses this
empirical form):

R ≈ 1.25 · √((2.45/2)² + (0.0022 · 300)² + r²) mm

With r = 0.54 mm, the effective FWHM Moses uses for fluorine-18, R ≈ 1.25 · √(1.50 + 0.44 + 0.29) =
1.87 mm at the center. The crystal term dominates and non-collinearity is second, a reason to build
brain scanners small; parallax adds at the edge without DOI. Figure [](#fig-ch08-resolution) also
shows the same crystals in a whole-body ring.

```{.figure #fig-ch08-resolution src="book/figures/plots/ch08/resolution.py" caption="The spatial resolution budget at the center, in quadrature: the crystal term dominates in a 30 cm ring; in an 80 cm ring non-collinearity becomes the largest term. Generated from the formula of the worked example." alt="Horizontal stacked bar chart of squared contributions in square millimeters for two rings. The 30 cm ring with 2.45 mm crystals: crystal size 1.50, non-collinearity 0.44, positron range 0.29, total 2.23, giving R about 1.87 mm. The 80 cm ring with the same crystals: crystal 1.50, non-collinearity 3.10, positron range 0.29, total 4.89, giving R about 2.76 mm." width="95%"}
```

The simulator models non-collinearity (two Gaussian deviations of 0.5° FWHM) and parallax, not
positron range (see its model card).

::: box-mistakes
- **Quoting a single detector's CTR as the scanner's.** CTR is a property of a pair, and one
  detector's time resolution is about CTR / √2.
- **Using FWHM and σ interchangeably.** FWHM = 2.355 σ for a Gaussian. Name which one a number is,
  in the variable if you can (`ctr_fwhm_ps`). And CTR includes the electronics: 100 ps of timestamp
  jitter degrades a 200 ps system.
:::

## The detector simulator

Every algorithm in Part II needs test data with known answers, and real data has no labels. A Monte
Carlo simulator knows, for every single, its decay and whether its photon scattered. MiniDAQ's reads
in an evening and gets the shape and the order of magnitude right; for decisions about the real scanner, use
a validated toolkit such as GATE (Jan et al. 2004).

### What it does

The configuration names the source, the phantom and the detector model:

```{.cpp include="minidaq/include/minidaq/sim/detector_simulator.hpp" from="struct SimulatorConfig {" to="=};"}
```

The source shape, the phantom and the detector model with its defaults are declared above it, in
`minidaq/include/minidaq/sim/detector_simulator.hpp`.

Decays arrive as a Poisson process; each emits two photons, tracked through the phantom into a
crystal:

```{.cpp include="minidaq/src/sim/detector_simulator.cpp" from="// 1. Through the water phantom" to="=}"}
```

The next steps of `track_photon` (the ring, the crystal, the energy, the time and what the board
reports) are in `minidaq/src/sim/detector_simulator.cpp`.

Every single carries its truth:

```{.cpp include="minidaq/include/minidaq/sim/detector_simulator.hpp" snippet="truth"}
```

### Time order

Flight time (about half a nanosecond to the ring) and the time blur (clamped to ±6σ) move singles
out of decay order. A small min-heap releases a single only when no future decay can produce an
earlier one:

```{.cpp include="minidaq/src/sim/detector_simulator.cpp" snippet="order"}
```

`OutputIsTimeOrderedAndValid` checks 100,000 singles at 20 MBq. The clamp changes the distribution
by less than one single in 10^8^ and makes the bound provable.

### Counting by truth

`count_coincidences` is the yardstick for Chapter 10's sorter, and it is deliberately simple. The
box gives its rules as steps, the same steps you follow to count a stream by hand.

::: {.box-steps #steps-ch08 title="On the job: count coincidences by truth"}
1. Apply the energy window first.
2. Open a fixed window at the first unused single.
3. If the window holds two singles, make a coincidence and classify it from the truth.
4. If it holds more, count a multiple.
:::

The function's window loop:

```{.cpp include="minidaq/src/sim/truth_counter.cpp" snippet="window"}
```

### The model card

A simulator's assumptions belong next to its code, so nobody uses it for what it cannot do:

| Modeled | Left out |
|---|---|
| Poisson decays, point and uniform cylinder sources | Positron range; positron fraction (every decay emits a pair) |
| Non-collinearity, 0.5° FWHM | Decay of the source during the run |
| Compton scatter in water, Klein-Nishina angles, energy-dependent attenuation | Photoelectric absorption and Rayleigh scattering as separate processes in water (their attenuation is in μ, and every interaction is treated as Compton) |
| One ring of crystals with depth of interaction (parallax) | Gaps between blocks, inter-crystal scatter, light sharing |
| Crystal attenuation (one μ for all energies) and a photofraction | Crystal energy dependence, the Compton continuum of multiple interactions |
| Gaussian energy blur (1/√E) and time blur (CTR) | Dead time, pile-up, time walk, ASIC nonlinearity (Chapters 9 and 11) |
| Energy threshold | Lutetium background, dark counts, electronic noise |

It runs at about 0.85 M decays per second on one core (5 MBq for 1 s took 5.9 s), slower than real
time above about 1 MBq. Chapter 10's throughput tests use recorded streams.

::: box-mistakes
- **Testing an algorithm with data built on its own assumptions.** If the sorter and the simulator both
  assume back-to-back photons, the test cannot find a sorter that fails without them.
- **A simulator without a seed.** MiniDAQ's is deterministic for a seed and a standard library
  implementation.
:::

## Brain PET

### Why a dedicated scanner

A whole-body ring is about 70 to 80 cm across. A ring sized for the head puts the crystals closer:
each covers a larger solid angle, non-collinearity blur shrinks, and the scanner is smaller and
cheaper. The price is parallax, as more lines of response cross crystals at steep angles.
Figure [](#fig-ch08-rings) draws both rings at the same scale.

```{.figure #fig-ch08-rings src="book/figures/tikz/ch08/rings.tex" caption="A whole-body ring and a brain ring at the same scale. The smaller ring puts every crystal closer to the head." alt="Two detector rings drawn at the same scale, each around the same head outline. The whole-body ring is about 80 cm across with the head small in its center, labeled non-collinearity blur at the center 1.8 mm. The brain ring is 30 cm across and fits closely around the head, labeled non-collinearity blur 0.66 mm, each crystal covers a larger solid angle, more parallax." width="80%"}
```

The clinical case is dementia. Amyloid-targeting treatments are approved in some markets, which
change yearly. So more patients need a brain PET to confirm amyloid, the use compact brain scanners
are designed for. This book describes no product's internal design; ask your team which publications
to read first.

### What it means for the DAQ

A compact scanner has lower total singles rates but high per-crystal rates. Time-of-flight gains are
smaller for a head, so a brain scanner may trade timing resolution for cost. DOI, if measured, adds
a field to every event word and a calibration.

::: box-regulated
- **Performance claims.** Resolution, sensitivity, count-rate performance and image quality in
  labeling and submissions come from standardized measurements on the real scanner (NEMA NU 2,
  Chapter 11), never from a simulator.
- **Software tools used for verification.** A simulator that generates expected results of
  verification tests (such as the sorter's in Chapter 10) is a tool whose fitness must be justified;
  the model card and its tests start that record (tool confidence, Chapter 20).
- **Simulated data must never look like patient data.** List-mode files written from simulations
  carry a header field that says so (Chapter 12), and never contain patient identifiers.

:::

::: box-askteam
1. What does the event word contain (time, energy, crystal or pixel, DOI), in which units, and who
   owns its specification?
2. Which scintillator and photodetector do we use, with which measured energy resolution, CTR and
   photofraction?
3. Are coincidences formed in hardware (FPGA) or software, and how were the default time and energy
   windows chosen?
4. Does the detector measure depth of interaction? How is it encoded and calibrated?
5. Which simulation toolkit (GATE or another) does the physics team use, and do its outputs test the
   sorter?
:::

## Exercises {.unnumbered}

**Exercise 8.1 (E): The coincidence time window for a 30 cm ring.** *Goal:* compute the window
width that loses no true coincidence for photons crossing the full ring diameter, add the timing
resolution, and compute how many trues the window keeps. *Time:* 30 minutes. Files:
`exercises/ch08/e1_time_window/`.

**Exercise 8.2 (E): An energy window for 10% resolution.** *Goal:* for 10% energy resolution at 511
keV, choose an energy window and justify both edges: the photopeak fraction each keeps, and the
smallest scatter angle the lower edge rejects. *Time:* 45 minutes. Files:
`exercises/ch08/e2_energy_window/`.

**Exercise 8.3 (M): The randoms rate, derived and measured.** *Goal:* derive R = 2τ S~1~ S~2~, and
estimate it for two detectors at 1 M singles/s with a 4 ns window. Check it by counting chance pairs
between two simulated, independent streams. *Time:* 1.5 hours. Files:
`exercises/ch08/e3_randoms/`.

**Exercise 8.4 (M, extra): Sampling Compton scattering.** *Goal:* the Compton energy formula and
a Klein-Nishina sampler, proven right statistically. *Time:* 1.5 hours. Files:
`exercises/ch08/e4_klein_nishina/`.

**Exercise 8.5 (M, extra): Trues, scatters and randoms versus activity.** *Goal:* sweep the
simulator's activity from 1 to 8 MBq, count every class by truth, and fit power laws. *Time:* 2
hours. Files: `exercises/ch08/e5_rates_vs_activity/`.

**Exercise 8.6 (A): Audit an agent's coincidence finder.** *Goal:* an agent added `find_pairs`, a
coincidence finder that takes all goods, to this chapter's toolkit. Its change passes the four tests
it wrote, and it says the output is deterministic. Using this chapter's physics as the oracle,
decide whether it is right and write the tests that prove it. *Time:* 1 hour. Files:
`exercises/ch08/audit-coincidence-pairs/`.

## MiniDAQ milestone: the detector simulator {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ can generate a realistic, time-ordered stream of singles from a source in a
phantom, with ground truth for every single, and count trues, scatters, randoms and multiples
by truth. **Start:** tag `ch07`. **End:** tag `ch08`.
:::

1. Add `minidaq/include/minidaq/sim/physics.hpp` (Compton kinematics, Klein-Nishina shape,
   water attenuation, ray geometry) with `test_physics.cpp`.
2. Add `DetectorSimulator` (`sim/detector_simulator.hpp` and `.cpp`). It holds configuration and
   validation, decays, transport through the phantom, detection with parallax, energy and time
   blur, threshold, time-ordered output and statistics.
3. Add `count_coincidences` (`sim/truth_counter.hpp` and `.cpp`).
4. Add `test_detector_simulator.cpp`. It tests invalid configurations (NaN in any field
   included), determinism, time order, decay rate, and axial acceptance against the analytic
   value. It also tests energy resolution, CTR, scatter rejection, and trues linear and randoms
   quadratic in activity.
5. Add the tool `minidaq_sim` (statistics, counts by truth, optional MDQ-P1 words and a truth
   CSV) and the figure script `book/figures/plots/ch08/spectrum.py`.

**Definition of done.** `ci/run_all.sh` is green on all six presets, and `tools/static_analysis.sh`
reports nothing. `architecture.layers` passes: the simulator is in the core layer and uses no I/O.
`minidaq_sim --activity 5e6 --seconds 1` reports a scatter fraction between 0.2 and 0.35 in the 435
to 650 keV window. Tag `ch08`.

## Summary {.unnumbered}

- PET detects an annihilation's two 511 keV photons in coincidence, and the decay lies on the line
  of response. Activity falls with the half-life during a scan. Trues fall linearly with it, and
  randoms with its square.
- In tissue, 511 keV photons mostly Compton scatter, often by small angles the energy window cannot
  remove. Attenuation depends only on the line, so it can be corrected.
- Prompts are trues plus scatters plus randoms; multiples need a policy. R = 2τ S~1~ S~2~.
- Energy resolution sets scatter rejection. CTR sets the window and the time-of-flight gain.
  Crystal size, non-collinearity, positron range and parallax limit spatial resolution.
- MiniDAQ's simulator produces time-ordered singles with ground truth; its model card says what it
  cannot do.

## Further reading {.unnumbered}

- S. R. Cherry, J. A. Sorenson, M. E. Phelps, *Physics in Nuclear Medicine*, 4th ed.,
  Elsevier Saunders, 2012: the chapters on interactions of radiation with matter,
  scintillation detectors and PET.
- D. L. Bailey, D. W. Townsend, P. E. Valk, M. N. Maisey (eds.), *Positron Emission
  Tomography: Basic Sciences*, Springer, 2005.
- W. W. Moses, "Fundamental limits of spatial resolution in PET", *Nuclear Instruments and
  Methods in Physics Research A* 648 (2011) S236–S240.
- C. S. Levin, E. J. Hoffman, "Calculation of positron range and its effect on the
  fundamental limit of positron emission tomography system spatial resolution", *Physics
  in Medicine and Biology* 44 (1999) 781–799.
