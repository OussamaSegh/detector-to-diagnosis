# List-mode data, sinograms and data management {#ch12}

::: box-why
Everything the DAQ does ends in a file. Reconstruction reads it to make images, calibration to
tune the detector, and the analysis framework, years later, to answer questions nobody asked at
scan time. A coincidence that is lost, silently corrupted or stored without its settings cannot
be recovered by any later step. So the file format and its writer are part of the measurement,
not plumbing. This chapter designs MiniDAQ's list-mode format, histograms it into sinograms,
compares it with HDF5, Interfile and reconstruction formats, makes the writer fast and
crash-safe, and stops at the boundary with patient data and DICOM.
:::

**A day in the life.** On Monday the acquisition PC has rebooted: during the weekend's
twelve-hour decay test, the power failed and the UPS did not hold. The physicist asks two
questions. Is anything left of the run? And can its first hour be split into one-minute frames?
Thirty-one segments end in `.mdql`, one in `.mdql.part`, and there is no run record. The
recovery tool finds every complete segment intact, cuts the partial one after its last good
block, closes and renames it, and reports a crash. The frames are easy: list mode stores each
coincidence with its time, so any minute can be binned into its own sinogram. A run stored as
one sinogram could not be split at all.

**Before you start.** Chapter 3 (the pipeline and its writer stage), Chapter 8 (lines of response,
trues and randoms), Chapter 10 (the sorter and its delayed window) and Chapter 11 (the throughput
budget). Exercise 12.2 and the figures use Python with matplotlib. Reading: about 3 hours.
Exercises: 15 hours. Milestone: 5 hours.

## Designing a list-mode record

### What a record must hold

A *list-mode* file stores every coincidence as detected, in time order. It is the opposite of a
histogram, which stores only how many events fell into each bin. A record must hold what any
later step might need about one event, and nothing it can recompute. For a coincidence:

- **When.** The time of the earlier single, so that frames, gates and decay correction can be
  applied later.
- **Where.** The two crystals, which fix the line of response (LOR).
- **The time difference.** The photons' arrival times differ by the time of flight, which
  localizes the annihilation along the LOR (Chapter 8).
- **The energies.** Scatter estimation and a later change of energy window need them, and
  calibration (Chapter 26) is built on them.
- **The kind.** Prompt or delayed (Chapter 10). Delayeds estimate the randoms and must never be
  counted as prompts.

A list-mode file also needs records that are not coincidences: *tags*. A physiological gate (an
ECG R wave, a respiratory phase) and a periodic time mark from the acquisition clock are events
in time. The simplest place for them is the same time-ordered stream, so a reader meets them
where they happened.

A record does not need anything the acquisition's configuration already says. The coincidence
window, energy window, delay and geometry are the same for every event of a run. They belong in
a header, written once.

### Bit widths

Each field gets the smallest width that cannot overflow in any acquisition the format must hold.
MiniDAQ's record, MDQ-L1, is 16 bytes:

| Bytes | Field | Width | Range and resolution |
|---|---|---|---|
| 0–3 | time offset | u32 ps | 4.29 ms after the block's base time |
| 4–5 | crystal a | 15 bits + delayed flag | 32,767 crystals |
| 6–7 | crystal b | u16 | 32,767 crystals |
| 8–11 | dt | i32 ps | ±2.1 ms |
| 12–13 | energy a | u16, 1/32 keV | 0 to 2047.97 keV |
| 14–15 | energy b | u16, 1/32 keV | 0 to 2047.97 keV |

Every width is a decision with an argument:

- **Time.** An absolute time in picoseconds needs 64 bits: 2^32^ ps is only 4.29 ms, and a run
  lasts hours. 64 bits in every record would add 4 bytes per event, a quarter of the record. So
  the time is split: each block of records carries a 64-bit base time, and each record a 32-bit
  offset from it. A block closes when the next offset would not fit, so the price is one block
  header every 4.29 ms at low rates.
- **Crystals.** MiniDAQ's scanner has 384 × 48 = 18,432 crystals (Chapter 8). Fifteen bits hold
  32,767, so the sixteenth bit of the first crystal field is free for the delayed flag, and
  0x7FFF marks a tag. A scanner with more than 32,767 crystals needs a new major version.
- **Time difference.** A signed 32-bit difference covers ±2.1 ms. Sixteen bits (±32.8 ns) would
  hold a prompt pair's difference of a few nanoseconds, but not a delayed pair's, which includes
  the 100 ns delay.
- **Energy.** A unit of 1/32 keV is far finer than the detector's energy resolution, 12% FWHM at
  511 keV in MiniDAQ's simulator (Chapter 8), so quantization costs nothing measurable. Sixteen
  bits reach 2047.97 keV. The writer clamps anything outside and counts each clamp.

Sixteen bytes is also a power of two, so a record's offset is a shift, and a block of 4,096
records is exactly 64 KiB of payload. Figure [](#fig-ch12-record) shows the record and its
block.

```{.figure #fig-ch12-record src="book/figures/tikz/ch12/record.tex" caption="The 16-byte MDQ-L1 record, byte by byte, and the block that holds up to 4,096 of them behind a 32-byte header." alt="A row of 16 byte cells grouped into fields: bytes 0 to 3 the time offset in picoseconds after the block's base time, 4 and 5 crystal a with 15 bits and a delayed flag, 6 and 7 crystal b, 8 to 11 the signed time difference, 12 and 13 energy a and 14 and 15 energy b in units of 1/32 keV. A note says the top bit of crystal a marks a delayed coincidence and 0x7FFF a tag. Below, a block: a 32-byte header with base time, count and CRCs, followed by up to 4,096 records, 64 KiB, closed early when the next offset would pass 4.29 ms." width="100%"}
```

### Blocks, headers and versions

A file is a header followed by blocks:

```
file header | block 0 | block 1 | ... | closing block
```

The **file header** starts with an 8-byte magic, `MDQL\r\n\x1a\n`. Like PNG's signature it
contains a carriage return, a line feed and the DOS end-of-file character, so a transfer that
translates line endings or stops at end-of-text damages it visibly. Then come the major and
minor version, the header size, the JSON metadata size, the record size (16), reserved fields,
the metadata itself, and a CRC-32 over everything before it.

Each **block** has a 32-byte header: the magic `MDQB`, a sequence number starting at 0 in every
file, the record count, flags, the 64-bit base time, a CRC-32 of the records and a CRC-32 of the
block header itself. A file ends with an empty *closing block*, whose flags say whether the run
ends here or continues in the next file. So a reader can tell a complete file from a truncated
one without trusting its name. Figure [](#fig-ch12-file) shows the layout.

```{.figure #fig-ch12-file src="book/figures/tikz/ch12/file.tex" caption="An MDQ-L1 file: a header, numbered blocks, and an empty closing block whose presence says the file is complete." alt="A row of boxes: the file header with magic, version, JSON metadata and CRC; block 0; block 1; dots; block n; and a closing block, empty, with flags. A zoom under block 1 shows its 32-byte header: the magic MDQB, the sequence number, the record count, flags, the base time and the CRCs. Notes say the reader checks the version before the sizes, and that a closing block means the file is complete rather than truncated." width="100%"}
```

The constants are in one place in the code. The listing is today's code, which writes MDQ-L2
(`version_major` 2 and `record_bytes` 20, introduced below) and still reads MDQ-L1 (`l1_major` 1
and `l1_record_bytes` 16). This chapter's format is L1.

```{.cpp include="minidaq/include/minidaq/format/list_mode.hpp" snippet="constants"}
```

A **version** is a promise about which readers can read a file. MDQ-L1 has two numbers. A change
an old reader can safely ignore, such as a new metadata member or a new tag kind, raises the
minor version: every 1.x reader reads every 1.y file. Any other change raises the major version,
and a reader must refuse an unknown major version. Release 3.0 made such a change. With several
readout PCs, each record names the node of each of its singles, the record grows to 20 bytes,
and the format becomes MDQ-L2, major version 2 (Chapter 41). MiniDAQ 2.x's reader, which knows
only major version 1, refuses those files by their version, as it must. Today's reader reads
both, taking the record size from the major version. This chapter teaches MDQ-L1 as designed;
every later release still reads its files. The order in which a reader checks the header follows
from that promise:

```{.cpp include="minidaq/src/format/list_mode.cpp" snippet="parse_header"}
```

The version comes before the sizes, because a later major version may put them elsewhere. The
CRC comes before the remaining fields, so a damaged header is reported as damaged, not as a
strange value. And no step reads past the end of the data, which the fuzz target `fuzz_listmode`
checks on arbitrary input.

The complete specification, with the rules for writers and readers, is `docs/formats/mdq-l1.md`,
written so that a reader can be built from it alone. Two independent implementations prove it: a
Python reader in `measurements/ch12/crash.py`, and a Python writer that produced the test file
`fuzz/corpus/listmode/three_blocks.mdql`, which the C++ reader must read (SRS-LMF-008).

### Tags: gates and time marks

A tag is a record whose first crystal is 0x7FFF. Its second crystal field holds the tag's kind,
and its time difference field a value. Kind 1 is a physiological *gate* (the value is the gate
channel); kind 2 is a *time mark* from the acquisition clock (the value is its index). Kinds up
to 1023 are reserved for this specification; kinds from 1024 are free for site-specific use. A
reader skips unknown kinds, which is what lets a minor version add them.

Gating is why tags live in the record stream and not in a separate file. To reconstruct the
end-diastolic phase of a cardiac scan, the histogrammer needs each coincidence's time since the
last R wave. Walking one time-ordered stream gives that directly. Two files would have to be
merged first, and every reader would have to merge them the same way.

### Writing a block

The writer fills a block in a buffer the sink owns, so each record is written once, where the
I/O thread will read it. Before each record it decides whether the record still belongs in this
block:

```{.cpp include="minidaq/src/format/list_mode.cpp" snippet="place"}
```

A block closes for three reasons: it is full; the next record is more than 2^32^ − 1 ps after
the base time; or the next record is *earlier* than the previous one. The last is a time reset,
a clock restart in the electronics, which Chapter 10's sorter would already have reported. The
format does not hide it: a reset shows as a block whose base time is earlier than the previous
block's last record.

### A worked example: how much data?

The water cylinder of `measurements/ch12/sinogram.txt` (a uniform 80 mm cylinder of activity in
a 100 mm water phantom, 20 MBq) produced 470,024 prompts and 51,821 delayeds in 2 s: 261,000
records per second. At 16 bytes each, that is 4.2 MB/s, or 2.5 GB for a ten-minute scan. The 2 s
run's file is 8,365,856 bytes, of which records are 8,349,520: headers and block headers cost
0.2%. At this rate a block closes on the 4.29 ms time limit with about 1,100 records; higher
rates close blocks on the 4,096-record count.

At its limit of 70 M singles per second, Chapter 10's sorter produces about 2.7 M coincidences
per second (0.039 per single in `bm_sorter`). That is 43 MB/s, which the writer must sustain
with a margin. Exercise 11.5 assumed 16 bytes per coincidence and a writer of 5 M per second;
the record size is now confirmed, and the writer's measured rate comes later in this chapter.
MDQ-L2's 20-byte record (Chapter 41) raises every figure here by a quarter: 5.2 MB/s and 3.1 GB
for the cylinder's ten-minute scan, 54 MB/s at the sorter's limit.

::: box-mistakes
- **A format without a version.** The first change becomes a guessing game for every reader. Put
  the version first and say what each kind of change does to it.
- **Settings in the file name or a separate text file.** They get separated from the data. Put
  the whole effective configuration in the header.
- **Writing a C++ struct with `write()`.** Its layout, padding and byte order belong to one
  compiler on one machine (Chapter 9). Write each field at a fixed offset with explicit loads
  and stores (`minidaq/core/byte_io.hpp`).
- **One checksum for the whole file.** It says the file is damaged but not where, and can only
  be checked once the file is complete. One CRC per block localizes damage to 64 KiB and is
  checked as the data stream in.
- **Delayed coincidences mixed with prompts and no flag.** The randoms estimate is lost, and
  every prompt sinogram is wrong by the randoms rate.
:::

## From lines of response to sinograms

### Lines of response and the sinogram

Every coincidence defines a line between two crystals, its line of response. One ring of N
crystals has N(N − 1)/2 such lines: 73,536 for N = 384. A *sinogram* sorts them by two
coordinates: the angle θ of the line's normal and its signed distance s from the axis. A point
source at (x~0~, y~0~) lies on all lines for which

s(θ) = x~0~ cos θ + y~0~ sin θ,

a sinusoid whose amplitude is the source's distance from the axis and whose phase is its
direction; hence the name. An object is a sum of points, so its sinogram is a sum of sinusoids,
and reconstruction (Chapter 28) inverts that sum. Mathematically, the sinogram is a sampled
Radon transform of the activity, attenuated and blurred by the detector. Figure
[](#fig-ch12-lor) shows the construction.

```{.figure #fig-ch12-lor src="book/figures/tikz/ch12/lor.tex" caption="From lines of response to the sinogram. Every line through a point has s = x~0~ cos θ + y~0~ sin θ, so the point draws one sinusoid; three of its lines are marked in both views." alt="Left, a ring of crystals with a point source off center and three lines of response through it at different angles; for one line, an arrow from the center marks its distance s and the angle theta of its normal. Right, axes of theta from 0 to 180 degrees and s, with one sinusoid, the formula s equals x0 cos theta plus y0 sin theta, and three dots on it at the angles of the three lines." width="85%"}
```

### Indexing a ring

For crystals i < j on a ring, with crystal k at angle (k + 0.5) · 2π/N, the line's normal points
at angle (i + j + 1) π/N. Its distance from the axis depends only on j − i. So two integers
index a line: k = i + j + 1, twice the angle in units of π/N, and d = j − i. A sinogram covers
180 degrees, because a line seen from the other side is the same line. When k ≥ N the angle is
past 180 degrees, so the line is folded back: its angle drops by 180 degrees (k − N) and its
signed distance changes sign (d becomes N − d). MiniDAQ's `lor_bin` does exactly that:

```{.cpp include="minidaq/include/minidaq/processing/sinogram.hpp" snippet="lorbin"}
```

Each view holds two adjacent angles, so there are N/2 = 192 views, and the radial index is r = d
− 192. Take crystals 200 and 383: k = 584, past 180 degrees, so k becomes 200 and d = 183
becomes 384 − 183 = 201: view 100, r = 9. The test `EveryTransaxialLorHasItsOwnBin` checks that
all 73,536 lines of a ring land in 73,536 different bins (SRS-SNO-001).

The radial bins are not evenly spaced. A line with radial index r lies at s = −R sin(πr/N) from
the axis, with ring radius R = 150 mm. Near the center the spacing is πR/N = 1.23 mm; at r = 113
it has shrunk to 0.74 mm, and the line lies at 119.7 mm. Even spacing would put that line at
138.7 mm, 19 mm too far out. Reconstruction either uses the true positions or resamples the
sinogram to even spacing: *arc correction*. MiniDAQ's histogrammer writes the formula into the
sinogram's header and does not resample. It keeps bins up to the sorter's 120 mm field-of-view
cut: 2 × 113 + 1 = 227 radial bins.

### Michelograms, span and SSRB

A scanner has many rings: 48 in MiniDAQ, 2.45 mm apart. A coincidence between rings a and b is
an oblique line unless a = b. The *Michelogram* is a 48 × 48 table of counts by ring pair; its
diagonal holds the direct planes. A fully 3D sinogram keeps every ring pair: 2,304 sinograms of
192 × 227 bins, 402 MB at 4 bytes per bin.

Most reconstructions combine ring pairs to save memory and time, and *span* says how much.
Neighboring ring differences are grouped into *segments*, and within a segment, ring pairs with
the same a + b share a sinogram. Span 1 keeps every pair; larger spans group more ring
differences per segment. A *maximum ring difference* drops lines that are too oblique. The
extreme is *single-slice rebinning* (SSRB): every line goes to the direct plane halfway between
its rings, slice a + b, so 48 rings give 95 slices 1.225 mm apart. SSRB ignores the line's
obliqueness, which blurs the axial position more the farther the source is from the axis (the
error grows with radial distance and ring difference; Daube-Witherspoon and Muehllehner, 1987).
Better rebinning, such as Fourier rebinning, belongs to reconstruction (Chapter 28).

MiniDAQ's histogrammer does SSRB with a configurable maximum ring difference. It keeps the full
Michelogram as a separate table, counted before the ring-difference cut, so a reader can see
what the cut removed. Figure [](#fig-ch12-michelogram) shows both on eight rings.

```{.figure #fig-ch12-michelogram src="book/figures/tikz/ch12/michelogram.tex" caption="A Michelogram of 8 rings (MiniDAQ has 48), a maximum ring difference of 3, and single-slice rebinning: every line between rings a and b goes to slice a + b, the direct plane halfway between them." alt="Left, an 8 by 8 grid of ring a against ring b. The diagonal, the direct planes, is darkest; cells with a ring difference up to 3 are shaded lighter the more oblique they are; the corners beyond a difference of 3 are hatched as cut. Four cells on the anti-diagonal where a plus b equals 5 are outlined, and a note says SSRB puts them all into slice 5. Right, a side view of the eight rings with an oblique line from ring 1 to ring 4 and a dashed vertical line halfway between them, at slice 5." width="100%"}
```

### Time of flight

With a coincidence time resolution (CTR) of a few hundred picoseconds, the arrival time
difference locates the annihilation along the line. With τ = t~a~ − t~b~, the annihilation lies
c|τ|/2 from the line's midpoint, toward the endpoint whose photon arrived first. With c = 0.3
mm/ps, 1 ps of τ is 0.15 mm, and MiniDAQ's simulated 300 ps FWHM CTR is a 45 mm uncertainty
(Chapter 8). A TOF sinogram adds a third index, the TOF bin of τ.

Two details decide whether a TOF sinogram is right. First, the sign of τ depends on which end of
the line is a. The sinogram's convention fixes that, not the record's order: when `lor_bin`
folds a line past 180 degrees it swaps the ends, and `a_is_lower` tells the histogrammer.
Second, a delayed pair's time difference includes the delay, which must be removed before
binning:

```{.cpp include="minidaq/src/processing/sinogram.cpp" snippet="locate"}
```

The bins have a configurable width and are centered on τ = 0: bin = ⌊(2τ + n·w) / 2w⌋ for n bins
of width w. The test `TimeOfFlightBinsLocateTheAnnihilationAlongTheLor` places annihilations at
random points on random lines and checks that each lands in its position's bin (SRS-SNO-004).

### A point source and a cylinder

Figure [](#fig-ch12-sinogram) shows two sinograms MiniDAQ produced end to end:
`minidaq_sim --listmode` wrote list-mode files, and `minidaq_listmode sino` histogrammed them.
The point source at (40, −25) mm draws one sinusoid of amplitude 47 mm. The cylinder fills a
band as wide as its diameter, with scattered and random coincidences outside it. Its Michelogram
is darker in two corners. The source is 100 mm long and the scanner 118 mm, so the end rings'
direct planes see no activity, while oblique lines between the two ends cross the middle of the
cylinder.

```{.figure #fig-ch12-sinogram src="book/figures/plots/ch12/sinogram.py" caption="Sinograms histogrammed from MiniDAQ list-mode files (`measurements/ch12/sinogram.py`). Left: 1 s of a 2 MBq point source at (40, −25) mm in air, one sinusoid. Middle: 2 s of 20 MBq in a uniform cylinder of radius 80 mm inside a water cylinder of radius 100 mm. The radial axis is labeled in millimeters because the bins are not evenly spaced. Right: the cylinder's Michelogram, prompts by the rings of the two crystals, on a log scale." alt="Three panels. Left, the sinogram of a point source: a single thin sinusoid over view angles from 0 to 180 degrees, swinging between about minus 47 and plus 47 mm. Middle, the sinogram of the water cylinder: a bright vertical band about 160 mm wide, with a faint background of scatters and randoms outside it. Right, the cylinder's Michelogram, 48 by 48 ring pairs on a log color scale, nearly uniform except for two darker corners where both rings are at the same end of the scanner." width="100%" inputs="measurements/ch12/sino"}
```

Fitting a point source's sinusoid gives back its position, and that is how MiniDAQ found a bias
in its own geometry. A point at 100 mm comes back at 96.6 mm, and points at 20, 47 and 80 mm
also come back about 3.6% closer to the axis (Exercise 12.2). A shift would be the same at every
radius; this is a scale. The histogrammer places lines between the crystals' front faces, at R =
150 mm. But the simulator records each photon at the depth where it interacted, 5.9 mm deep on
average, for an effective radius of about 156 mm. Real scanners have the same effect, and their
geometry files give an effective radius that includes the mean depth of interaction
(assumption: confirm with team what radius your scanner's reconstruction uses). MiniDAQ keeps
the front-face radius and records it in the sinogram's header, which makes the bias visible
rather than hidden. Exercise 12.2 asks you to quantify it.

### Why keep list mode at all?

A sinogram has a fixed size. MiniDAQ's SSRB sinogram is 95 × 192 × 227 bins of 4 bytes, 16.6 MB,
whatever the counts. List mode grows by 16 bytes per event, so it is larger once a run has more
than about a million coincidences: four seconds of the cylinder. A ten-minute scan is 2.5 GB in
list mode and still 16.6 MB as a sinogram. Why keep the large form?

Because a sinogram has thrown away what nobody knew they would need:

- **Time.** Dynamic studies split a run into frames chosen after the scan: kinetic modeling
  needs short frames early and long ones later. Motion correction needs to know when the patient
  moved.
- **Gates.** Cardiac and respiratory gating sort events by phase, which only event times and
  tags can give.
- **Energies and TOF.** A different energy window, a scatter estimate that uses energies, or a
  finer TOF binning all need event-level values.
- **Corrections and calibrations that change.** A crystal map or timing calibration found wrong
  last month can be reapplied to list-mode data, not to a sinogram made with it.
- **Reconstruction from list mode.** Some reconstructions work event by event, with each event's
  exact crystal positions and TOF value (Chapter 29).

A sinogram is a *product*, made for one reconstruction with one set of choices. List mode is the
*measurement*. A DAQ keeps the measurement; the analysis decides for how long.

::: box-mistakes
- **Folding the view at 180 degrees without flipping the sign of s.** Half the lines land on
  their mirror image. The test that every line of a ring has its own bin catches it at once.
- **Radial bins treated as evenly spaced.** Images stretch near the edge of the field of view.
  Write the positions or arc-correct, and say which in the header.
- **Delayed coincidences in the prompt sinogram.** The randoms are counted twice, once as data
  and once by the correction (Chapter 27). Bin them apart.
- **TOF bins from the record's order.** The sign of τ depends on the sinogram's endpoint
  convention, which changes when a line is folded.
- **A sinogram without its binning written down.** Span, maximum ring difference, arc
  correction, TOF bin width and the radius used are part of the data.
:::

### MiniDAQ's histogrammer

`processing::Histogrammer` bins coincidences into prompt and delayed SSRB sinograms, with
optional TOF bins. It counts what it could not bin: lines outside the field of view, beyond the
maximum ring difference, outside the TOF range, or with no angle (two crystals at the same
transaxial position). The core library does no I/O. `minidaq_listmode sino` reads the files,
fills the histogrammer and writes the sinograms as raw little-endian arrays with an
Interfile-style text header. The header says what each axis means, which radius was used, and
how many events each cut removed. Its keys follow the Interfile style but are MiniDAQ's own:
STIR and CASToR each define their own keys for the same information, and a converter, not the
DAQ, speaks their dialect. On the book's VM the histogrammer bins 37 M coincidences per second
on one core (`measurements/ch12/bm_listmode.txt`).

## File formats for PET data

### A custom binary format

A format of one's own is fastest to write and easiest to make crash-safe, because every byte's
purpose is known. It is also a commitment: somebody must document it, version it, test it, write
a reader for every language that uses it, and keep all that working as long as data in it
exists. MDQ-L1 is such a format, with its specification, two independent readers and a fuzz
target: the minimum for a custom format.

### HDF5

HDF5 is a container for scientific data. A file holds *groups* (like directories), *datasets*
(typed n-dimensional arrays) and *attributes* (small named values attached to either). A dataset
can be *chunked* and *extendable*, so it grows as data arrive, and filters can compress each
chunk. Python reads it with h5py; MATLAB, ROOT and many analysis tools read it too. For PET it
offers exactly what list mode lacks: self-description. One file can hold the events as a
compound dataset, the configuration as attributes and calibration tables as datasets, and a
reader discovers all of it.

For the DAQ's raw stream, three properties need care.

- **Crash behavior.** An HDF5 file whose writer dies with its metadata cache unflushed may be
  unreadable. The single-writer multiple-reader (SWMR) mode, available since library version
  1.10, is designed to keep the file readable while it is written; test the crash behavior of
  the version and settings you would ship.
- **Throughput** depends on chunk size, compression and the library's caches, and must be
  measured on the acquisition disk.
- **SOUP.** It is a large library, so it is SOUP under IEC 62304 (Chapter 14), with its own list
  of known anomalies to evaluate.

Many systems therefore write raw data in a simple format and convert to HDF5 for analysis. So
does MiniDAQ.

### Interfile

Interfile is a nuclear medicine convention for describing a raw binary array with a text header
of `key := value` lines, beginning with `!INTERFILE :=` (Todd-Pokropek and others, 1992). It
says how to read the numbers: type, byte order, dimensions and spacing. It does not prescribe
one meaning for PET projection data, so every package adds its own keys. STIR, for example,
describes projection data in Interfile headers with its own keys for segments, views and TOF.
Interfile makes a sinogram or an image readable by a human and a tool, and MiniDAQ uses its
style for the sinogram headers.

### The conventions of reconstruction packages

Two open-source packages define much of what reconstruction expects to read:

- **STIR** (Software for Tomographic Image Reconstruction) reads projection data with Interfile
  headers, and list-mode data in several scanner-specific formats. Its scanner description
  (rings, crystals per ring, radius, depth of interaction) is the geometry a converter must
  match.
- **CASToR** (Customizable and Advanced Software for Tomographic Reconstruction) reads data
  files with a text header (`.cdh`) and binary events (`.cdf`), in list-mode or histogram form.
  It describes the scanner in a geometry file or a lookup table of crystal positions. Its
  list-mode events carry a time in milliseconds and a pair of crystal indices, optionally with
  correction factors and a TOF value (your version's CASToR user guide gives the exact layout).

A third effort is a standard rather than a package: PETSIRD, a PET raw data format from the
Emission Tomography Standardization Initiative, which defines list-mode events and scanner
geometry once for all tools; check its current version and status before relying on it. A DAQ
that writes its own format and converts keeps its acquisition path stable while the conventions
evolve. A DAQ that writes one directly saves the converter but inherits every field the
convention fixes. CASToR's millisecond times would lose the picosecond timing, for example, and
none of these conventions carries the acquisition's configuration as MiniDAQ needs it.

### What MiniDAQ chose

ADR 0012 records the decision. MiniDAQ writes its own format (MDQ-L1 then, MDQ-L2 since 3.0),
and converters produce everything else: the sinograms of `minidaq_listmode sino` today, and
HDF5, STIR or PETSIRD files when a consumer needs them. It supersedes ADR 0007, which deferred
the choice until this chapter could measure it. The record lists the costs: the format is
MiniDAQ's to maintain, its CRC protects against accidents, not tampering, and the writer's
durability depends on an fsync policy the site must choose.

## Data integrity and crash safety

### What can go wrong

Between the sorter and a file a physicist opens months later, the data can be damaged in many
ways:

- **Bit flips.** In RAM, in the disk's electronics, on the medium, in a network copy. Rare per
  bit, certain over petabytes.
- **Torn writes.** A crash or fatal signal ends a write partway, and the file ends in half a
  block.
- **Lost writes.** A power loss discards data the operating system had accepted but not yet
  written. The page cache can hold gigabytes.
- **Lies about durability.** A disk with a volatile write cache that ignores flush requests, or
  a virtual disk the host caches. The software did everything right and the data still vanish.
  Ask the disk's vendor how its write cache behaves on power loss.
- **A full disk.** The write fails at hour three of a four-hour run.
- **Lost errors.** On Linux, a failed write-back is reported to the next fsync. In 2018 the
  PostgreSQL developers found that after such a failure the kernel could mark the pages clean,
  so a second fsync reported success although the data were never written. PostgreSQL now treats
  a failed fsync as fatal. The lesson applies to any writer: an fsync error is a fault, never
  something to retry.

Each failure needs its own defense. CRCs detect bit flips and torn writes. Durable ordering
limits what a power loss takes. Faults stop a run that cannot store its data, and the run record
says what happened.

### CRC-32

A cyclic redundancy check treats the data as a polynomial over GF(2) and stores the remainder of
its division by a fixed generator polynomial. MDQ-L1 uses the CRC-32 of Ethernet, zlib and PNG:
generator 0x04C11DB7, bits processed least significant first (so the code uses the reversed
constant 0xEDB88320), initial value and final XOR 0xFFFFFFFF. The CRC of the bytes `123456789`
is 0xCBF43926, the check value every implementation of this CRC must reproduce, and the first
test MiniDAQ's must pass (SRS-LMF-001).

What it detects is a theorem, not a hope. It detects every burst of up to 32 bits, and every
one- or two-bit error in messages up to about 2^32^ bits. Three-bit errors are all detected only
in messages up to 91,607 bits, so a 64 KiB block keeps the two-bit guarantee but not the
three-bit one (Koopman, 2002). Any other damage gets through with probability about 2^−32^.
Exercise 12.4 checks these properties using the CRC's linearity, without trying every error
pattern.

A CRC is computed byte by byte with one 256-entry table, or eight bytes at a time with eight
tables, a method called *slicing-by-8*:

```{.cpp include="minidaq/src/core/crc32.cpp" snippet="update"}
```

On the book's VM the byte-at-a-time loop runs at 364 MiB/s and slicing-by-8 at 2.07 GiB/s, 5.8
times faster (`measurements/ch12/bm_listmode.txt`). At that speed the CRCs cost about 7 ns of
the 20 ns that encoding a record takes. Encoding with both CRCs runs at 49 M records per second,
reading with both checks and decoding at 81 M per second: integrity is cheap enough to keep
everywhere.

### Detecting and surviving damage

The reader walks the blocks and checks each one. If a block's header is intact and only its
payload CRC fails, the reader trusts the header's record count, skips exactly that block and
counts its records as lost. If the header itself is damaged, its record count cannot be trusted,
so the reader searches forward for the next `MDQB` with a correct header CRC. Records can
contain those four bytes by chance, but the 32-bit header CRC makes a false match about as
unlikely as a missed corruption. Sequence numbers reveal blocks that vanished entirely. The test
`OneCorruptByteCostsOneBlockAndNothingElse` flips a bit at 400 random places and checks each
time that only the affected block is lost (SRS-LMF-006).

A CRC protects against accidents, not people. Anyone who edits a file can recompute the CRC;
with four free bytes they can even make it any value they like, which Exercise 12.4 does. A file
that must be shown unchanged needs a keyed MAC or a signature (Chapter 17). Since release 1.3.0
MiniDAQ can sign each run's record with the SHA-256 of every file (Chapter 25).

### The write path: page cache, fsync and rename

When `write()` returns, the data are in the kernel's page cache, not on the disk; the kernel
writes them back later, on its own schedule. A process crash loses nothing `write()` accepted,
but a power loss can lose everything not yet written back. `fsync()` waits until a file's data
and metadata are on stable storage. It is the only way for a program to know that they are, and
it is slow, because it waits for the disk.

A new file's *name* is metadata of its directory, not of the file. The fsync(2) manual page says
so: making the file durable does not make its directory entry durable, which needs an fsync of
the directory. A rename is atomic on the common Linux file systems: after a crash, a file has
its old name or its new one, never neither. Pillai and others (2014) catalog where file systems
differ, so test the one you deploy on.

The sink combines these into one rule: *a file whose name ends in `.mdql` is complete.* It
writes each file as `.mdql.part`. After the closing block it calls fsync, closes the file,
renames it without replacing anything, and calls fsync on the directory. Only then does it
create the next file. The file operations sit behind a small interface, so tests can substitute
an in-memory disk that records the order of every call and fails on demand:

```{.cpp include="minidaq/include/minidaq/control/file_ops.hpp" snippet="fileops"}
```

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="finish_file"}
```

`rename_no_replace` uses `renameat2` with `RENAME_NOREPLACE`, falling back to `link` then
`unlink` where that is unavailable. Either way an existing complete file is never overwritten.
The test `MakesEachFileDurableBeforeItsFinalName` checks the order of the calls for each fsync
policy (SRS-OUT-003). Figure [](#fig-ch12-durable) shows what a crash at each step leaves
behind.

```{.figure #fig-ch12-durable src="book/figures/tikz/ch12/durable.tex" caption="The sink's write path and what a power loss at each step leaves: a .part file before the file's fsync, durable data under either name between the fsync and the directory's fsync, and a complete .mdql file after it." alt="A row of steps joined by arrows: write blocks to run.mdql.part, closing block, fsync of the file, close, rename without replacing, fsync of the directory, next file. Braces under the row say what a power loss leaves: before the file's fsync, a .part file whose last blocks may be missing or damaged; between that fsync and the directory's, durable data whose name may still be .part; after, a complete run.mdql. Above: the rule, a file whose name ends in .mdql is complete." width="100%"}
```

### The sink: two threads and a pool

The pipeline's writer thread calls `write()` with batches of coincidences (Chapter 3). If it
waited for the disk, every fsync would stall the whole pipeline. So `ListModeSink` splits the
work. The writer thread only encodes, into block buffers from a fixed pool. Full blocks go to
the sink's own I/O thread, which writes them, calls fsync as the policy says, and returns the
buffers to the pool:

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="submit"}
```

Three properties follow from this design:

- **Backpressure, not loss.** When the disk is slower than the data, the pool runs dry and
  `write()` waits for a buffer. The pipeline's queues fill, and only the source decides what to
  drop, by Chapter 3's back-pressure or drop policy. A healthy sink never drops a coincidence,
  and it counts every wait (SRS-OUT-006).
- **Bounded staleness.** At low rates a block fills slowly, so the writer hands it off at most
  `max_block_delay` (100 ms) after its first record (SRS-OUT-007). A process crash loses at most
  the block being filled and the blocks queued for the I/O thread, which the pool bounds to 4
  MiB.
- **No allocation per block.** 64 buffers of 64 KiB, 4 MiB in all, are allocated once.

A failed write, fsync, close or rename faults the sink. The service stops the run (SRS-OUT-005),
and the file keeps its `.part` name, because it is not known to be complete. Later blocks are
counted as dropped while their buffers still return to the pool, so nothing hangs. At the end of
a run the service calls `close()`, which flushes the last block, writes the closing block and
makes everything durable. A run whose data did not reach stable storage ends in a fault, not a
clean stop (SRS-CTL-013).

### The fsync policy

How often to fsync trades speed against what a power loss can take. The sink offers three
policies:

- **`none`.** The page cache decides. Fastest; a power loss can take everything not yet written
  back, on this VM up to 20% of RAM (the kernel's `dirty_ratio`).
- **`close`** (the default). One fsync per file, before the rename. A power loss can take the
  whole current file, up to 1 GiB, but never a file with the `.mdql` name.
- **`interval`.** Also an fsync every `fsync_every_blocks` blocks: at most that many blocks are
  at risk, 16 MiB with the default of 256.

The right policy is a measured choice, and `writer_throughput` measures it: it feeds the real
sink with synthetic coincidences on the real disk and reports the rate, the fsyncs and the waits
(`measurements/ch12/writer.py`). Figure [](#fig-ch12-writer) shows the medians on the book's VM.

```{.figure #fig-ch12-writer src="book/figures/plots/ch12/writer.py" caption="List-mode writer throughput per fsync policy on the book's VM: short runs of 320 MB, which the page cache absorbs, and long runs of 3.2 GB, more than the kernel lets stay dirty. The dashed line is the sorter's output at its own limit." alt="Grouped bars of million coincidences per second for seven fsync policies. Short runs reach 38 without fsync, 24 with one fsync at close, and 23 to 37 with interval policies. Long runs reach 29 without fsync and 18.6 to 20.5 with every policy that calls fsync. A dashed horizontal line at 2.7 million, the sorter at its limit, lies far below every bar." width="100%" inputs="measurements/ch12/writer.txt"}
```

The short runs measure the page cache more than the disk. Without fsync the sink writes 38 M
coincidences per second, 609 MB/s: the encoder's speed plus a memory copy. With one fsync at the
end, 24 M per second: the fsync of 320 MB takes 285 ms, during which nothing else happens.
Frequent fsyncs (every 64 or 16 blocks) are *faster* on short runs, 36 M per second, because
each is small and overlaps with encoding.

The long runs measure the disk. With any fsync policy the sink sustains 18.6 to 20.5 M
coincidences per second, about 300 MB/s, which is what this virtual disk delivers. Without fsync
it reaches 29 M per second only because part of the run is still in the page cache when the
clock stops. `dd` writing 3 GB with one fsync at the end agrees: 278 MB/s on the first run. (The
second run reached 1.4 GB/s, which suggests the host caches the virtual disk; measure real
hardware on its own.) With fsync every 16 blocks, the slowest fsync took up to 75 ms, and the
writer waited for a buffer about 16,500 times per run: backpressure doing its job, with nothing
lost.

Against the sorter's 2.7 M per second, the slowest policy leaves a margin of seven. On this
machine the disk is not the first stage to saturate, and an `interval` policy that bounds the
loss to a few megabytes costs nothing that matters. On the acquisition PC, repeat the
measurement on its disk, with a run longer than its page cache.

### Crash tests and recovery

A crash-safety claim needs a crash. `measurements/ch12/crash.py` starts the writer, kills it
with SIGKILL after a random 0.2 to 2 s, and reads every file left with the independent Python
reader. In 20 of 20 trials, every completed file was intact, there was at most one `.part` file,
and all files together held exactly the first N coincidences the writer produced, with no gap
and no duplicate. In 7 of the 20, the `.part` file ended in a truncated block: a kill can cut a
large `write()` short, so a torn tail is not a corner case for the reader.

SIGKILL ends the process, not the machine: what the process passed to `write()` is in the page
cache and reaches the disk. A power loss can also lose what was not yet fsynced, which a kill
test cannot show; that needs a power-cut rig or a block-layer fault injector such as
dm-log-writes. Until that test exists, the crash-safety claim holds for process crashes, and
durability under power loss rests on the fsync policy and the file system's documented behavior.

After a crash, someone has to act on the `.part` name. Exercise 12.5 writes the recovery tool.
It cuts the partial file after its last intact block, appends a closing block that ends the run,
and renames it. It refuses runs in a state a crash alone cannot produce: a missing segment, two
partial files, or a damaged complete file. Those need a person.

### The run record

Some facts about a run exist only at its end: how many packets the link lost (Chapter 9), how
many singles each stage dropped, how long the run lasted. The file header, written before the
first record, cannot hold them. So at the end of a run the sink stores a *run record*,
`<prefix>-<run>.run.json`, next to the segments, written and made durable like a segment. It
holds the list of files, the sink's counters and the service's final status: the configuration,
the link counters and every stage's counts (SRS-OUT-010).

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="run_record"}
```

Together, the header and the run record let an analysis or complaint investigation tell a clean
run from one with losses, without the DAQ's logs. A run without a run record ended in a crash or
a fault, which is itself information. With a signing key, the record also lists each file's size
and SHA-256 and is signed, so it vouches for the data too (Chapter 25). `minidaq_sim` uses the
same mechanism to store the truth behind simulated data: the activity, the seed and the numbers
of trues, scatters and randoms.

::: box-mistakes
- **Renaming before fsync.** After a power loss, the complete-looking name can point to an empty
  or partial file. Make the data durable, then the name, then the directory.
- **Writing the final name from the start.** Then nothing distinguishes a complete file from a
  crash's leftover.
- **Measuring the writer with runs that fit in the page cache.** The result is the speed of
  memory. Use runs longer than the kernel's dirty limit.
- **Dropping data in the writer when the disk is slow.** The loss is silent and in the wrong
  place. Push back to the source, where the overflow policy is decided and counted.
:::

## DICOM and the patient-data boundary

### DICOM for PET

Hospitals exchange images in DICOM. Its information object definitions (IODs, in PS3.3) say
which attributes each kind of object must carry. The *PET Image* IOD (and the newer *Enhanced
PET Image* IOD) describes reconstructed images, and several of its attributes depend on data
only the DAQ has:

- **Timing.** The series and acquisition date and time, the frame reference time and the actual
  frame duration (0018,1242). Decay correction (0054,1102) states the reference time the counts
  were corrected to, and the decay factor (0054,1321) the correction applied.
- **The radiopharmaceutical.** The radiopharmaceutical information sequence (0054,0016) holds
  the radionuclide, its half-life (0018,1075), the injected dose (0018,1074) and the injection
  time (0018,1072).
- **Units and corrections.** Units (0054,1001), such as BQML for becquerels per milliliter, and
  *Corrected Image* (0028,0051), the list of corrections applied: decay, attenuation, scatter,
  randoms, normalization, dead time.

(The PET Series and PET Image modules of PS3.3 say which attributes are required.) A viewer's
standardized uptake value (SUV) combines the image's activity concentration with the patient's
weight (0010,1030), the dose and the injection time, decay corrected. An error in any of the
DAQ's times reaches every SUV computed from the images; that is why Chapter 8 insisted on a
trustworthy acquisition start time. MiniDAQ records `created_utc` from the DAQ computer's clock
when the sink opens. A production system must also relate the acquisition clock to UTC, for
example with a time-mark tag at a known UTC time from a synchronized clock
(assumption: confirm with team how your scanner ties its acquisition clock to UTC).

### Where raw data fits

DICOM has room for raw data. The *Raw Data* IOD carries content the manufacturer defines, and
vendors use it, or private attributes, to archive list-mode data and sinograms next to the
images; ask how your scanner archives raw data, if at all. Most of the time, though, raw data
never leave the scanner's storage. Reconstruction reads them there and sends DICOM images to the
hospital's PACS, and the site decides how long the raw data are kept.

### The boundary

The scanner's workflow software links a list-mode file to a patient: the modality worklist gives
the patient and procedure, and the acquisition is started for them. MDQ-L1 deliberately holds no
patient identity. A file is named by its run, its metadata says what was measured and how, and
the link from run to patient lives in one place that can be protected, audited and erased. This
is the *patient-data boundary*. Raw data outside it can be copied to a physicist's workstation,
attached to a bug report or used to test a new reconstruction without disclosing health data.
The DICOM images inside it carry the patient's name, ID and birth date. Every copy of them is
personal health data under the GDPR and similar laws, protected by the security controls of
Chapter 17.

The boundary has two consequences for the DAQ. First, raw data must not leak identity by the
back door: no patient name in a file name, a comment field or a free-text description
(assumption: confirm with team what your scanner's configuration descriptions may contain).
Second, simulated data must never pass for measured data. MDQ-L1's metadata has a `simulated`
flag, true for MiniDAQ's synthetic source and for `minidaq_sim`, so a simulated file cannot be
mistaken for a patient's. Figure [](#fig-ch12-boundary) draws the boundary.

```{.figure #fig-ch12-boundary src="book/figures/tikz/ch12/boundary.tex" caption="The patient-data boundary. Raw data carry a run ID and no identity, and may leave for analysis and testing; the link from run to patient and the DICOM images stay inside, protected and audited." alt="Two zones separated by a dashed line labeled the boundary. On the left, raw data with no patient identity: list-mode files with run ID, configuration and a simulated flag, and sinograms, with arrows to a physicist's workstation and to a bug report or test reconstruction. On the right, patient data, protected and audited: the modality worklist feeding the one protected place that links a run to a patient, and DICOM images with name, ID and birth date going to the PACS. A curved arrow labeled reconstruction crosses the boundary from the sinograms to the DICOM images." width="100%"}
```

::: box-regulated
The list-mode file is where the DAQ's requirements become evidence.

- **The format is a design output.** Its specification (`docs/formats/mdq-l1.md`) is an
  interface specification under document control. A change follows the versioning rules and
  change control (IEC 62304, Chapter 14), and names the readers to update.
- **Integrity is a requirement with tests.** The CRC rules, "one corrupt byte costs one block",
  the closing block and the durability order are requirements (SRS-LMF-001 to 008, SRS-OUT-001
  to 010), verified by unit tests, a fuzz target and a crash test. What a lost block can do to a
  clinical result is a hazard for the risk analysis (ISO 14971, Chapter 15); the CRCs, the fsync
  policy and the faults are its risk controls.
- **The fsync policy is a documented decision.** What a power loss can take with the shipped
  policy is stated, measured on the target hardware, and documented.
- **SOUP is a cost of the format choice.** HDF5 would be SOUP with its own anomaly list; a
  custom format avoids that and takes on its own maintenance.
- **Records of the run.** The header's configuration and the run record's counters make each
  acquisition traceable to its settings and losses. Your quality system says what is retained
  with raw data, and for how long.
- **Patient data stay inside the boundary.** Raw files carry no identity; the link to a patient
  is protected and audited, and DICOM export follows the device's conformance statement (PS3.2).

:::

::: box-askteam
1. What does our list-mode record contain, how many bytes is it, and who reads it
   (reconstruction, calibration, the analysis framework)? Is there a written specification with
   versioning rules?
2. Are raw data kept after reconstruction? Where, for how long, and who may access them? Are
   they ever archived in DICOM?
3. Which formats does the reconstruction read today (STIR, CASToR, an in-house format, PETSIRD),
   and who maintains the converters?
4. Which disk and file system does the acquisition PC write to, and with what fsync policy? What
   happens on a full disk or a power failure, and has a power-cut test been done?
5. How are runs linked to patients, how are simulated and phantom data marked, and how is the
   acquisition clock tied to UTC for decay correction?
:::

## Exercises {.unnumbered}

**Exercise 12.1 (M): A list-mode writer with versioning and block CRCs.** *Goal:* write and read
MDQ-L1 files from the specification alone: a versioned header with its own CRC, blocks protected
by a payload CRC and a header CRC, and a reader that detects one corrupted byte and skips
exactly the damaged block. *Time:* 3 hours. Starter, acceptance tests and hints:
`exercises/ch12/e1_listmode_writer/`.

**Exercise 12.2 (M): From list mode to a sinogram, in Python.** *Goal:* histogram a list-mode
file into a 2D sinogram of 192 views and 227 radial bins, look at it, and get the point source
back from its sinusoid. *Time:* 2 hours. Starter, acceptance tests and hints:
`exercises/ch12/e2_sinogram/`.

**Exercise 12.3 (H): A writer that keeps up with the sorter.** *Goal:* make a list-mode writer
sustain the sorter's rate on a disk whose fsync is slow, without giving up durability, and
document the fsync policy you would ship. *Time:* 6 hours. Starter, acceptance tests and hints:
`exercises/ch12/e3_writer_rate/`.

**Exercise 12.4 (E, extra): What the CRC can promise.** *Goal:* write the CRC-32 bit by bit and
with a table until it matches zlib, then measure what it detects and see what it does not.
*Time:* 1.5 hours. Starter, acceptance tests and hints: `exercises/ch12/e4_crc/`.

**Exercise 12.5 (M, extra): After the crash.** *Goal:* write the tool that puts a directory of
list-mode files back in order after a crash, keeping every intact record and refusing what a
crash cannot explain. *Time:* 2.5 hours. Starter, acceptance tests and hints:
`exercises/ch12/e5_recovery/`.

## MiniDAQ milestone: a list-mode writer and a sinogram histogrammer {.unnumbered}

::: box-milestone
**Goal.** MiniDAQ stores its coincidences in versioned, checksummed list-mode files that
survive a crash, histograms them into sinograms with the scanner's geometry, and has a format
specification that a reader can be built from. **Start:** tag `ch11`. **End:** tag `ch12`.
:::

1. Add `core/crc32.hpp` (slicing-by-8 and a byte-at-a-time reference, SRS-LMF-001 and 002) and
   `core/byte_io.hpp` (the little-endian loads and stores, now shared with the readout packet).
2. Add `format/list_mode.hpp`: the header encoder and parser, `BlockWriter`, `parse_block`,
   `decode_record` and the resynchronizing `Reader`, with `test_list_mode.cpp` (SRS-LMF-003 to
   008), a fuzz target `fuzz_listmode` and its corpus.
3. Add `processing/sinogram.hpp`: `lor_bin`, the radial positions, `Histogrammer` with SSRB,
   TOF bins, delayeds and the Michelogram, and the Interfile-style header, with
   `test_sinogram.cpp` (SRS-SNO-001 to 005).
4. Add `control/file_ops.hpp` and `control/listmode_sink.hpp`: the two-thread sink with
   rotation, the fsync policies, the `.part` and rename protocol, faults and the run record, with
   `test_listmode_sink.cpp` (SRS-OUT-001 to 010). Give `CoincidenceSinkPort` `close()` and
   `counters()`, and make the service close the sink at the end of a run (SRS-CTL-013).
5. Raise the configuration schema to 1.3 with the `/output` section (SRS-CFG-012), select the
   sink with `output.type: "listmode"`, and give `minidaq_sim` the option `--listmode`.
6. Add `minidaq_listmode` (`info`, `verify`, `sino`), the benchmarks `bm_listmode` and
   `writer_throughput`, and the measurements `writer.py`, `crash.py` and `sinogram.py` with their
   results.
7. Write `docs/formats/mdq-l1.md` and ADR 0012, and mark ADR 0007 superseded.

**Definition of done.** `ci/run_all.sh` is green on all six presets; `tools/static_analysis.sh`
reports nothing; the fuzz target runs for 60 s without a finding; the Python reader reads every
file the C++ writer writes and the C++ reader reads the Python writer's file; the crash test
recovers every written record in 20 of 20 trials; the writer's sustained rate with fsync on the
target disk exceeds the sorter's output at its limit; each measurement is regenerated by one
command whose header names the machine. Tag `ch12`.

## Summary {.unnumbered}

- List mode stores every coincidence with its time, crystals, time difference, energies and
  kind. A sinogram is a product made from it for one reconstruction; it cannot be split, gated
  or rebinned afterwards.
- MDQ-L1 packs a coincidence into 16 bytes: a 64-bit base time per block, a 32-bit offset per
  record, settings once in the header.
- Versioning is a promise: minor versions only add what old readers can ignore, and readers
  check the major version first and refuse an unknown one.
- A CRC-32 per block header and per payload localizes damage to one block; slicing-by-8 makes it
  cost 7 ns of the 20 ns per record.
- A sinogram indexes lines by angle and distance. MiniDAQ folds lines past 180 degrees, keeps
  the true, uneven radial positions, rebins axially with SSRB and keeps the Michelogram.
- TOF bins need the sinogram's endpoint convention, and the delay removed from delayed pairs.
- HDF5, Interfile, STIR, CASToR and PETSIRD each serve their readers well; the DAQ writes its
  own simple format and converts, as ADR 0012 records.
- Durability is an order: data, fsync, close, rename, directory fsync. A `.mdql` name means
  complete, and an fsync error is a fault.
- The two-thread sink pushes back instead of dropping; on the book's VM it sustains about 19 M
  coincidences per second with fsync, seven times the sorter's output at its limit.
- Raw files carry no patient identity; the run record and the `simulated` flag make every run
  traceable and keep simulations from passing for measurements.

## Further reading {.unnumbered}

- P. Koopman, "32-bit cyclic redundancy codes for Internet applications", *Proceedings of the
  International Conference on Dependable Systems and Networks (DSN)*, 2002, 459–468.
- R. N. Williams, "A painless guide to CRC error detection algorithms", 1993, widely mirrored
  online: the clearest derivation of table-driven CRCs.
- M. E. Kounavis and F. L. Berry, "A systematic approach to building high performance
  software-based CRC generators", *Proceedings of the 10th IEEE Symposium on Computers and
  Communications (ISCC)*, 2005, 855–862: slicing-by-8.
- T. S. Pillai and others, "All file systems are not created equal: on the complexity of
  crafting crash-consistent applications", *Proceedings of the 11th USENIX Symposium on
  Operating Systems Design and Implementation (OSDI)*, 2014.
