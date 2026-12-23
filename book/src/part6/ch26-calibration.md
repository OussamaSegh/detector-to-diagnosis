# Detector calibration: energy, timing and the procedure behind them {#ch26}

::: box-why
After a block was replaced, the daily quality-control images have a faint ring. A diff of the 18,432
rows of two calibration tables shows the new block's gains changed, as they should. But so did every
crystal's delay, by up to 300 ps: the technician used a point source at the center, not the cylinder
phantom. Crystal gains differ by 10% and every channel has its own delay. This chapter builds the
calibration table, its checks, its correction and the procedure that makes it.
:::

**Before you start.** Chapter 8 (PET physics: photopeak, Compton scatter, time of flight), Chapter
10 (the coincidence sorter), Chapter 12 (the list-mode file and its run record), Chapter 15 (risk
management) and Chapter 22 (the SiPM bias). You need Python 3 with numpy. Reading: about 3 hours.
Exercises: 5 to 6 hours. Milestone: 6 hours. If time is short, do Exercises 26.1 and 26.3.

## What an uncalibrated detector reports

### Three ways two crystals differ

The board of Chapter 9 sends a crystal number, an 11-bit energy code and a time stamp in 5 ps
units. MiniDAQ took the energy as code times 0.5 keV and the time as sent, which is right only for
an ideal detector. Real crystals differ in three ways:

- **Gain.** Light yield, light collection, photon detection efficiency and overvoltage (Chapter 22)
  vary; the code per keV varies by about 10% (ask your team for your detectors).
- **Saturation.** A fired SiPM cell cannot fire again within the pulse, so the response bends: of
  N cells and n photons, about N (1 - exp(-n / N)) fire. In energy terms, S(E) = E_sat
  (1 - exp(-E / E_sat)), with E_sat measured on the bench. With E_sat = 1500 keV, 511 keV reads
  like 433 keV, 15% low.
- **Delay.** Each channel's path from interaction to time stamp differs by hundreds of
  picoseconds before calibration, against a specified resolution of a few hundred (Chapter 8).

The crystal number is calibrated first. Where light spreads over several SiPMs (Chapter 8), a flood
histogrammed by position shows one blob per crystal on an irregular grid, and a lookup table maps
positions to crystals. MiniDAQ's boards do this; Exercise 26.2 builds the table, and
Figure [](#fig-ch26-flood) shows its solution.

```{.figure #fig-ch26-flood src="book/figures/plots/ch26/floodmap.py" inputs="exercises/ch26/e2_flood_map" caption="The flood map of a 16 by 16 block, drawn with the exercise's solution on a synthetic flood (seed 26). The light sharing compresses the edge crystals and bends the rows; the peaks still come in order, and the lookup table assigns every pixel to its nearest peak." alt="Three square images of the same flood on a dark background, a grid of 16 by 16 bright blobs, closer together near the edges and with rows that sag slightly. Middle: a dot on each blob and white lines joining the dots row by row, each line following its slightly curved row. Right: thin white boundaries between the blobs, the lookup table's regions, one cell around each blob, narrower near the edges." width="100%"}
```

`minidaq_sim --gain-spread 0.1 --saturation 1500 --time-skew 500` simulates all three: gains of
10% rms (kept within 0.6 to 1.6), E_sat of 1500 keV, delays of 500 ps rms (kept within 4 ns).
`--crystal-truth FILE.csv` writes what a calibration should find. Figure [](#fig-ch26-saturation)
draws the curve.

```{.figure #fig-ch26-saturation src="book/figures/plots/ch26/saturation.py" caption="The SiPM's saturation with E_sat = 1500 keV (left), and how far a quadratic fitted to its inverse is from the exact inverse (right). Fitted on 200 to 700 keV it stays within 0.44% there; fitted down to 100 keV it is 1.5% off at the low end." alt="Left: response against deposited energy, a straight dashed line for a linear detector and a curve bending below it, with 511 keV reading as 433, 15% low. Right: the error of the quadratic in percent against energy, a solid curve for a fit on 200 to 700 keV within about plus or minus 0.4%, and a dashed curve for a fit on 100 to 700 keV reaching 1.5% at 100 keV; the energy window is shaded." width="100%"}
```

### What it does to the data

On the simulated detector, the summed spectrum has its photopeak at 435 keV instead of 511, and is
23.0% FWHM wide instead of 12.0% (`measurements/ch26/calibration.txt`). MiniDAQ's energy window of
435 to 585 keV (Chapter 10) cuts through most photopeaks: a high-gain crystal keeps all of its
photopeak, a low-gain one half. Normalization (Chapter 27) can partly correct the pattern, but not
the position-dependent scatter fraction. Figure [](#fig-ch26-spectra) shows the effect.

```{.figure #fig-ch26-spectra src="book/figures/plots/ch26/spectra.py" caption="Energy spectra from the simulator's model, drawn with a fixed seed. Each crystal's photopeak sits where its gain puts it, and the energy window keeps a different share of each; the summed spectrum is wide and low until the calibration puts every photopeak at 511 keV." alt="Left: four crystals' spectra as reported, with gains 0.85, 0.95, 1.08 and 1.20, photopeaks between about 370 and 520 keV, against the shaded window from 435 to 585 keV. Right: the summed spectrum of 2,000 crystals, uncalibrated with a broad peak at 435 keV and 23% FWHM, and calibrated with a narrow peak at 511 keV and 12% FWHM." width="100%"}
```

Delays do the same to time: 1 ns between two crystals puts their true coincidences 1 ns off
center, and the time of flight (Chapter 8) 15 cm off.

## The calibration table

### The model

MiniDAQ's table holds four numbers per crystal:

```{.cpp include="minidaq/include/minidaq/processing/calibration.hpp" snippet="crystal"}
```

The energy is a quadratic in the code c, E = a + b c + q c^2; the time is the reported time minus
the offset. The identity table (a = 0, b = 0.5 keV, q = 0, offset 0) is used without a calibration.
The table also records its scanner, id, version, validity, detector temperature and procedure.

A lookup table of 2,048 energies per crystal would be exact but 150 MB; three coefficients fit in
300 kB and make a wrong curve visible. The exact inverse, E = -E_sat ln(1 - S / E_sat), is not a
quadratic. Fitted over 200 to 700 keV it is within 0.44% for every simulated crystal. Fitted down to
100 keV it is 1.5% off somewhere, so the range of validity is documented (ADR 0021). Applying it costs
three multiplications, two additions and a subtraction:

```{.cpp include="minidaq/include/minidaq/processing/calibration.hpp" snippet="apply"}
```

### The limits of a working detector

`CalibrationTable::make` refuses the whole table if any entry exceeds limits no working detector
exceeds. The curvature check is below; `check_entry` in `minidaq/src/processing/calibration.cpp`
has all six:

```{.cpp include="minidaq/src/processing/calibration.cpp" from="// Curvature bounded each way" to="=}"}
```

The limits are loose on purpose: they bound what the server will ever apply, whoever made the table.
One was wrong at first. The curvature was bounded at 40% of the linear term at the top code, both
ways, but saturation bends the curve up. For gain 0.6 and E_sat 1500 keV the quadratic term at
code 2,047 is 1.15 times the linear one. The server refused the first real table for all 18,432
crystals. The limit is now 0.4 down and 1.5 up, with a test on each side.

### The file and its integrity

The table is a JSON document of about 1 MB (`docs/formats/calibration.md`) with a CRC-32. The
reader is strict (Chapter 17): every key required, no unknown key, every number refused rather than
rounded when it does not fit its type, and the first five bad values of each array named.
Figure [](#fig-ch26-table) puts the parts together.

```{.figure #fig-ch26-table src="book/figures/tikz/ch26/table.tex" caption="The calibration table: a header that says what the table is for and until when, four numbers per crystal (the entries shown are examples), and what makes the server refuse the whole table." alt="Left, the header with id CAL-0002 version 2, scanner MDQ-REF-0001, made 2026-11-03 and valid until 2027-02-01, procedure CP-026, 25 degrees, and the CRC-32; below it a table with columns crystal, a, b, q and offset in ps for crystals 0, 1 and 18431, and the two formulas. Right, five reasons the server refuses a table: a CRC that does not match, another scanner, expired, an entry outside the limits, a missing or unknown key." width="85%"}
```

The CRC covers the coefficients as the reader converted them: 16 bytes per crystal, three floats
and an integer, little-endian:

```{.cpp include="minidaq/include/minidaq/processing/calibration.hpp" snippet="canonical"}
```

Two readers that round a decimal differently get different coefficients, which a CRC over the text
would miss, so the procedure writes each coefficient as the exact decimal of its float. A CRC
detects damage, not forgery; ADR 0021 records why neither a signature nor SHA-256 (no OpenSSL in the
configuration layer, Chapter 14) was chosen at first. Release 1.3.0 added the signature as an option
(`tools/calib --sign`, `--calibration-keys`), passed to the service as a function so the
configuration layer still knows nothing of OpenSSL (Chapter 25, ADR 0034).

### Which table, for which scanner, until when

The acquisition configuration names the table and the scanner it must belong to (schema 1.4):

```json
"calibration": { "file": "calibration/CAL-0002.json",
                 "scanner_serial": "MDQ-REF-0001", "drift_tolerance_percent": 2.0 }
```

The path is relative to the data root, `/var/lib/minidaq`; since release 3.0.0 no file outside it is accepted
(CR-0048, Chapter 17). The service checks the table at configuration, before the patient is on the
bed (the signature check before these is in `minidaq/src/control/acquisition_service.cpp`):

```{.cpp include="minidaq/src/control/acquisition_service.cpp" from="auto parsed = config::parse_calibration(text);" to="table = std::make_shared<const CalibrationTable>"}
```

The most likely wrong table is one copied from another scanner of the same model; the serial check
makes that a configuration error, and the expiry catches a calibration nobody renewed. The
measurement configured `minidaq_server` with the right serial and with another:

```{.text include="measurements/ch26/calibration.txt" from="## 4." to="## 5."}
```

The status (control API 2.4), the run record and every list-mode file name the table
(SRS-CAL-005), so the runs a bad table touched are a search.

## Applying the table in the pipeline

### The decode stage

The decode stage applies the table to each batch right after decoding, unless it is the identity
(`calibration` is then null; the whole stage is `run_decode` in
`minidaq/src/pipeline/acquisition_pipeline.cpp`):

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="decode-count"}
```

Its cost was not measurable: BM_Pipeline/4096/64 (Chapter 5) ran at about 30 M singles/s with and
without a table.

### A time correction reorders the singles

The sorter relies on time order across batches (Chapter 10), and the correction breaks it. A
single at 1,000 ps with offset -300 ps becomes 1,300 ps; one at 1,100 ps with offset +400 ps becomes
700 ps. If the first already left in an earlier batch, the second is late and loses its
coincidences.

A single can come out at most the spread of the offsets earlier than one already seen. So the sort
stage holds back the singles within that spread of the newest one for the next batch.
Figure [](#fig-ch26-reorder) shows the example.

```{.figure #fig-ch26-reorder src="book/figures/tikz/ch26/reorder.tex" caption="A time correction reorders the singles. A arrives first and is corrected to later; B arrives later and is corrected to earlier. The sort stage holds back every single within the offsets' spread of the newest corrected time." alt="Two time axes from 600 to 1400 ps. On the reported axis, A at 1000 ps with offset minus 300 and B at 1100 ps with offset plus 400. Arrows take A to 1300 and B to 700 on the corrected axis. Below, a bar shows the singles older than the newest corrected time minus the spread of the offsets as free to go, and those within the spread as held for the next batch." width="90%"}
```

The sort stage holds them back:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" from="// Orders each batch by time." to="const std::int64_t hold_ps"}
```

The comment at the top is the proof; the rest of `run_sort` does the holding back.
`CalibratesEverySingleAndTheCorrectionMakesNoneLate` runs
offsets spanning 600 ps: without the hold-back 47 singles came out late, with it none. The
simulated detector's spread is 4,077 ps (`time_spread_ps` in the status).

## Making the table: the procedure

### The calibration acquisition

The procedure, `tools/calib`, is Python with numpy only (TL-29). It takes one calibration
acquisition's singles:

```text
python3 -m tools.calib SINGLES.words --out CAL-0002.json --report report.json \
    --id CAL-0002 --version 2 --serial MDQ-REF-0001 --e-sat 1500
```

and writes the table, or refuses and says why. The source is a uniform cylinder centered in the
ring, without scatter material: `minidaq_sim --source cylinder --phantom 0` at 20 MBq for 3 s gave
29 million singles, at least 809 in each photopeak. A real scanner uses a few MBq for minutes. Why
it must be a cylinder is shown under the delays. Figure [](#fig-ch26-procedure) is the order of the steps, and
the box lists them with their sections.

::: {.box-steps #steps-ch26 title="On the job: calibrate the crystals"}
1. **Acquire a centered uniform cylinder**
   (`minidaq_sim --source cylinder --phantom 0` in simulation).
2. **Fit each crystal's photopeak** with `tools/calib` ("Photopeaks").
3. **Fit the energy curve** ("The energy curve").
4. **Solve the delays by least squares** from isolated pairs in the calibrated window, with the
   outliers trimmed ("Delays by least squares").
5. **Check every crystal against the acceptance criteria**, and write a table only if all pass
   ("Acceptance criteria").
:::

```{.figure #fig-ch26-procedure src="book/figures/tikz/ch26/procedure.tex" caption="The calibration procedure. The energy comes first, because the pairs for the delays are chosen in the calibrated window; the acceptance criteria decide whether a table is written at all." alt="Flow: acquisition of a centered cylinder at 20 MBq for 3 s, photopeak per crystal, energy curve, isolated pairs in the calibrated window, delays by least squares with outliers trimmed, acceptance criteria per crystal. If all pass, a table with id, version and CRC is written; if one fails, no table, and a report names each crystal. A note lists the criteria: counts, fit, curve error, gain limits, pairs and at least 40 partners." width="65%"}
```

### Photopeaks

Each crystal's spectrum has 4 codes per bin; its photopeak is a Gaussian on a background. All
18,432 crystals are fitted at once with array operations; the excerpt is the core of
`fit_photopeaks` in `tools/calib/energy.py`:

```{.python include="tools/calib/energy.py" from="# The background bands: 3 to 3.5" to="w = y * y"}
```

Three choices in `fit_photopeaks` were each wrong once:

- **The background bands.** Bands at 2 to 2.5 sigma still hold the peak's tails (13% of its height
  at 2 sigma) and made sigma 11.5% too small. At 3 to 3.5 sigma the Gaussian is down to 1%.
- **Guo's weights.** A Gaussian is a parabola in the logarithm, so a linear fit gives center and
  width without iteration. Unweighted, the noisy tail counts weigh as much as the peak; Guo's
  weights, the counts squared, fix that.
- **Half a bin.** Bin k holds codes 4k to 4k + 3, so its center is 4k + 1.5. Forgetting it biases
  every gain by 0.15%, the size of the whole calibration's error.

The gain is the photopeak's code divided by S(511) / 0.5 keV.

### The energy curve

With gain g, the code for energy E is c = g S(E) / 0.5 keV. The procedure fits the quadratic to
its exact inverse over 200 to 700 keV:

```{.python include="tools/calib/energy.py" snippet="curve"}
```

`worst`, the largest distance in the range, is bounded at 1%; here it was at most 0.44%. A wrong
E_sat gives a curve that fits the wrong inverse perfectly (see "What the criteria cannot see").

### Delays by least squares

A pair seen by crystals i and j has t_i - t_j = (d_i - d_j) + (flight-time difference) + noise.
For a centered uniform cylinder, activity along each line is symmetric about its midpoint, so the
flight-time difference averages zero. The delays are then the least-squares solution of
t_i - t_j = d_i - d_j, up to a constant. The pairs are two calibrated singles in the window closer
than 4 ns, with no third within 4 ns:

```{.python include="tools/calib/timing.py" snippet="pairs"}
```

With 18,432 unknowns, the normal equations are L d = r. L is the Laplacian of the graph of
crystals joined by pairs: L_ii counts crystal i's pairs, and L_ij is minus the pairs of i with j. L is
sparse, symmetric and positive semi-definite, so conjugate gradients solve it, and L x needs only
two `bincount`s (the conjugate-gradient loop follows in `tools/calib/timing.py`):

```{.python include="tools/calib/timing.py" from="def solve_delays(" to="cj, weights=x[ci], minlength=n_crystals)"}
```

On 2.7 million pairs it took 54 iterations and a few seconds. Random coincidences pull every delay
toward zero, so the procedure sets aside pairs beyond four robust standard deviations and solves
again until the set stops changing:

```{.python include="tools/calib/timing.py" snippet="trim"}
```

It set aside 177,407 of the 2,730,558 pairs, 6.5%. The rest have a residual of 326 ps rms: the
resolution (300 ps FWHM, 127 ps rms) plus the cylinder's flight times (80 mm from a line's midpoint
is 530 ps).

### Results against the truth

The simulator's truth allows the comparison a real calibration never gets:

| Quantity | Result |
|---|---|
| Gain error | mean +0.026%, rms 0.18%, worst 0.74% |
| Each crystal's true photopeak through its curve | mean 511.2 keV, rms 1.1 keV, worst 4.3 keV from 511 |
| Delay error (common constant removed) | rms 20.9 ps, worst 90 ps, for delays of 496 ps rms |
| Delay error in the two rings at each end | rms 22.8 ps, mean +9.8 ps |
| Summed photopeak | 435 keV and 23.0% FWHM before, 511 keV and 12.0% after |
| Time | 95 s to simulate, 29 s to calibrate |

: The calibration of the simulated detector (measurements/ch26/calibration.txt, section 1). Gains of
10% rms, E_sat 1500 keV, delays of 500 ps rms, a cylinder at 20 MBq for 3 s.

The end rings are biased because the 100 mm cylinder in a 118 mm ring is seen asymmetrically by
oblique lines; a longer cylinder would remove the 10 ps.

## Acceptance criteria

### What the procedure checks

The procedure writes a table only when every crystal passes every criterion. The whole list is
`CRITERIA` in `tools/calib/__main__.py`; the two for the delays are:

```{.python include="tools/calib/__main__.py" from="# Distinct crystals each crystal is paired" to="\"max_residual_ps\": 400.0,"}
```

Each bounds what one step can get wrong. Counts and pairs bound the statistical errors, and width
and gain a fit that found something else. The curve error bounds the model, and the residual what
the delays did not explain (ask your team for the limits, against your scanner's specification). Then come the
server's own limits, which `server_refusals` in `tools/calib/table.py` applies:

```{.python include="tools/calib/table.py" from="# The server's own limits" to="\"max_abs_time_offset_ps\": 5000}"}
```

On failure it names every failing crystal, writes no table, and exits with 1. A 0.5 s acquisition
gave:

```{.text include="measurements/ch26/calibration.txt" from="## 3." to="## 4."}
```

### The calibration that passed and was wrong

The measurement repeated the opening: a point source at the center, 3 s.

```{.text include="measurements/ch26/calibration.txt" from="## 2." to="## 3."}
```

Without the partners criterion every crystal would have passed. The residual was 129 ps, smaller than the cylinder's 326 ps, yet the delays
were 130 ps rms wrong. A central point pairs each crystal only with the few opposite it, so the
graph falls into groups joined by a few pairs, and between groups a constant per group explains the
data equally well. The solver needed 740 iterations instead of 54, the sign of a nearly disconnected
graph. Figure [](#fig-ch26-graph) draws the two graphs.

```{.figure #fig-ch26-graph src="book/figures/tikz/ch26/graph.tex" caption="The graph of pairs for three crystals of a 24-crystal ring. A centered cylinder gives each crystal a fan of partners across the ring, which ties every delay to every other; a point source at the center gives each crystal only the crystals opposite, and the graph falls into groups." alt="Two rings of 24 crystals. Left, uniform cylinder: three crystals each joined by lines to nine crystals across the ring, forming a dense web. Right, point source: the same three crystals each joined only to the three crystals directly opposite. Notes give the measured numbers: least partners 178 and delays right to 21 ps for the cylinder; a median of 13 partners, 740 iterations and delays 130 ps wrong for the point source." width="70%"}
```

The criterion counts each crystal's distinct partners: at least 40. The cylinder gave at least
178, the point source a median of 13 (at least 7). A fit's quality says how well the model explains the data, not
whether the data could determine it. Exercise 26.3 writes the connectivity check.

### What the criteria cannot see

Some inputs make a table that passes everything and is wrong:

- **E_sat.** A wrong value puts each photopeak at 511 keV and every other energy off, and with it
  Chapter 27's scatter correction. A second line sees it: Exercise 26.4 uses lutetium's 307 keV.
- **The source's position.** A cylinder 20 mm off center gives some lines up to 133 ps of mean
  flight-time difference, absorbed into the delays (Exercise 26.3).
- **A detector that changed during the acquisition** gives a table of its average.

So H-11 keeps a residual risk, controlled by daily quality control with a phantom
(ask your team). The source, its holder and its position are part of the procedure,
which is versioned and named in the table's `procedure` field.

## Watching the calibration during a run

A table drifts: temperature (Chapter 22 compensates imperfectly), a replaced board, an ageing
SiPM. So every run, the decode stage counts calibrated singles between 430 and 590 keV per block:

```{.cpp include="minidaq/include/minidaq/processing/calibration.hpp" from="// The photopeak position per detector block" to="void reset() noexcept;"}
```

and the status reports each block's count and mean energy. Once a block has 1,000 singles, it is
flagged if its mean is further from 511 keV than the tolerance (`calibration_json_locked`):

```{.cpp include="minidaq/src/control/acquisition_service.cpp" from="constexpr std::uint64_t enough = 1'000;" to="=}"}
```

Scatter pulls the window mean down: with a 90 mm water phantom it was 506.5 keV, 0.9% below 511
(section 5 of the measurement), so a 2% tolerance leaves about 1% for real drift. A flagged block
is a reason to look, not a fault (ask your team how a drift alarm is handled); in
daily quality control it is a reason to recalibrate.

::: box-regulated
- **The procedure is a tool that makes part of the product.** IEC 62304 asks you to plan the
  development's tools, and ISO 13485 to validate
  production and service software whose output is not fully verified afterwards. Nobody checks a
  table crystal by crystal, so the procedure is a class T3 tool (TL-29), with its tests, the
  measurement against the truth and the server's checks as evidence
  (`docs/regulatory/verification/tools.md`).
- **A wrong calibration is a hazard.** H-11 refines the preliminary hazard of data recorded with
  wrong settings; its controls are the server's refusal of a damaged, foreign or expired table
  (RC-35), the procedure's acceptance criteria (RC-36), the photopeak monitor (RC-37), and the run's
  record of its table (RC-38), which makes a bad table's consequences traceable.
- **The table is a configuration item.** Its id, version, scanner serial and CRC identify it as a
  SOUP item's version identifies the SOUP. A site's tables are records of the device's servicing;
  who may make them, with which procedure version and which source, belongs in the service
  documentation (ask your team).
- **The acceptance criteria are requirements.** SRS-CAL-007 states them, and tests show that the
  procedure refuses each kind of bad input. Changing a criterion is a change to a requirement, with
  a change request.
:::

::: box-mistakes
- **Checking the table only in the tool.** The server must check what it applies, with limits of
  its own.
- **Validating the fit on the data it was fitted to.** Keep a check on something the fit did not
  see, such as a second energy line.
:::

::: box-askteam
1. Which calibrations does the scanner have (energy, timing, crystal identification, normalization),
   who makes each one, with which source, and how often?
2. Where are the calibration tables applied: on the boards, in the acquisition software, or in the
   reconstruction? Who owns each step?
3. What are the acceptance criteria of each calibration procedure, and which input mistakes would
   pass them?
4. How does an acquisition know which tables it used, and how would you find every scan made with a
   table that turned out to be wrong?
5. What happens when a table expires, and what happens when a block is replaced?
6. How is the drift of a calibration watched between calibrations, and what does an alarm lead to?
7. Is the calibration procedure validated as a production or service tool, and where is the record?
:::

## Exercises {.unnumbered}

**Exercise 26.1 (M): Find a crystal's photopeak.** *Goal:* fit the 511 keV photopeak of one
crystal's spectrum as a Gaussian on a straight background, and turn its center into the crystal's
gain. *Time:* 75 minutes. Files:
`exercises/ch26/e1_photopeak/`.

**Exercise 26.2 (M): A flood map and its crystal lookup table.** *Goal:* find the 256 crystals of a
16 by 16 block in a flood with compressed edges and bent rows, order them, and build the lookup
table that names the crystal of every pixel. *Time:* 90 minutes. Files:
`exercises/ch26/e2_flood_map/`.

**Exercise 26.3 (H): Channel delays by least squares.** *Goal:* solve the delays of a four-ring
scanner from its coincident pairs by conjugate gradients without a matrix, refuse pairs that do not
connect every crystal, and set random coincidences aside. *Time:* 2 hours. Files:
`exercises/ch26/e3_time_offsets/`.

**Exercise 26.4 (M): A second energy line.** *Goal:* write the check that sees a wrong saturation
energy, which puts every photopeak at 511 keV and passes every criterion above, and find the
saturation energy from two lines. *Time:* 45 minutes. Files: `exercises/ch26/e4_second_line/`.

## MiniDAQ milestone: a calibrated detector {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ applies a per-crystal energy and timing calibration to every single without
breaking the time order. It refuses tables that are damaged, foreign or expired, names the table in
every run, and watches the photopeak of every block during a run. It comes with a calibration
procedure whose acceptance criteria refuse bad acquisitions, including the wrong source. **Start:** tag
`ch25`. **End:** tag `ch26`.
:::

1. Write the change request (CR-0012) and ADR 0021. Add SRS-CAL-001 to SRS-CAL-007 and SRS-SIM-022
   (SRS version 15), and the wrong-table hazard (H-11) with its four risk controls. Add the
   calibration table's format specification and tool TL-29, and update the architecture
   description (version 12).
2. Add `processing/calibration` (the table, its limits, its CRC, the photopeak monitor) and its
   tests.
3. Apply the table in the pipeline's decode stage, add the hold-back to the sort stage, and test
   that no single is made late.
4. Add `config/calibration_file`, configuration schema 1.4 and the service's checks (serial,
   expiry), the status field `calibration` (control API 2.4) and the table in the run record and
   the list-mode metadata.
5. Give `minidaq_sim` an uncalibrated detector and its truth file.
6. Add `tools/calib` with its tests, the measurement `measurements/ch26/calibration.py`, and
   Exercises 26.1 to 26.4.

**Definition of done.** `ci/run_all.sh` is green on all six presets, and static analysis reports
nothing. The trace matrix shows SRS-CAL-001 to SRS-CAL-007 verified. The measurement's table is
loaded by `minidaq_server`, its gains are within 0.3% rms and its delays within 25 ps rms of the
truth, and the point source is refused. Every starter of the chapter fails. Tag `ch26`.

## Summary {.unnumbered}

- Gain, saturation and delay differ per crystal. Calibrated, the summed photopeak moved from
  435 keV and 23.0% FWHM to 511 keV and 12.0%.
- The server refuses a table at configuration when out of limits, damaged, foreign or expired, and
  every run names its table.
- The sort stage holds back the spread of the offsets, so the time correction makes no single late.
- A fit's own quality cannot validate its input: the partners criterion catches the point source.
- Some wrong inputs pass everything; daily quality control and the photopeak monitor remain their
  controls.

## Further reading {.unnumbered}

- S. R. Cherry, J. A. Sorenson and M. E. Phelps, *Physics in Nuclear Medicine*, 4th edition,
  Elsevier Saunders, 2012: the chapters on scintillation detectors and PET instrumentation, for
  energy resolution, gain and timing.
- H. Guo, "A Simple Algorithm for Fitting a Gaussian Function", *IEEE Signal Processing Magazine*
  28(5), 2011: the weighted log-parabola fit of the photopeaks, and its iterative form for noisy
  data.
- J. R. Shewchuk, *An Introduction to the Conjugate Gradient Method Without the Agonizing Pain*,
  Carnegie Mellon University, 1994: the method that solves the delays, and why its speed depends on
  the condition number.
- M. Fiedler, "Algebraic connectivity of graphs", *Czechoslovak Mathematical Journal* 23(2), 1973:
  the eigenvalue of the Laplacian that says how nearly a graph falls apart, which is what the point
  source did.
