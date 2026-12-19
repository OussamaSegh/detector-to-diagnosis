# List-mode data, sinograms and data management {#ch12}

::: box-why
Everything the DAQ does ends in a file, read by reconstruction, by calibration and, years later,
by analyses nobody planned at scan time. A coincidence lost, silently corrupted or stored without
its settings cannot be recovered by any later step. So the format and its writer are part of the
measurement, not plumbing. This chapter designs MiniDAQ's list-mode format, histograms it into
sinograms, compares other formats, makes the writer fast and crash-safe, and stops at the
boundary with patient data.
:::

**A day in the life.** On Monday the acquisition PC has rebooted: the power failed during the
weekend's twelve-hour decay test. Is anything left of the run, and can its first hour be split
into one-minute frames? Thirty-one segments end in `.mdql`, one in `.mdql.part`, and there is no
run record. The recovery tool finds every complete segment intact, cuts the partial one after
its last good block, closes and renames it, and reports a crash. The frames are easy: list mode
stores each coincidence with its time. A run stored as one sinogram could not be split at all.

**Before you start.** Chapter 3 (the pipeline and its writer stage), Chapter 8 (lines of response,
trues and randoms), Chapter 10 (the sorter and its delayed window) and Chapter 11 (the throughput
budget). Exercise 12.2 and the figures use Python with matplotlib. Reading: about 3 hours.
Exercises: 15 hours. Milestone: 5 hours.

## Designing a list-mode record

### What a record must hold

A *list-mode* file stores every coincidence as detected, in time order; a histogram stores only
how many events fell into each bin. A record holds what any later step might need about one
event, and nothing it can recompute:

- **When.** The time of the earlier single, for frames, gates and decay correction.
- **Where.** The two crystals, which fix the line of response (LOR).
- **The time difference**, which localizes the annihilation along the LOR (Chapter 8).
- **The energies**, for scatter estimation, a later change of energy window and calibration
  (Chapter 26).
- **The kind.** Prompt or delayed (Chapter 10); delayeds must never be counted as prompts.

Events that are not coincidences, a physiological gate (an ECG R wave, a respiratory phase) or
a periodic time mark, become *tags* in the same time-ordered stream, so a reader meets them where
they happened. Settings that are the same for every event (windows, delay, geometry) belong in a
header, written once.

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

- **Time.** An absolute time in picoseconds needs 64 bits, since 2^32^ ps is only 4.29 ms, and 64
  bits per record would add a quarter to it. So each block carries a 64-bit base time and each
  record a 32-bit offset. A block closes when the next offset would not fit: one block header
  every 4.29 ms at low rates.
- **Crystals.** MiniDAQ has 384 × 48 = 18,432 crystals (Chapter 8). Fifteen bits hold 32,767, so
  the sixteenth bit of the first field is the delayed flag, and 0x7FFF marks a tag. More crystals
  need a new major version.
- **Time difference.** Signed 32 bits cover ±2.1 ms. Sixteen bits (±32.8 ns) would hold a
  prompt's few nanoseconds, but not a delayed pair's 100 ns delay.
- **Energy.** 1/32 keV is far finer than the 12% FWHM resolution at 511 keV (Chapter 8), so
  quantization costs nothing measurable. The writer clamps anything outside 2047.97 keV and
  counts each clamp.

Sixteen bytes is a power of two: a record's offset is a shift, and 4,096 records are exactly 64
KiB. Figure [](#fig-ch12-record) shows the record and its block.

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
translates line endings damages it visibly. Then come the versions, the header, metadata and
record sizes, reserved fields, the JSON metadata itself, and a CRC-32 over everything before it.

Each **block** has a 32-byte header: the magic `MDQB`, a sequence number starting at 0 in every
file, the record count, flags, the 64-bit base time, and CRC-32s of the records and of the block
header. A file ends with an empty *closing block*, whose flags say whether the run continues in
the next file, so a reader can tell a complete file from a truncated one without trusting its
name. Figure [](#fig-ch12-file) shows the layout.

```{.figure #fig-ch12-file src="book/figures/tikz/ch12/file.tex" caption="An MDQ-L1 file: a header, numbered blocks, and an empty closing block whose presence says the file is complete." alt="A row of boxes: the file header with magic, version, JSON metadata and CRC; block 0; block 1; dots; block n; and a closing block, empty, with flags. A zoom under block 1 shows its 32-byte header: the magic MDQB, the sequence number, the record count, flags, the base time and the CRCs. Notes say the reader checks the version before the sizes, and that a closing block means the file is complete rather than truncated." width="100%"}
```

The listing is today's code, which writes MDQ-L2 (`version_major` 2 and `record_bytes` 20) and
still reads MDQ-L1 (`l1_major` 1 and `l1_record_bytes` 16). This chapter's format is L1.

```{.cpp include="minidaq/include/minidaq/format/list_mode.hpp" snippet="constants"}
```

A **version** is a promise about which readers can read a file. A change an old reader can
safely ignore, such as a new metadata member or tag kind, raises the minor version: every 1.x
reader reads every 1.y file. Any other change raises the major version, and a reader must refuse
an unknown one. Release 3.0 made such a change: with several readout PCs, each record names the
node of each single, grows to 20 bytes, and becomes MDQ-L2 (Chapter 41). MiniDAQ 2.x's reader
refuses those files by their version, as it must; today's reader reads both. The order of the
header checks follows from that promise:

```{.cpp include="minidaq/src/format/list_mode.cpp" snippet="parse_header"}
```

The version comes before the sizes, because a later major version may move them. The CRC comes
before the remaining fields, so a damaged header is reported as damaged. And no step reads past
the end of the data, which the fuzz target `fuzz_listmode` checks.

The specification, `docs/formats/mdq-l1.md`, is written so that a reader can be built from it
alone. Two independent implementations prove it: a Python reader in `measurements/ch12/crash.py`,
and a Python writer that produced `fuzz/corpus/listmode/three_blocks.mdql`, which the C++ reader
must read (SRS-LMF-008).

### Tags: gates and time marks

A tag is a record whose first crystal is 0x7FFF; the second crystal field holds its kind and the
time difference a value. Kind 1 is a physiological *gate* (the value is the gate channel); kind 2
a *time mark* (the value is its index). Kinds up to 1023 are reserved; from 1024 they are free
for site use. A reader skips unknown kinds, which lets a minor version add them. Tags live in
the record stream because gating needs each coincidence's time since the last R wave, which one
time-ordered stream gives directly; two files would have to be merged first.

### Writing a block

The writer fills a block in a buffer the sink owns, so each record is written once, where the
I/O thread will read it. Before each record it decides whether it still belongs in this block:

```{.cpp include="minidaq/src/format/list_mode.cpp" snippet="place"}
```

A block closes when it is full, when the next record is more than 2^32^ − 1 ps after the base
time, or when the next record is *earlier* than the previous one: a clock restart in the
electronics, which Chapter 10's sorter would already have reported. The reset stays visible as a
block whose base time is earlier than the previous block's last record.

### A worked example: how much data?

The water cylinder of `measurements/ch12/sinogram.txt` (an 80 mm cylinder of activity in a 100
mm water phantom, 20 MBq) produced 470,024 prompts and 51,821 delayeds in 2 s: 261,000 records
per second, 4.2 MB/s, or 2.5 GB for a ten-minute scan. The 2 s file is 8,365,856 bytes, of which
records are 8,349,520: headers cost 0.2%. At this rate a block closes on the 4.29 ms limit with
about 1,100 records.

At its limit of 70 M singles per second, Chapter 10's sorter produces about 2.7 M coincidences
per second (0.039 per single in `bm_sorter`): 43 MB/s, which the writer must sustain with a
margin. Exercise 11.5 assumed 16 bytes and a writer of 5 M per second; the writer's measured rate
comes below. MDQ-L2's 20-byte record raises every figure by a quarter: 5.2 MB/s and 3.1 GB for
the ten-minute scan, 54 MB/s at the sorter's limit.

::: box-mistakes
- **A format without a version.** The first change becomes a guessing game for every reader.
- **Settings in the file name or a separate text file.** They get separated from the data. Put
  the whole effective configuration in the header.
- **Writing a C++ struct with `write()`.** Its layout, padding and byte order belong to one
  compiler on one machine (Chapter 9). Write each field at a fixed offset with explicit loads
  and stores (`minidaq/core/byte_io.hpp`).
- **One checksum for the whole file.** It says the file is damaged but not where, and is checked
  only once the file is complete.
:::

## From lines of response to sinograms

### Lines of response and the sinogram

Every coincidence defines a line between two crystals. One ring of N crystals has N(N − 1)/2
lines: 73,536 for N = 384. A *sinogram* sorts them by the angle θ of the line's normal and its
signed distance s from the axis. A point source at (x~0~, y~0~) lies on all lines for which

s(θ) = x~0~ cos θ + y~0~ sin θ,

a sinusoid; hence the name. An object's sinogram is a sum of sinusoids, a sampled Radon
transform of the activity, attenuated and blurred, and reconstruction (Chapter 28) inverts it.
Figure [](#fig-ch12-lor) shows the construction.

```{.figure #fig-ch12-lor src="book/figures/tikz/ch12/lor.tex" caption="From lines of response to the sinogram. Every line through a point has s = x~0~ cos θ + y~0~ sin θ, so the point draws one sinusoid; three of its lines are marked in both views." alt="Left, a ring of crystals with a point source off center and three lines of response through it at different angles; for one line, an arrow from the center marks its distance s and the angle theta of its normal. Right, axes of theta from 0 to 180 degrees and s, with one sinusoid, the formula s equals x0 cos theta plus y0 sin theta, and three dots on it at the angles of the three lines." width="85%"}
```

### Indexing a ring

For crystals i < j on a ring, with crystal k at angle (k + 0.5) · 2π/N, the line's normal points
at angle (i + j + 1) π/N, and its distance from the axis depends only on j − i. So two integers
index a line: k = i + j + 1 and d = j − i. A sinogram covers 180 degrees. When k ≥ N the line is
folded back: its angle drops by 180 degrees (k − N) and its signed distance changes sign (d
becomes N − d). MiniDAQ's `lor_bin` does exactly that:

```{.cpp include="minidaq/include/minidaq/processing/sinogram.hpp" snippet="lorbin"}
```

Each view holds two adjacent angles, so there are N/2 = 192 views, and the radial index is r = d
− 192. Take crystals 200 and 383: k = 584, past 180 degrees, so k becomes 200 and d = 183
becomes 384 − 183 = 201: view 100, r = 9. The test `EveryTransaxialLorHasItsOwnBin` checks that
all 73,536 lines of a ring land in 73,536 different bins (SRS-SNO-001).

The radial bins are not evenly spaced. Radial index r lies at s = −R sin(πr/N), with R = 150 mm.
Near the center the spacing is πR/N = 1.23 mm; at r = 113 it is 0.74 mm, and the line lies at
119.7 mm, not the 138.7 mm even spacing would give. Reconstruction uses the true positions or
resamples to even spacing: *arc correction*. MiniDAQ writes the formula into the sinogram's
header and does not resample. It keeps bins up to the 120 mm field-of-view cut: 2 × 113 + 1 =
227 radial bins.

### Michelograms, span and SSRB

A scanner has many rings: 48 in MiniDAQ, 2.45 mm apart. A line between rings a ≠ b is oblique.
The *Michelogram* is a 48 × 48 table of counts by ring pair, with the direct planes on its
diagonal. A fully 3D sinogram keeps every pair: 2,304 sinograms of 192 × 227 bins, 402 MB at 4
bytes per bin.

Most reconstructions combine ring pairs, and *span* says how much: neighboring ring differences
form *segments*, and within one, pairs with the same a + b share a sinogram. A *maximum ring
difference* drops lines that are too oblique. The extreme is *single-slice rebinning* (SSRB): every
line goes to slice a + b, halfway between its rings, so 48 rings give 95 slices 1.225 mm apart.
SSRB blurs the axial position more the farther the source is from the axis (Daube-Witherspoon and
Muehllehner, 1987); better rebinning, such as Fourier rebinning, belongs to reconstruction (Chapter
28).

MiniDAQ's histogrammer does SSRB with a configurable maximum ring difference, and keeps the full
Michelogram, counted before the cut, so a reader can see what the cut removed. Figure
[](#fig-ch12-michelogram) shows both on eight rings.

```{.figure #fig-ch12-michelogram src="book/figures/tikz/ch12/michelogram.tex" caption="A Michelogram of 8 rings (MiniDAQ has 48), a maximum ring difference of 3, and single-slice rebinning: every line between rings a and b goes to slice a + b, the direct plane halfway between them." alt="Left, an 8 by 8 grid of ring a against ring b. The diagonal, the direct planes, is darkest; cells with a ring difference up to 3 are shaded lighter the more oblique they are; the corners beyond a difference of 3 are hatched as cut. Four cells on the anti-diagonal where a plus b equals 5 are outlined, and a note says SSRB puts them all into slice 5. Right, a side view of the eight rings with an oblique line from ring 1 to ring 4 and a dashed vertical line halfway between them, at slice 5." width="100%"}
```

### Time of flight

With a coincidence time resolution (CTR) of a few hundred picoseconds, the time difference τ = t~a~
− t~b~ places the annihilation c|τ|/2 from the line's midpoint, toward the endpoint whose photon
arrived first. With c = 0.3 mm/ps, 1 ps of τ is 0.15 mm, so MiniDAQ's 300 ps FWHM CTR is a 45 mm
uncertainty (Chapter 8). A TOF sinogram adds the TOF bin of τ as a third index.

Two details decide whether it is right. The sign of τ depends on which end is a, fixed by the
sinogram's convention, not the record's order: when `lor_bin` folds a line it swaps the ends,
and `a_is_lower` tells the histogrammer. And a delayed pair's time difference includes the delay,
which must be removed:

```{.cpp include="minidaq/src/processing/sinogram.cpp" snippet="locate"}
```

The bins are centered on τ = 0: bin = ⌊(2τ + n·w) / 2w⌋ for n bins of width w. The test
`TimeOfFlightBinsLocateTheAnnihilationAlongTheLor` places annihilations at random points on
random lines and checks each bin (SRS-SNO-004).

### A point source and a cylinder

Figure [](#fig-ch12-sinogram) shows two sinograms made end to end: `minidaq_sim --listmode` wrote
the files, `minidaq_listmode sino` histogrammed them. The point source at (40, −25) mm draws one
sinusoid of amplitude 47 mm. The cylinder fills a band as wide as its diameter, with scatters and
randoms outside it. Its Michelogram is darker in two corners: the 100 mm source in the 118 mm
scanner leaves the end rings' direct planes empty, while oblique lines between the ends cross it.

```{.figure #fig-ch12-sinogram src="book/figures/plots/ch12/sinogram.py" caption="Sinograms histogrammed from MiniDAQ list-mode files (`measurements/ch12/sinogram.py`). Left: 1 s of a 2 MBq point source at (40, −25) mm in air, one sinusoid. Middle: 2 s of 20 MBq in a uniform cylinder of radius 80 mm inside a water cylinder of radius 100 mm. The radial axis is labeled in millimeters because the bins are not evenly spaced. Right: the cylinder's Michelogram, prompts by the rings of the two crystals, on a log scale." alt="Three panels. Left, the sinogram of a point source: a single thin sinusoid over view angles from 0 to 180 degrees, swinging between about minus 47 and plus 47 mm. Middle, the sinogram of the water cylinder: a bright vertical band about 160 mm wide, with a faint background of scatters and randoms outside it. Right, the cylinder's Michelogram, 48 by 48 ring pairs on a log color scale, nearly uniform except for two darker corners where both rings are at the same end of the scanner." width="100%" inputs="measurements/ch12/sino"}
```

Fitting a point source's sinusoid gives back its position, and that is how MiniDAQ found a bias
in its own geometry. Points at 20, 47, 80 and 100 mm come back about 3.6% closer to the axis (100
mm at 96.6 mm; Exercise 12.2): a scale, not a shift. The histogrammer places lines at the
crystals' front faces, R = 150 mm, but photons interact 5.9 mm deep on average, for an effective
radius of about 156 mm. Real geometry files give an effective radius that includes the mean
depth of interaction (assumption: confirm with team what radius your reconstruction uses).
MiniDAQ records its front-face radius in the header, which keeps the bias visible.

### Why keep list mode at all?

MiniDAQ's SSRB sinogram is 95 × 192 × 227 bins of 4 bytes, 16.6 MB, whatever the counts. List
mode grows by 16 bytes per event, so it is larger beyond about a million coincidences: four
seconds of the cylinder. A ten-minute scan is 2.5 GB in list mode. Why keep the large form?
Because a sinogram has thrown away what nobody knew they would need:

- **Time.** Dynamic studies choose frames after the scan for kinetic modeling; motion correction
  needs to know when the patient moved.
- **Gates.** Cardiac and respiratory gating need event times and tags.
- **Energies and TOF.** A different energy window, an energy-based scatter estimate, or a finer
  TOF binning need event-level values.
- **Calibrations that change.** A crystal map or timing calibration found wrong last month can be
  reapplied to list mode, not to a sinogram made with it.
- **Reconstruction from list mode**, event by event (Chapter 29).

A sinogram is a *product* made for one reconstruction. List mode is the *measurement*; the DAQ
keeps it, and the analysis decides for how long.

::: box-mistakes
- **Folding the view at 180 degrees without flipping the sign of s.** Half the lines land on
  their mirror image.
- **Radial bins treated as evenly spaced.** Images stretch near the edge of the field of view.
  Write the positions or arc-correct, and say which in the header.
- **Delayed coincidences in the prompt sinogram.** The randoms are counted twice, once as data
  and once by the correction (Chapter 27).
- **A sinogram without its binning written down.** Span, maximum ring difference, arc
  correction, TOF bin width and the radius used are part of the data.
:::

### MiniDAQ's histogrammer

`processing::Histogrammer` bins coincidences into prompt and delayed SSRB sinograms, with
optional TOF bins, and counts what it could not bin: outside the field of view, beyond the
maximum ring difference, outside the TOF range, or with no angle. The core library does no I/O.
`minidaq_listmode sino` writes the sinograms as raw little-endian arrays with an Interfile-style
header that says what each axis means, which radius was used, and what each cut removed. The
keys are MiniDAQ's own: STIR and CASToR each define theirs, and a converter, not the DAQ, speaks
their dialect. The histogrammer bins 37 M coincidences per second on one core
(`measurements/ch12/bm_listmode.txt`).

## File formats for PET data

### A custom binary format

A format of one's own is fastest to write and easiest to make crash-safe. It is also a
commitment: documentation, versioning, tests and a reader for every language, for as long as
data in it exist. MDQ-L1's specification, two independent readers and fuzz target are the
minimum.

### HDF5

HDF5 is a container for scientific data: *groups* (like directories), *datasets* (typed
n-dimensional arrays, *chunked*, *extendable* and compressible) and *attributes* (small named
values). Python (h5py), MATLAB, ROOT and many tools read it. It offers what list mode lacks:
self-description, with events, configuration and calibration tables in one file. For the raw
stream, three properties need care:

- **Crash behavior.** A file whose writer dies with its metadata cache unflushed may be
  unreadable. The single-writer multiple-reader (SWMR) mode, since library version 1.10, is
  designed to prevent that; test the version and settings you would ship.
- **Throughput** depends on chunk size, compression and caches; measure it on the acquisition
  disk.
- **SOUP.** It is a large library, SOUP under IEC 62304 (Chapter 14), with its own anomaly list.

Many systems, MiniDAQ among them, write raw data in a simple format and convert to HDF5 for
analysis.

### Interfile

Interfile describes a raw binary array with a text header of `key := value` lines, beginning with
`!INTERFILE :=` (Todd-Pokropek and others, 1992): type, byte order, dimensions and spacing. It
prescribes no one meaning for PET projection data, so every package adds its own keys; STIR, for
example, has its own for segments, views and TOF. MiniDAQ uses its style for sinogram headers.

### The conventions of reconstruction packages

Two open-source packages define much of what reconstruction expects to read:

- **STIR** (Software for Tomographic Image Reconstruction) reads projection data with Interfile
  headers and list mode in several scanner formats. Its scanner description (rings, crystals,
  radius, depth of interaction) is the geometry a converter must match.
- **CASToR** (Customizable and Advanced Software for Tomographic Reconstruction) reads a text
  header (`.cdh`) and binary events (`.cdf`), list mode or histogram, with a geometry file or a
  lookup table of crystal positions. Its list-mode events carry a time in milliseconds and two
  crystal indices, optionally with correction factors and a TOF value (see your version's user
  guide).

PETSIRD, from the Emission Tomography Standardization Initiative, is a standard rather than a
package: it defines list-mode events and scanner geometry once for all tools (check its current
status). A DAQ that writes its own format and converts keeps its acquisition path stable while
the conventions evolve. Writing one directly inherits every field it fixes: CASToR's milliseconds
would lose the picosecond timing, and none carries the configuration as MiniDAQ needs it.

### What MiniDAQ chose

ADR 0012 records the decision: MiniDAQ writes its own format (MDQ-L1, MDQ-L2 since 3.0), and
converters produce everything else, the sinograms today, HDF5, STIR or PETSIRD when needed. It
supersedes ADR 0007, which deferred the choice. Its costs: the format is MiniDAQ's to maintain,
its CRC protects against accidents, not tampering, and durability depends on an fsync policy the
site must choose.

## Data integrity and crash safety

### What can go wrong

Between the sorter and a file opened months later, the data can be damaged in many ways:

- **Bit flips**, in RAM, the disk, the medium or a copy: rare per bit, certain over petabytes.
- **Torn writes.** A crash ends a write partway, and the file ends in half a block.
- **Lost writes.** A power loss discards what the page cache had accepted, up to gigabytes.
- **Lies about durability.** A disk cache that ignores flush requests, or a host-cached virtual
  disk. Ask the vendor how its write cache behaves on power loss.
- **A full disk** at hour three of a four-hour run.
- **Lost errors.** Linux reports a failed write-back to the next fsync. In 2018 the PostgreSQL
  developers found that the kernel could then mark the pages clean, so a second fsync reported
  success for data never written. An fsync error is a fault, never something to retry.

CRCs detect bit flips and torn writes. Durable ordering limits what a power loss takes. Faults
stop a run that cannot store its data, and the run record says what happened.

### CRC-32

A cyclic redundancy check stores the remainder of the data, as a polynomial over GF(2), divided
by a generator. MDQ-L1 uses the CRC-32 of Ethernet, zlib and PNG: generator 0x04C11DB7, least
significant bit first (the reversed constant 0xEDB88320), initial value and final XOR
0xFFFFFFFF. The CRC of `123456789` is 0xCBF43926, the check value every implementation must
reproduce, and MiniDAQ's first test (SRS-LMF-001).

It detects every burst of up to 32 bits and every one- or two-bit error in messages up to about
2^32^ bits. Three-bit errors are all detected only up to 91,607 bits, so a 64 KiB block keeps the
two-bit guarantee but not the three-bit one (Koopman, 2002). Other damage gets through with
probability about 2^−32^. Exercise 12.4 checks these properties using the CRC's linearity.

A CRC is computed byte by byte with one 256-entry table, or eight bytes at a time with eight
tables, a method called *slicing-by-8*:

```{.cpp include="minidaq/src/core/crc32.cpp" snippet="update"}
```

On the book's VM the byte-at-a-time loop runs at 364 MiB/s and slicing-by-8 at 2.07 GiB/s, 5.8
times faster (`measurements/ch12/bm_listmode.txt`): about 7 ns of the 20 ns that encoding a
record takes. Encoding with both CRCs runs at 49 M records per second, reading and decoding at
81 M: integrity is cheap enough to keep everywhere.

### Detecting and surviving damage

If a block's header is intact and only its payload CRC fails, the reader trusts the record
count, skips exactly that block and counts its records as lost. If the header is damaged, the
reader searches forward for the next `MDQB` with a correct header CRC; the 32-bit CRC makes a
false match about as unlikely as a missed corruption. Sequence numbers reveal blocks that
vanished. `OneCorruptByteCostsOneBlockAndNothingElse` flips a bit at 400 random places and
checks each time that only that block is lost (SRS-LMF-006).

A CRC protects against accidents, not people: with four free bytes an editor can make it any
value, which Exercise 12.4 does. A file that must be shown unchanged needs a keyed MAC or a
signature (Chapter 17). Since release 1.3.0 MiniDAQ can sign each run's record with the SHA-256
of every file (Chapter 25).

### The write path: page cache, fsync and rename

When `write()` returns, the data are in the kernel's page cache. A process crash loses nothing
`write()` accepted, but a power loss can lose everything not yet written back. `fsync()` waits
until a file's data and metadata are on stable storage: the only way to know, and slow.

A new file's *name* is metadata of its directory, which needs its own fsync (fsync(2) says so).
A rename is atomic on the common Linux file systems: after a crash, a file has its old name or
its new one. Pillai and others (2014) catalog where file systems differ; test the one you deploy
on.

The sink combines these into one rule: *a file whose name ends in `.mdql` is complete.* It writes
`.mdql.part`, and after the closing block calls fsync, closes, renames without replacing, and
calls fsync on the directory before the next file. The file operations sit behind a small
interface, so tests can substitute an in-memory disk that records every call and fails on
demand:

```{.cpp include="minidaq/include/minidaq/control/file_ops.hpp" snippet="fileops"}
```

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="finish_file"}
```

`rename_no_replace` uses `renameat2` with `RENAME_NOREPLACE`, or `link` then `unlink`, so an
existing complete file is never overwritten. `MakesEachFileDurableBeforeItsFinalName` checks the
order of the calls for each fsync policy (SRS-OUT-003). Figure [](#fig-ch12-durable) shows what a
crash at each step leaves behind.

```{.figure #fig-ch12-durable src="book/figures/tikz/ch12/durable.tex" caption="The sink's write path and what a power loss at each step leaves: a .part file before the file's fsync, durable data under either name between the fsync and the directory's fsync, and a complete .mdql file after it." alt="A row of steps joined by arrows: write blocks to run.mdql.part, closing block, fsync of the file, close, rename without replacing, fsync of the directory, next file. Braces under the row say what a power loss leaves: before the file's fsync, a .part file whose last blocks may be missing or damaged; between that fsync and the directory's, durable data whose name may still be .part; after, a complete run.mdql. Above: the rule, a file whose name ends in .mdql is complete." width="100%"}
```

### The sink: two threads and a pool

If the pipeline's writer thread (Chapter 3) waited for the disk, every fsync would stall the
pipeline. So `ListModeSink` splits the work: the writer thread only encodes, into block buffers
from a fixed pool, and the sink's own I/O thread writes them, calls fsync as the policy says, and
returns the buffers:

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="submit"}
```

Three properties follow:

- **Backpressure, not loss.** When the disk is slower than the data, `write()` waits for a buffer,
  the queues fill, and only the source decides what to drop (Chapter 3). A healthy sink never
  drops a coincidence, and counts every wait (SRS-OUT-006).
- **Bounded staleness.** A block is handed off at most `max_block_delay` (100 ms) after its first
  record (SRS-OUT-007). A process crash loses at most the blocks the 4 MiB pool holds.
- **No allocation per block.** 64 buffers of 64 KiB, 4 MiB in all, are allocated once.

A failed write, fsync, close or rename faults the sink, the service stops the run (SRS-OUT-005),
and the file keeps its `.part` name. Later blocks are counted as dropped while their buffers
return to the pool, so nothing hangs. `close()` at the end of a run flushes, writes the closing
block and makes everything durable; a run whose data did not reach stable storage ends in a
fault, not a clean stop (SRS-CTL-013).

### The fsync policy

The fsync policy trades speed against what a power loss can take:

- **`none`.** The page cache decides: up to 20% of RAM at risk on this VM (`dirty_ratio`).
- **`close`** (the default). One fsync per file, before the rename. A power loss can take the
  current file, up to 1 GiB, but never a file with the `.mdql` name.
- **`interval`.** Also an fsync every `fsync_every_blocks` blocks: 16 MiB at risk with the
  default of 256.

`writer_throughput` feeds the real sink with synthetic coincidences on the real disk and reports
the rate, fsyncs and waits (`measurements/ch12/writer.py`). Figure [](#fig-ch12-writer) shows the
medians on the book's VM.

```{.figure #fig-ch12-writer src="book/figures/plots/ch12/writer.py" caption="List-mode writer throughput per fsync policy on the book's VM: short runs of 320 MB, which the page cache absorbs, and long runs of 3.2 GB, more than the kernel lets stay dirty. The dashed line is the sorter's output at its own limit." alt="Grouped bars of million coincidences per second for seven fsync policies. Short runs reach 38 without fsync, 24 with one fsync at close, and 23 to 37 with interval policies. Long runs reach 29 without fsync and 18.6 to 20.5 with every policy that calls fsync. A dashed horizontal line at 2.7 million, the sorter at its limit, lies far below every bar." width="100%" inputs="measurements/ch12/writer.txt"}
```

The short runs measure the page cache. Without fsync the sink writes 38 M coincidences per
second, 609 MB/s: the encoder plus a memory copy. With one fsync at the end, 24 M: the fsync of
320 MB takes 285 ms. Frequent fsyncs (every 64 or 16 blocks) reach 36 M, because each is small
and overlaps with encoding.

The long runs measure the disk: 18.6 to 20.5 M coincidences per second with any fsync policy,
about 300 MB/s. Without fsync, 29 M only because part of the run is still cached when the clock
stops. `dd` with one fsync agrees: 278 MB/s on the first run. (The second reached 1.4 GB/s, which
suggests the host caches the virtual disk; measure real hardware on its own.) With fsync every 16
blocks, the slowest fsync took 75 ms, and the writer waited for a buffer about 16,500 times per
run, with nothing lost.

Against the sorter's 2.7 M per second, the slowest policy leaves a margin of seven, so an
`interval` policy that bounds the loss to a few megabytes costs nothing that matters. Repeat the
measurement on the acquisition PC's disk, with a run longer than its page cache.

### Crash tests and recovery

`measurements/ch12/crash.py` kills the writer with SIGKILL after a random 0.2 to 2 s and reads
every file with the independent Python reader. In 20 of 20 trials every completed file was
intact, there was at most one `.part` file, and the files held exactly the first N coincidences,
with no gap and no duplicate. In 7 of the 20 the `.part` file ended in a truncated block: a kill
can cut a large `write()` short, so a torn tail is not a corner case.

SIGKILL ends the process, not the machine: what reached `write()` still reaches the disk. A power
loss needs a power-cut rig or a block-layer fault injector such as dm-log-writes. Until that test
exists, the claim holds for process crashes, and durability under power loss rests on the fsync
policy and the file system's documented behavior.

Exercise 12.5 writes the recovery tool: it cuts the partial file after its last intact block,
appends a closing block and renames it. It refuses what a crash alone cannot produce, a missing
segment, two partial files or a damaged complete file; those need a person.

### The run record

Some facts exist only at the end of a run: packets lost on the link (Chapter 9), singles each
stage dropped, the duration. So the sink stores a *run record*, `<prefix>-<run>.run.json`, next
to the segments, made durable like a segment. It holds the file list, the sink's counters and
the service's final status: configuration, link counters and every stage's counts (SRS-OUT-010).

```{.cpp include="minidaq/src/control/listmode_sink.cpp" snippet="run_record"}
```

With the header, the run record lets an analysis or complaint investigation tell a clean run from
one with losses, without the DAQ's logs; a missing run record means a crash or a fault. With a
signing key it also lists each file's size and SHA-256 and is signed (Chapter 25). `minidaq_sim`
uses it to store the truth behind simulated data: activity, seed, and the numbers of trues,
scatters and randoms.

::: box-mistakes
- **Renaming before fsync.** After a power loss, the complete-looking name can point to an empty
  or partial file.
- **Measuring the writer with runs that fit in the page cache.** The result is the speed of
  memory. Use runs longer than the kernel's dirty limit.
:::

## DICOM and the patient-data boundary

### DICOM for PET

Hospitals exchange images in DICOM (Chapter 35). The *PET Image* IOD (and the newer *Enhanced PET
Image* IOD) of PS3.3 has attributes that depend on data only the DAQ has:

- **Timing.** Acquisition date and time, frame reference time and actual frame duration
  (0018,1242). Decay correction (0054,1102) states the reference time, the decay factor
  (0054,1321) the correction applied.
- **The radiopharmaceutical.** The radiopharmaceutical information sequence (0054,0016) holds the
  radionuclide, its half-life (0018,1075), the injected dose (0018,1074) and the injection time
  (0018,1072).
- **Units and corrections.** Units (0054,1001), such as BQML, and *Corrected Image* (0028,0051):
  decay, attenuation, scatter, randoms, normalization, dead time.

The standardized uptake value (SUV) combines the activity concentration with the patient's weight
(0010,1030), the dose and the injection time, decay corrected, so an error in the DAQ's times
reaches every SUV. MiniDAQ records `created_utc` from the DAQ computer's clock when the sink
opens. A production system must also tie the acquisition clock to UTC, for example with a
time-mark tag at a known UTC time (assumption: confirm with team how your scanner does it).

### Where raw data fits

DICOM's *Raw Data* IOD carries manufacturer-defined content, and vendors use it, or private
attributes, to archive list-mode data next to the images (ask how your scanner does). Most raw
data never leave the scanner's storage: reconstruction sends DICOM images to the PACS, and the
site decides how long raw data are kept.

### The boundary

The workflow software links a list-mode file to a patient from the modality worklist. MDQ-L1
deliberately holds no patient identity: the link from run to patient lives in one place that can
be protected, audited and erased. This is the *patient-data boundary*. Raw data outside it can
go to a physicist's workstation, a bug report or a new reconstruction without disclosing health
data. The DICOM images inside it are personal health data under the GDPR and similar laws,
protected by Chapter 17's controls.

So raw data must not leak identity by the back door: no patient name in a file name or a
free-text description (assumption: confirm with team what your scanner's configuration
descriptions may contain). And simulated data must never pass for measured data: MDQ-L1's
metadata has a `simulated` flag, true for the synthetic source and `minidaq_sim`. Figure
[](#fig-ch12-boundary) draws the boundary.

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

- List mode stores every coincidence with its time; a sinogram is a product for one
  reconstruction and cannot be split, gated or rebinned afterwards.
- MDQ-L1: 16 bytes per record, a 64-bit base time per block, settings in the header, a version
  checked first, and a CRC-32 per block header and payload (7 ns of the 20 ns per record).
- A sinogram indexes lines by angle and distance, with uneven radial positions, SSRB, the
  Michelogram, and TOF bins in the sinogram's endpoint convention.
- Durability is an order: data, fsync, close, rename, directory fsync; an fsync error is a fault.
  The sink pushes back instead of dropping, at about 19 M coincidences per second with fsync.
- Raw files carry no patient identity; the run record and the `simulated` flag make every run
  traceable.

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
