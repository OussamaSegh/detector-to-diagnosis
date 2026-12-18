# Detector calibration: energy, timing and the procedure behind them {#ch26}

::: box-why
Every number in a PET image starts as an energy code and a time stamp from one crystal, and no two
crystals report them alike. Gains differ by 10%, SiPMs saturate at high energies, and every timing
channel has its own delay. Uncalibrated, the energy window keeps a different share of each
crystal's events and the coincidence window misses true pairs, and nothing reports an error. This
chapter builds the calibration table and its checks in the server, the correction in the pipeline,
and the procedure that makes the table, with its acceptance criteria. It also shows a calibration
that passes every criterion and is still wrong.
:::

**A day in the life.** On Wednesday a physicist brings you two calibration tables of the same
scanner, made a week apart. The second was made after a detector block was replaced, and since then
the daily quality-control images have a faint ring. Each table has 18,432 rows. You diff them: the
replaced block's gains changed, as they should, but so did the delays of every crystal in the ring,
by up to 300 ps. The log shows why. The technician could not find the cylinder phantom and used a
point source at the center. The procedure checked only photopeak counts and the timing residual,
and the residual was even smaller than usual. By Friday the procedure refuses that source, the
server refuses a damaged, foreign or expired table, and every run record names its table.

**Before you start.** Chapter 8 (PET physics: photopeak, Compton scatter, time of flight), Chapter
10 (the coincidence sorter), Chapter 12 (the list-mode file and its run record), Chapter 15 (risk
management) and Chapter 22 (the SiPM bias and its temperature dependence). You need Python 3 with
numpy for the procedure and the exercises. Reading: about 3 hours. Exercises: 5 to 6 hours.
Milestone: 6 hours. If time is short, do Exercises 26.1 and 26.3.

## What an uncalibrated detector reports

### Three ways two crystals differ

The front-end board of Chapter 9 sends, for each single, a crystal number, an 11-bit energy code
and a time stamp in units of 5 ps. MiniDAQ took the energy as the code times 0.5 keV and the time
as sent. That is right only for an ideal detector. A real one differs from crystal to crystal in
three ways.

- **Gain.** The crystal's light per keV, the share that reaches the SiPM, the SiPM's photon
  detection efficiency and its overvoltage (Chapter 22) all vary. The code per keV varies by about
  10% between crystals of one scanner (assumption: confirm with team for your detectors).
- **Saturation.** A SiPM has a fixed number of cells, and a fired cell cannot fire again within the
  pulse. As more photons arrive, more hit cells that already fired, and the response bends. For N
  cells and n photons detected, about N (1 - exp(-n / N)) cells fire. In energy terms, S(E) = E_sat
  (1 - exp(-E / E_sat)), with E_sat measured once on the bench. With E_sat = 1500 keV, a 511 keV
  photon reads like a 433 keV one, 15% low.
- **Delay.** The time from interaction to time stamp differs per channel: the SiPM, the board
  trace, the ASIC's input stage and its time-to-digital converter. Hundreds of picoseconds between
  channels are normal before calibration. The specified coincidence time resolution is a few
  hundred picoseconds (Chapter 8).

The crystal number is a calibration too, made first. In many blocks one crystal's light spreads
over several SiPMs (Chapter 8), and the board computes a position from their signals. A flood (a
uniform irradiation of the block) histogrammed by position shows one blob per crystal, on an
irregular grid. A lookup table maps every position to its crystal. MiniDAQ's boards do this
themselves; Exercise 26.2 builds the table, and Figure [](#fig-ch26-flood) shows its solution.

```{.figure #fig-ch26-flood src="book/figures/plots/ch26/floodmap.py" inputs="exercises/ch26/e2_flood_map" caption="The flood map of a 16 by 16 block, drawn with the exercise's solution on a synthetic flood (seed 26). The light sharing compresses the edge crystals and bends the rows; the peaks still come in order, and the lookup table assigns every pixel to its nearest peak." alt="Three square images of the same flood on a dark background, a grid of 16 by 16 bright blobs, closer together near the edges and with rows that sag slightly. Middle: a dot on each blob and white lines joining the dots row by row, each line following its slightly curved row. Right: thin white boundaries between the blobs, the lookup table's regions, one cell around each blob, narrower near the edges." width="100%"}
```

`minidaq_sim` simulates all three since this chapter. With `--gain-spread 0.1 --saturation 1500
--time-skew 500` every crystal gets its own gain (10% rms, kept within 0.6 to 1.6), the SiPM
saturates at an E_sat of 1500 keV, and every channel gets its own delay (500 ps rms, kept within 4
ns). `--crystal-truth FILE.csv` writes what a calibration should find: each crystal's gain and
delay, and the saturation energy.

Figure [](#fig-ch26-saturation) draws the curve; the next section returns to its inverse.

```{.figure #fig-ch26-saturation src="book/figures/plots/ch26/saturation.py" caption="The SiPM's saturation with E_sat = 1500 keV (left), and how far a quadratic fitted to its inverse is from the exact inverse (right). Fitted on 200 to 700 keV it stays within 0.44% there; fitted down to 100 keV it is 1.5% off at the low end." alt="Left: response against deposited energy, a straight dashed line for a linear detector and a curve bending below it, with 511 keV reading as 433, 15% low. Right: the error of the quadratic in percent against energy, a solid curve for a fit on 200 to 700 keV within about plus or minus 0.4%, and a dashed curve for a fit on 100 to 700 keV reaching 1.5% at 100 keV; the energy window is shaded." width="100%"}
```

### What it does to the data

On the simulated detector, the summed spectrum has its photopeak at 435 keV instead of 511, and is
23.0% FWHM wide instead of 12.0% (`measurements/ch26/calibration.txt`). MiniDAQ's energy window of
435 to 585 keV (Chapter 10) then cuts through most crystals' photopeaks. A high-gain crystal keeps
all of its photopeak, a low-gain one keeps half. The image gets the pattern of the gains, which a
normalization (Chapter 27) can partly correct. The scatter fraction becomes position-dependent,
which it cannot.

Figure [](#fig-ch26-spectra) shows the effect crystal by crystal and summed.

```{.figure #fig-ch26-spectra src="book/figures/plots/ch26/spectra.py" caption="Energy spectra from the simulator's model, drawn with a fixed seed. Each crystal's photopeak sits where its gain puts it, and the energy window keeps a different share of each; the summed spectrum is wide and low until the calibration puts every photopeak at 511 keV." alt="Left: four crystals' spectra as reported, with gains 0.85, 0.95, 1.08 and 1.20, photopeaks between about 370 and 520 keV, against the shaded window from 435 to 585 keV. Right: the summed spectrum of 2,000 crystals, uncalibrated with a broad peak at 435 keV and 23% FWHM, and calibrated with a narrow peak at 511 keV and 12% FWHM." width="100%"}
```

The delays do the same to time. Two crystals whose delays differ by 1 ns see their true
coincidences 1 ns off center, and a narrow window loses some of them. The time of flight (Chapter
8) is wrong by 15 cm for every nanosecond. The data stream has a problem too, handled below: a time
correction reorders the singles.

## The calibration table

### The model

MiniDAQ's table holds four numbers per crystal:

```{.cpp include="minidaq/include/minidaq/processing/calibration.hpp" snippet="crystal"}
```

The energy is a quadratic in the board's code c, E = a + b c + q c^2; the time is the reported time
minus the offset. The identity table (a = 0, b = 0.5 keV, q = 0, offset 0) changes nothing; a server
without a calibration uses it. The table also records its scanner, id and version, when it was made
and until when it is valid, the detector temperature, and the procedure that made it.

Why a quadratic and not a lookup table of 2,048 energies per crystal? The lookup table is exact but
150 MB. Three coefficients per crystal fit in 300 kB, are easy to check, and make a wrong curve
visible. The price is accuracy: the exact inverse of the saturation, E = -E_sat ln(1 - S / E_sat),
is not a quadratic. Fitted over 200 to 700 keV (the window and the scatter just below it), the
quadratic is within 0.44% for every simulated crystal. Fitted down to 100 keV it would be 1.5% off
somewhere. A model has a range of validity, and the range belongs in the documentation (ADR 0021).

Applying the table to a single is three multiplications, two additions and a subtraction:

```{.cpp include="minidaq/include/minidaq/processing/calibration.hpp" snippet="apply"}
```

### The limits of a working detector

A table is a file, and its reader must refuse a wrong one. `CalibrationTable::make` checks every
entry against limits no working detector exceeds, and refuses the whole table if one fails:

```{.cpp include="minidaq/src/processing/calibration.cpp" snippet="check"}
```

The limits are deliberately loose. They are not the procedure's tighter acceptance criteria; they
bound what the server will ever apply, whoever made the table. One limit was wrong at first, and the
end-to-end measurement found it. The curvature was bounded at 40% of the linear term at the top
code, both ways. But a saturating SiPM bends the curve up: for gain 0.6 and E_sat 1500 keV, the
quadratic term at code 2,047 is 1.15 times the linear one. The server refused the procedure's first
table for all 18,432 crystals. The limit is now 0.4 down and 1.5 up. The procedure checks the
server's limits before it writes, and a test on each side checks that both agree.

### The file and its integrity

The table is a JSON document of about 1 MB, specified in `docs/formats/calibration.md`: the
identification, the number of crystals, three arrays of energy coefficients, one array of offsets,
and a CRC-32. The reader is strict, as Chapter 17 asks of every input:

- every key is required, and an unknown key is an error;
- every number must fit its type: a coefficient beyond a float's range or an offset beyond 32 bits
  is refused, not rounded;
- the first five bad values of each array are named with their index.

Figure [](#fig-ch26-table) puts the parts of the file together.

```{.figure #fig-ch26-table src="book/figures/tikz/ch26/table.tex" caption="The calibration table: a header that says what the table is for and until when, four numbers per crystal (the entries shown are examples), and what makes the server refuse the whole table." alt="Left, the header with id CAL-0002 version 2, scanner MDQ-REF-0001, made 2026-11-03 and valid until 2027-02-01, procedure CP-026, 25 degrees, and the CRC-32; below it a table with columns crystal, a, b, q and offset in ps for crystals 0, 1 and 18431, and the two formulas. Right, five reasons the server refuses a table: a CRC that does not match, another scanner, expired, an entry outside the limits, a missing or unknown key." width="85%"}
```

The CRC covers the coefficients as the reader converted them: 16 bytes per crystal, three floats
and an integer, little-endian:

```{.cpp include="minidaq/include/minidaq/processing/calibration.hpp" snippet="canonical"}
```

Computing it after the conversion matters. Two readers that round a decimal to a float differently
get different coefficients from one file, and a CRC over the text would not notice. The procedure
also writes each coefficient as the decimal that is exactly its float value, so every reader
converts it exactly. A CRC is not a signature: it detects damage and hand edits, but anyone who can
write the file can write a matching CRC. Authenticity rests on the permissions of the configuration
directory. ADR 0021 records why neither a signature (a signing key at every site) nor SHA-256 (the
configuration layer does not use OpenSSL, Chapter 14) was chosen. Release 1.3.0 added the signature
as an option: `tools/calib --sign` signs the table, and a server started with `--calibration-keys`
checks it before parsing. The server hands the check to the service as a function, so the
configuration layer still knows nothing of OpenSSL (Chapter 25, ADR 0034).

### Which table, for which scanner, until when

The acquisition configuration names the table and the scanner it must belong to (schema 1.4):

```json
"calibration": { "file": "calibration/CAL-0002.json",
                 "scanner_serial": "MDQ-REF-0001", "drift_tolerance_percent": 2.0 }
```

The path is relative to the server's data root, `/var/lib/minidaq` under the shipped unit; since
release 3.0.0 a client may name no file outside it (CR-0048, Chapter 17). The location does not make
a table trustworthy, since the server's own user can write there. The checks below do, and the
signature with `--calibration-keys`.

The service checks the table when the acquisition is configured, not when a run starts. The operator
learns about a bad table before the patient is on the bed:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="configure-calibration"}
```

A table copied from another scanner is the most likely wrong table. Two scanners of one model have
similar files, and a service engineer with a USB stick has both. The serial check makes that a
configuration error. The expiry does the same for a calibration nobody renewed, on the day it
expires. The measurement configured `minidaq_server` with the procedure's table, once with the right
serial and once with another:

```{.text include="measurements/ch26/calibration.txt" from="## 4." to="## 5."}
```

The status (control API 2.4), the run record and every list-mode file's metadata name the table in
use (SRS-CAL-005). That is the traceability of the day in the life: the runs a bad table touched are
a search over the run records.

## Applying the table in the pipeline

### The decode stage

The correction belongs where singles are decoded, before anything uses their energy or time.
MiniDAQ's decode stage applies the table to each batch right after decoding it, unless the table is
the identity:

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="decode"}
```

Its cost was not measurable: the pipeline benchmark of Chapter 5 (BM_Pipeline/4096/64) ran at about
30 M singles/s with and without a table. A few multiplications per single are nothing next to the
memory traffic between stages.

### A time correction reorders the singles

The sort stage orders each batch by time, and the sorter relies on order across batches too
(Chapter 10). The board delivers singles in time-stamp order, but the correction breaks it. A single
reported at 1,000 ps by a crystal with an offset of -300 ps becomes 1,300 ps. A single reported at
1,100 ps with an offset of +400 ps becomes 700 ps. The second arrives later and belongs earlier. If
the first already left in an earlier batch, the second is late: the sorter counts it and loses its
coincidences.

The bound is the spread of the offsets: a single can come out at most (largest offset minus smallest
offset) earlier than one already seen. The sort stage holds back the singles within that spread of
the newest one, and sends them with the next batch:

Figure [](#fig-ch26-reorder) shows the two singles of the example and the hold-back.

```{.figure #fig-ch26-reorder src="book/figures/tikz/ch26/reorder.tex" caption="A time correction reorders the singles. A arrives first and is corrected to later; B arrives later and is corrected to earlier. The sort stage holds back every single within the offsets' spread of the newest corrected time." alt="Two time axes from 600 to 1400 ps. On the reported axis, A at 1000 ps with offset minus 300 and B at 1100 ps with offset plus 400. Arrows take A to 1300 and B to 700 on the corrected axis. Below, a bar shows the singles older than the newest corrected time minus the spread of the offsets as free to go, and those within the spread as held for the next batch." width="90%"}
```

```{.cpp include="minidaq/src/pipeline/acquisition_pipeline.cpp" snippet="sort-hold"}
```

The comment at the top is the proof; read it twice. Every single already seen has a corrected time
of at most the newest reported time minus the smallest offset. Every later one has at least the
newest reported time minus the largest offset. So a held single older than the newest corrected time
minus the spread can no longer be preceded, and may go. The pipeline test
`CalibratesEverySingleAndTheCorrectionMakesNoneLate` runs a table whose offsets span 600 ps: without
the hold-back, 47 singles came out late; with it, none. The simulated detector's spread is 4,077 ps,
the `time_spread_ps` in the status. Without a table the hold-back is zero.

## Making the table: the procedure

### The calibration acquisition

The procedure, `tools/calib`, is a Python package with numpy and nothing else (TL-29). It takes the
singles of one calibration acquisition, in the readout's word format:

```text
python3 -m tools.calib SINGLES.words --out CAL-0002.json --report report.json \
    --id CAL-0002 --version 2 --serial MDQ-REF-0001 --e-sat 1500
```

and writes the table, or refuses and says why. The source is a uniform cylinder of activity centered
in the ring, with nothing around it to scatter in. The simulation used `minidaq_sim --source
cylinder --phantom 0` at 20 MBq for 3 s: 29 million singles, at least 809 in each crystal's
photopeak. A real scanner uses a few MBq for minutes; what matters is the singles per crystal.

Why a cylinder? The energy calibration needs any 511 keV source that reaches every crystal; the
timing calibration needs more, as the section on delays shows. The procedure has four steps: each
crystal's photopeak, its energy curve, the delays, and the acceptance criteria.

Figure [](#fig-ch26-procedure) is the order of the steps.

```{.figure #fig-ch26-procedure src="book/figures/tikz/ch26/procedure.tex" caption="The calibration procedure. The energy comes first, because the pairs for the delays are chosen in the calibrated window; the acceptance criteria decide whether a table is written at all." alt="Flow: acquisition of a centerd cylinder at 20 MBq for 3 s, photopeak per crystal, energy curve, isolated pairs in the calibrated window, delays by least squares with outliers trimmed, acceptance criteria per crystal. If all pass, a table with id, version and CRC is written; if one fails, no table, and a report names each crystal. A note lists the criteria: counts, fit, curve error, gain limits, pairs and at least 40 partners." width="65%"}
```

### Photopeaks

Each crystal's spectrum is a histogram of its codes, 4 codes per bin. Its photopeak is a Gaussian on
a background: the Compton continuum and scatter below, pile-up above. The procedure fits all 18,432
crystals at once, with array operations:

```{.python include="tools/calib/energy.py" snippet="peak"}
```

Three choices in it were each wrong once, in Exercise 26.1 or in the first version of this code.

- **The background bands.** The background is a straight line through two bands on either side of
  the peak. Bands at 2 to 2.5 sigma still hold the peak's tails (13% of its height at 2 sigma) and
  made sigma 11.5% too small. At 3 to 3.5 sigma the Gaussian is down to 1%.
- **Guo's weights.** A Gaussian is a parabola in the logarithm, so a linear least-squares fit to the
  log of the counts gives center and width with no starting values or iteration. Unweighted, the
  noisy logs of the small tail counts weigh as much as the peak. Guo's weights, the counts squared,
  fix that.
- **Half a bin.** Bin k holds codes 4k to 4k + 3, so its center is code 4k + 1.5. Forgetting it is a
  bias of 0.15% in every gain, the size of the whole calibration's error.

The gain follows from the photopeak's code. A linear detector of gain 1 gives code S(511) / 0.5 keV
for 511 keV; the crystal's gain is its photopeak's code divided by that.

### The energy curve

With gain g, a crystal's code for energy E is c = g S(E) / 0.5 keV, and the server needs the
inverse. The procedure fits the quadratic to the exact inverse over 200 to 700 keV, batched over all
crystals:

```{.python include="tools/calib/energy.py" snippet="curve"}
```

`worst` is the largest distance from the exact inverse in the range. An acceptance criterion bounds
it at 1%; on the simulated detector it was at most 0.44%. The fit assumes E_sat is right, given on
the command line from a bench measurement. A wrong E_sat gives a curve that fits the wrong inverse
perfectly, and no criterion can see it (see "What the criteria cannot see").

### Delays by least squares

A pair from one annihilation, seen by crystals i and j, has t_i - t_j = (d_i - d_j) + (the
difference of the two flight times) + noise. For a centered uniform cylinder, the activity along
each line is symmetric about its midpoint, so the flight-time difference averages zero. The delays
are then the least-squares solution of t_i - t_j = d_i - d_j over all pairs, up to a constant no
coincidence can see.

The pairs come from the calibrated singles: two singles in the energy window closer than 4 ns, with
no third one within 4 ns of either:

```{.python include="tools/calib/timing.py" snippet="pairs"}
```

The problem has 18,432 unknowns and millions of equations. Its normal equations are L d = r, where L
is the Laplacian of the graph whose nodes are the crystals and whose edges are the pairs. L_ii is the
number of pairs crystal i is in; L_ij is minus the number of pairs of i with j. L is sparse,
symmetric and positive semi-definite, which is what conjugate gradients solve. The product L x needs
no matrix, only two `bincount`s over the pairs:

```{.python include="tools/calib/timing.py" snippet="solve"}
```

On 2.7 million pairs the solver took 54 iterations and a few seconds. Some pairs are random
coincidences, whose time difference is anything within the window; they pull every delay toward
zero. The procedure solves, sets aside pairs beyond four robust standard deviations, and solves
again until the set stops changing:

```{.python include="tools/calib/timing.py" snippet="trim"}
```

It set aside 177,407 of the 2,730,558 pairs, 6.5%. The rest have a residual of 326 ps rms. That is
the coincidence time resolution (300 ps FWHM, 127 ps rms, in the simulation) plus the cylinder's
spread of flight times: an annihilation 80 mm from a line's midpoint arrives 530 ps earlier at one
end.

### Results against the truth

The simulator's truth file allows the one comparison a real calibration never gets:

| Quantity | Result |
|---|---|
| Gain error | mean +0.026%, rms 0.18%, worst 0.74% |
| Each crystal's true photopeak through its curve | mean 511.2 keV, rms 1.1 keV, worst 4.3 keV from 511 |
| Delay error (common constant removed) | rms 20.9 ps, worst 90 ps, for delays of 496 ps rms |
| Delay error in the two rings at each end | rms 22.8 ps, mean +9.8 ps |
| Summed photopeak | 435 keV and 23.0% FWHM before, 511 keV and 12.0% after |
| Time | 95 s to simulate, 29 s to calibrate |

: The calibration of the simulated detector (measurements/ch26/calibration.txt, section 1). Gains of 10% rms, E_sat 1500 keV, delays of 500 ps rms, a cylinder at 20 MBq for 3 s.

The end rings are slightly worse and biased. The cylinder is 100 mm long in a ring 118 mm long, so
the oblique lines to the end rings see its end asymmetrically. The bias of 10 ps is small next to the
coincidence time resolution; a longer cylinder would remove it.

## Acceptance criteria

### What the procedure checks

A procedure that always writes a table makes product data without a check. MiniDAQ's writes a table
only when every crystal passes every criterion:

```{.python include="tools/calib/__main__.py" snippet="criteria"}
```

Each criterion bounds what one step can get wrong:

- the counts bound the photopeak's statistical error;
- the width and gain bounds catch a fit that found something other than the photopeak;
- the curve error bounds the model;
- the pairs bound each delay's statistical error;
- the residual bounds what the delays did not explain.

The values are this book's (assumption: confirm with team, against your scanner's specification).
Then come the server's own limits, so the procedure never writes a table the server would refuse:

```{.python include="tools/calib/table.py" snippet="limits"}
```

When a criterion fails, the procedure names every failing crystal and why, writes no table, and
exits with status 1. A 0.5 s acquisition, a sixth of the needed singles, gave:

```{.text include="measurements/ch26/calibration.txt" from="## 3." to="## 4."}
```

### The calibration that passed and was wrong

The day in the life's procedure had the criteria above except the one on partners. The measurement
repeated that day: the same detector, a point source at the center, the same 3 s.

```{.text include="measurements/ch26/calibration.txt" from="## 2." to="## 3."}
```

Without the partners criterion, every crystal passed. The timing residual was 129 ps, much smaller
than the cylinder's 326 ps, because a central point gives every pair the same flight time. Yet the
delays were 130 ps rms wrong. The reason is the graph. A central point source pairs each crystal only
with the few crystals opposite it. The graph falls into small groups, joined only by the few pairs
that non-collinearity and depth of interaction add. Delays within a group are well determined;
between groups they are not. The solver needed 740 iterations instead of 54, the sign of a nearly
disconnected graph. The residual cannot see the error, because a constant per group explains the
data equally well. The cylinder pairs each crystal with a fan across the ring, so no groups form.

Figure [](#fig-ch26-graph) draws the two graphs.

```{.figure #fig-ch26-graph src="book/figures/tikz/ch26/graph.tex" caption="The graph of pairs for three crystals of a 24-crystal ring. A centerd cylinder gives each crystal a fan of partners across the ring, which ties every delay to every other; a point source at the center gives each crystal only the crystals opposite, and the graph falls into groups." alt="Two rings of 24 crystals. Left, uniform cylinder: three crystals each joined by lines to nine crystals across the ring, forming a dense web. Right, point source: the same three crystals each joined only to the three crystals directly opposite. Notes give the measured numbers: least partners 178 and delays right to 21 ps for the cylinder; at most 13 partners, 740 iterations and delays 130 ps wrong for the point source." width="70%"}
```

The criterion that catches it counts each crystal's distinct partners: at least 40. The cylinder gave
at least 178, the point source at most 13. It is a criterion on the input, not the result. The
general lesson: a fit's quality measures say how well the model explains the data, not whether the
data could determine the model. Exercise 26.3 has you write the connectivity check.

### What the criteria cannot see

Some inputs make a table that passes everything and is wrong:

- **E_sat.** A wrong saturation energy puts each photopeak at 511 keV and every other energy off.
  The scatter below the photopeak, and so Chapter 27's scatter correction, comes out wrong. A second
  line at another energy sees it: Exercise 26.4 uses the 307 keV line of the crystals' own lutetium.
- **The source's position.** A cylinder 20 mm off center gives lines near the offset a mean
  flight-time difference of up to 133 ps. The solution absorbs it into the delays as a pattern
  around the ring (Exercise 26.3), and the residual is no larger.
- **A detector that changed during the acquisition**, warming up for example, gives tables that fit
  its average.

So the hazard of a wrong calibration (H-11) keeps a residual risk, and daily quality control with a
phantom is its control (assumption: confirm with team). It is also why the procedure belongs under
change control like the software. The source, its holder and its position are part of the
procedure, and the table's `procedure` field names a versioned procedure document.

## Watching the calibration during a run

A table is right when made and drifts afterwards: a block's temperature changes (Chapter 22
compensates the bias, not perfectly), a board is replaced, a SiPM ages. So the server checks the
table against the data, every run. The decode stage counts each calibrated single between 430 and
590 keV per block:

```{.cpp include="minidaq/include/minidaq/processing/calibration.hpp" snippet="monitor"}
```

and the status reports each block's count and mean energy. Once a block has 1,000 singles, it is
flagged if its mean is further from 511 keV than the tolerance:

```{.cpp include="minidaq/src/control/acquisition_service.cpp" snippet="calibration-status"}
```

The window mean is not the photopeak's center: scatter under the photopeak pulls it down. With a 90
mm water phantom around the cylinder (a patient's worth of scatter) the mean was 506.5 keV, 0.9%
below 511 (section 5 of the measurement). A 2% tolerance leaves about 1% for real drift. A flagged
block is a reason to look, not a fault: the run goes on, and the operator and physicist decide
(assumption: confirm with team how a drift alarm is handled). A drift flagged in daily quality
control, with a known phantom, is a reason to recalibrate.

::: box-regulated
- **The procedure is a tool that makes part of the product.** IEC 62304 expects you to plan the
  tools that the development uses; ISO 13485 asks you to validate software used in production and
  service when its output is not fully verified afterwards. A calibration table is product data
  that nobody checks crystal by crystal, so the procedure is qualified as a tool of class T3
  (TL-29): its tests on a synthetic detector, the measurement against the simulator's truth, and the
  server's own checks are its evidence (`docs/regulatory/verification/tools.md`).
- **A wrong calibration is a hazard.** H-11 refines the preliminary hazard of data recorded with
  wrong settings; its controls are the server's refusal of a damaged, foreign or expired table
  (RC-35), the procedure's acceptance criteria (RC-36), the photopeak monitor (RC-37), and the run's
  record of its table (RC-38), which makes a bad table's consequences traceable.
- **The table is a configuration item.** Its id, version, scanner serial and CRC identify it as a
  SOUP item's version identifies the SOUP. A site's tables are records of the device's servicing;
  who may make them, with which procedure version and which source, belongs in the service
  documentation (assumption: confirm with team).
- **The acceptance criteria are requirements.** SRS-CAL-007 states them, and tests show that the
  procedure refuses each kind of bad input. Changing a criterion is a change to a requirement, with
  a change request.
:::

::: box-mistakes
- **Trusting a fit's own quality measure to validate its input.** The point source's residual was
  better than the cylinder's. Check that the data can determine the answer: counts, partners,
  connectivity.
- **A curve model without a range.** A quadratic is good over the range it was fitted on; say which
  range, and check it there.
- **Correcting times without thinking about order.** Any per-channel time correction in a streaming
  pipeline can reorder its output. Bound the reordering and hold back by the bound.
- **A CRC over the text.** Two readers that round differently get different coefficients from one
  file. Seal the values as the reader converts them.
- **Checking the table only in the tool.** The server must check what it applies, with limits of
  its own; and the tool must check the server's limits, or the first real table is refused in the
  field.
- **Calibrating with the wrong source.** Write the source, its holder and its position into the
  procedure, and add a criterion that notices when it was not followed.
- **A run that does not say which table it used.** Then a table found wrong cannot be traced to the
  scans it affected.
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
gain. *Time:* 75 minutes. The starter, the acceptance tests and the hints are in
`exercises/ch26/e1_photopeak/`.

**Exercise 26.2 (M): A flood map and its crystal lookup table.** *Goal:* find the 256 crystals of a
16 by 16 block in a flood with compressed edges and bent rows, order them, and build the lookup
table that names the crystal of every pixel. *Time:* 90 minutes. The starter, the acceptance tests
and the hints are in `exercises/ch26/e2_flood_map/`.

**Exercise 26.3 (H): Channel delays by least squares.** *Goal:* solve the delays of a four-ring
scanner from its coincident pairs by conjugate gradients without a matrix, refuse pairs that do not
connect every crystal, and set random coincidences aside. *Time:* 2 hours. The starter, the
acceptance tests and the hints are in `exercises/ch26/e3_time_offsets/`.

**Exercise 26.4 (M): A second energy line.** *Goal:* write the check that sees a wrong saturation
energy, which puts every photopeak at 511 keV and passes every criterion above, and find the
saturation energy from two lines. *Time:* 45 minutes. The starter, the acceptance tests and the
hints are in `exercises/ch26/e4_second_line/`.

## MiniDAQ milestone: a calibrated detector {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ applies a per-crystal energy and timing calibration to every single without
breaking the time order, refuses tables that are damaged, foreign or expired, names the table in
every run, watches the photopeak of every block during a run, and comes with a calibration procedure
whose acceptance criteria refuse bad acquisitions, including the wrong source. **Start:** tag
`ch25`. **End:** tag `ch26`.
:::

1. Write change request CR-0012 and ADR 0021; add SRS-CAL-001 to SRS-CAL-007 and SRS-SIM-022 (SRS
   version 15), hazard H-11 with RC-35 to RC-38, the calibration table's format specification, and
   tool TL-29; update the architecture description (version 12).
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

**Definition of done.** `ci/run_all.sh` is green on all six presets and static analysis reports
nothing; the trace matrix shows SRS-CAL-001 to SRS-CAL-007 verified; the measurement's table is
loaded by `minidaq_server`, its gains are within 0.3% rms and its delays within 25 ps rms of the
truth, and the point source is refused; every starter of the chapter fails. Tag `ch26`.

## Summary {.unnumbered}

- An uncalibrated crystal's energy depends on its gain and its SiPM's saturation, and its time on
  its channel's delay. Simulated (10% gains, E_sat 1500 keV, 500 ps delays), the summed photopeak
  sat at 435 keV, 23.0% FWHM; calibrated, 511 keV and 12.0%.
- The table holds a quadratic energy curve and a delay per crystal, plus a scanner serial, id,
  version, creation and expiry time and procedure, sealed by a CRC-32 over the converted
  coefficients. At configuration the server refuses a table outside a working detector's limits,
  damaged, foreign or expired.
- The decode stage applies the table at no measurable cost. The sort stage holds back the spread of
  the offsets, so no single is made late (47 late without it in the test, none with it).
- `tools/calib` fits each photopeak (Guo's weighted log-parabola on a linear background), fits the
  curve over 200 to 700 keV, and solves the delays by conjugate gradients on the pair graph's
  Laplacian, with outliers set aside. Simulated: gains 0.18% rms, delays 20.9 ps rms from the
  truth, in 29 s.
- The acceptance criteria refuse too few counts, bad fits, implausible gains, a poor curve, too few
  pairs, too few distinct partners, a large residual and anything the server would refuse. The
  partners criterion catches a point source, whose delays were 130 ps rms wrong with a better
  residual than the cylinder's.
- Some wrong inputs pass every criterion (E_sat, the source's position); daily quality control
  stays their control. The photopeak monitor watches each block every run; scatter puts its
  baseline about 1% below 511 keV.
- The procedure is a T3 tool, a wrong calibration is hazard H-11 with four controls, and every run
  names its table.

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
