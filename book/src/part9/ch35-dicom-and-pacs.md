# DICOM and PACS: getting the image to the hospital {#ch35}

::: box-why
A PET scan's send is cut halfway by an archive restart. The technologist presses "send again"; the
export gives every send fresh identifiers, so the archive holds two series: one with 112 of its 220
slices, one complete. The radiologist's viewer opens the first, without a small lesion in the lower
slices. A DICOM export can also file an image under the wrong patient, flip left and right, or zero
every value while the image looks right. This chapter writes it byte by byte, each mistake failing a
test.
:::

**Before you start.** Chapter 12 (the list-mode file and its run record) and Chapter 15 (hazards
and risk controls). Chapters 28 and 30 (the reconstructed image and its figures of merit). Chapter
33 (the chain end to end), whose phantom image this chapter exports. Some Python and numpy. Reading:
about 3 hours. Exercises: 7 hours. Milestone: 3 hours. If time is short, do Exercise 35.2.

## What leaves the scanner, and where it goes

DICOM (Digital Imaging and Communications in Medicine) is a free NEMA standard in many parts.
This chapter uses four things it defines:

- **Information objects** (part 3). An Information Object Definition (IOD) says what a kind of
  object holds. It is made of **modules**, groups of attributes such as Patient or Image Plane.
- **Encodings** (parts 5 and 6). A data set is a list of data elements; transfer syntaxes fix the
  byte order and whether the value representation (VR) is written.
- **Services** (parts 4 and 7). A **SOP class** (service-object pair) is a service applied to an
  IOD: "PET Image Storage", UID 1.2.840.10008.5.1.4.1.1.128, is C-STORE of a PET image, and
  Verification is C-ECHO.
- **Files and the network.** A DICOM file (part 10) and the protocol over TCP (part 8).

Part 2 asks every product to publish a **conformance statement**: which SOP classes it supports, in
which role, with which transfer syntaxes. A hospital's integration engineer reads it first.

Three systems surround the scanner. A radiology information system (RIS) schedules the exam. A
**picture archive and communication system** (PACS) stores and serves the images. Often a
**modality worklist** server gives the console the scheduled patients, so nobody types a patient ID
twice. IHE profiles
such as Scheduled Workflow describe how they work together.

This chapter's export does the last step. It takes the image, the identifiers from the worklist
(the **order**) and the acquisition's facts, and sends a series to the archive. The code is
`tools/dicom` with its command `tools/pacs.py`, a tool outside MiniDAQ's product; in a scanner it
belongs to the console.

Records: TL-44, SRS-DCM-001 to SRS-DCM-007, CR-0022, ADR 0030.

Figure [](#fig-ch35-flow) shows the path this chapter builds.

```{.figure #fig-ch35-flow src="book/figures/tikz/ch35/flow.tex" caption="What leaves the scanner and where it goes. The order comes in through the worklist; the series goes out through an outbox to the archive, which serves it to the viewers." alt="The RIS feeds the modality worklist, which the console queries with C-FIND for the patient and study. The console passes them to the reconstruction, then the DICOM export makes a PET Image series, the outbox holds it in pending, sent and failed with a journal, and C-STORE sends it to the PACS archive, which serves viewers that fuse it with CT. A note says patient and study come from the order unchanged." width="100%"}
```

## A data set, byte by byte

A **data element** is a tag, a value representation, a length and a value. The tag is two 16-bit
numbers, written (0010,0020) for Patient ID. The VR says what kind of value it is. PN is a person's
name, LO a long string, UI a unique identifier and DS a decimal as text. US is an unsigned 16-bit
integer, SQ a sequence and OW 16-bit words, and there are 27 more. The package's dictionary holds its tags:

```{.python include="tools/dicom/dictionary.py" snippet="dictionary"}
```

A **transfer syntax** fixes how elements become bytes. The export writes Explicit VR Little Endian
(UID 1.2.840.10008.1.2.1), where each element carries its VR. Its two header forms are the first
thing a hand-written encoder gets wrong:

```{.python include="tools/dicom/encode.py" snippet="encode_element"}
```

Most VRs get a 2-byte length; the long ones (OB, OW, SQ, UN, UT and a few others) get two reserved
bytes and a 4-byte length. Implicit VR Little Endian, the default and the syntax of every DIMSE
command, writes no VR, so a reader with an unknown tag cannot tell a string from a number.

Figure [](#fig-ch35-element) shows one element of each form.

```{.figure #fig-ch35-element src="book/figures/tikz/ch35/element.tex" caption="Two data elements in Explicit VR Little Endian, byte by byte: a person name with a 2-byte length, and the pixel data with two reserved bytes and a 4-byte length." alt="Two rows of hexadecimal bytes. Patient Name: 10 00 10 00 for the tag, 50 4E for PN, 10 00 for a length of 16, then the 16 bytes of MINIDAQ caret PHANTOM and a space. Pixel Data: E0 7F 10 00 for the tag, 4F 57 for OW, 00 00 reserved, 00 80 00 00 for a length of 32,768, then the pixels. A note explains the little-endian order." width="100%"}
```

The writer enforces three rules on every value:

- **Even length.** A UID is padded with a zero byte, other text with a space, binary with a zero.
- **Ascending order.** Elements ascend by tag; streaming readers rely on it.
- **Limits per VR.** A short string (SH) holds 16 characters, a long string 64, a UID 64. A code
  string (CS) holds 16 capitals, digits, spaces and underscores; a person name 64 per component
  group. A backslash separates values, so it cannot appear inside one.

The writer refuses a value that breaks a rule; it never truncates. An accession number of 17
characters cut to 16 is another accession number, and the archive files the series under it. Names
are written in ISO_IR 192 (UTF-8), declared in Specific Character Set (0008,0005).

A **Decimal String** (DS) is at most 16 characters, and a reader reads that text, not the number in
your program:

```{.python include="tools/dicom/encode.py" snippet="format_ds"}
```

It tries `%.16g`, then fewer digits until the text fits: 15 significant digits for a number such as
3.14159265358979, and at least 10 when leading zeros, a sign or a two-digit exponent take room
(`-1.234567891e-09` is 16 characters). Quick exporters write
`f"{x:.6f}"`. The phantom image of Chapter 33 has a rescale slope of 1.43e-7; six decimals write
`0.000000`, and a viewer shows every pixel as zero (Exercise 35.1).

A **DICOM file** wraps one data set:

```{.python include="tools/dicom/encode.py" snippet="write_file"}
```

It starts with a 128-byte preamble and `DICM`, then the file meta information (group 0002, always
Explicit VR Little Endian), which names the SOP class, the instance and the transfer syntax. A file
without `DICM` at byte 128 is not a DICOM file.

The package's reader is as strict as the writer (SRS-DCM-001). It refuses odd lengths, lengths past
its input, elements out of order, nesting deeper than eight sequences, and unknown transfer
syntaxes. Its bytes come from the network: a length field of four billion is a test case.

## The PET Image object

The PET Image IOD (part 3, section A.21) lists its modules. The mandatory ones are Patient,
General Study, General Series, PET Series, PET Isotope, NM/PET Patient Orientation, Frame of
Reference, General Equipment, General Acquisition, General Image, Image Plane, Image Pixel, PET
Image and SOP Common. Each attribute has a **type**. Type 1 is present with a value, type 2 is
present but possibly empty, and type 3 is optional; 1C and 2C are type 1 or 2 under a condition.
The export's writer and its
check of a series use the same lists:

```{.python include="tools/dicom/pet.py" snippet="required"}
```

A few attributes carry the image's meaning. Each is a decision to make with the physicists:

- **Units** (0054,1001). `BQML` (Bq/mL) for an image calibrated to activity concentration. MiniDAQ
  has no dose calibration, so it writes `PROPCNTS`, a defined term of the PET Series module. A
  viewer computes a standardized uptake value from `BQML`, the injected dose and the patient's
  weight; writing `BQML` for an uncalibrated image would give a wrong one.
- **Corrected Image** (0028,0051). `NORM`, `ATTN`, `SCAT`, `RAN`, `DECY` and others; Chapter 33's
  phantom has no scatter correction, and the attribute says so.
- **Decay Correction** (0054,1102). The export writes `START` or `NONE`; the standard also defines
  `ADMIN`, for a correction to the injection time. The export refuses `START` without `DECY`
  among the corrections, and the reverse.
- **Series Type** (0054,1000). `STATIC\IMAGE` here: one reconstructed frame.
- **Frame Reference Time** (0054,1300) and the **decay factor**. The frame reference time is an
  offset in milliseconds from the series time. The export writes the time at which the activity
  equals its mean over the frame, ln(λT/(1 − e^−λT^))/λ, a little before the frame's middle. With
  decay correction, the Decay Factor (0054,1321) is λT/(1 − e^−λT^). For a frame one half-life
  long that is 2 ln 2, about 1.386, which the tests check.
- **The radiopharmaceutical.** Fluorine-18 is SNOMED CT 77004003, scheme `SCT`, meaning
  `^18^Fluorine`, with its half-life (6586.2 s) and positron fraction (0.9686, the DDEP value; NNDC
  gives 0.9673). They must match the table the dose calibrator and decay correction share.
- **Times.** A TM of 093000 is half past nine where the scanner is, with no time zone. The export
  accepts a start time only with a UTC offset and writes Timezone Offset From UTC (0008,0201).
  Without it, a series acquired the night the clocks change is decay corrected one hour wrong.

The patient's orientation is coded too, as SNOMED CT codes the tests compare with pydicom's
dictionary.

## Pixel values: 16-bit storage and the rescale slope

The PET Image IOD stores 16-bit integers, and a rescale slope (intercept zero for PET) maps them to
values. The export gives every slice its own slope:

```{.python include="tools/dicom/pet.py" snippet="quantize"}
```

Those lines make three choices (SRS-DCM-003):

- **A slope per slice.** Take a 47-slice volume from the phantom image with one slice ten times
  hotter. With a slope per slice, the median relative error inside the object is 1.8e-5 everywhere;
  with one slope for the volume it is 2.4e-4 in the cold slices, 14 times larger
  (`measurements/ch35/dicom.txt`, section 2).
- **Signed when needed.** A filtered backprojection has negative values, which wrap to hot spots in
  unsigned pixels. The export writes Pixel Representation 1 for such a slice, 0 otherwise.
- **The slope as written.** Values are divided by `float(slope_text)`, the number a reader will
  parse. The two differ by less than 5e-10, but the rule makes "every value comes back within half a
  slope" true for every slope, not just the tested ones. On the phantom image the largest error is
  0.4999 of a slope, 7.6e-6 of the maximum (section 2).

A NaN or an infinity has no 16-bit representation; the export refuses the image.

## Where the pixel is

Three attributes place a slice in the patient:

- Image Position (Patient): the position of the center of the first pixel;
- Image Orientation (Patient): the direction cosines of a row and of a column;
- Pixel Spacing: the distance between rows, then between columns.

They are in the **patient coordinate system**, in millimeters: x to the patient's left, y
posterior, z to the head, often called LPS. A viewer uses them to orient, measure and fuse with CT.

The reconstruction's image is in MiniDAQ's gantry frame: x to the right seen from the front, y up,
z into the gantry. Between the two is the patient's position on the bed, which the console knows:

```{.python include="tools/dicom/pet.py" snippet="geometry"}
```

For a patient on their back, head first (HFS), gantry (x, y, z) is LPS (x, −y, z); feet first
(FFS), it is (−x, −y, −z). The export writes the rows top down, so the column direction points
posterior, as viewers expect of an axial slice.

Any other patient position is refused (SRS-DCM-004). A prone patient needs the gantry frame and the
bed's direction confirmed by the people who built them (ask your team for the gantry
frame of your scanner and the positions it supports).

The tests place one hot pixel at gantry x = +19 mm and y = +29 mm in the third slice. They require
it at LPS (19, −29, z) for HFS and at (−19, −29, −z) for FFS, computed from the three attributes as
a viewer does. On the phantom image the cylinder's centroid comes out at (0.12, −0.30, 0) mm, within a
sixth of a pixel of the axis (section 4). A centered object would hide a sign error, and square
pixels would hide the order of Pixel Spacing (rows first), so Exercise 35.2 adds pixels that are not square.

Figure [](#fig-ch35-coords) draws the three frames side by side.

```{.figure #fig-ch35-coords src="book/figures/tikz/ch35/coords.tex" caption="Where the pixel is. The reconstruction's gantry frame, the patient's LPS frame for a patient on their back, head first, and the slice as written, with the first pixel's position and the row and column directions." alt="Left, the gantry seen from the front with x to the right, y up and z into the gantry. Middle, a patient lying supine with x to the patient's left, y posterior and z toward the head. Right, a 4 by 4 grid with a dot at the top-left pixel's center, labelled Image Position, an arrow along the row (1, 0, 0), an arrow down the column (0, 1, 0), and a 2 mm spacing." width="100%"}
```

## Identifiers: which patient, which study, which object

The archive files an object by four levels of identifiers:

- the patient (Patient ID);
- the study (Study Instance UID and the accession number);
- the series (Series Instance UID);
- the instance (SOP Instance UID).

**The patient and the study come from the order, unchanged** (SRS-DCM-005). The export never
invents, reuses, defaults or edits them. It refuses an order without a patient ID or name, an
invalid study UID or birth date, and a time without a UTC offset, and checks that every instance
carries the same identifiers. An order can still name the wrong patient; the risk file says which
controls outside the software cover that (H-15).

**The other identifiers are UIDs**: at most 64 digits and dots, globally unique. The root 2.25 lets
anyone make one from a UUID as a decimal number (ITU-T X.667), 44 characters at most. The usual way
is a random UUID for every new object. The export derives them instead:

```{.python include="tools/dicom/uid.py" snippet="derived"}
```

The series UID comes from the study UID and a SHA-256 digest of the image and all its metadata.
Each instance UID comes from the series UID and the slice. The same image gives the same UIDs on any
machine, and any change, even one pixel, gives different ones.

That is what the opening lacked: a series sent again is the same series. An archive keeps,
replaces or refuses an instance it already has, by site setting, but never adds a second series. A
new reconstruction is a new series and never replaces the old one.

Figure [](#fig-ch35-hierarchy) shows the four levels and where each identifier comes from.

```{.figure #fig-ch35-hierarchy src="book/figures/tikz/ch35/hierarchy.tex" caption="The identifiers of an object. Patient and study come from the order unchanged; the series and instance UIDs are derived from the study, the image and its metadata." alt="A tree: patient with ID, name and birth date; study with Study Instance UID and accession; series with Series Instance UID; and instances for slices 0, 1, 2 and so on to 46. Notes say the top two come from the order and are never invented or edited, the lower ones are derived as 2.25 and a digest, and that the same image sent again is the same series." width="75%"}
```

## Sending: associations and C-STORE

Before any service, the two sides make an **association**. The sender, the service class user
(SCU), sends an A-ASSOCIATE-RQ. It carries both AE titles (application entity titles, up to 16
characters) and its **presentation contexts**: for each SOP class, the transfer syntaxes it can
send. The
archive, the service class provider (SCP), answers A-ASSOCIATE-AC, accepting or refusing each
context and giving its maximum PDU length, or A-ASSOCIATE-RJ with a reason. Protocol headers are
big-endian; the data sets inside are little-endian. `associate` in `tools/dicom/net.py` connects,
then reads the answer:

```{.python include="tools/dicom/net.py" from="sock.sendall(associate_rq(" to="no presentation context accepted"}
```

The export proposes PET Image Storage and Verification, each with both Little Endian syntaxes, and
sets a time limit on every read, so a silent archive cannot hang the console.

A DIMSE message is a **command set** (group 0000, always Implicit VR Little Endian; C-STORE-RQ is
0x0001) and, for C-STORE, the data set. Both travel in P-DATA-TF PDUs, cut into fragments that fit
the archive's maximum:

```{.python include="tools/dicom/net.py" snippet="fragments"}
```

Each fragment's control byte says whether it is a command or a data set (bit 0) and whether it is the last fragment (bit 1).
Reassembling them is the harder half of the protocol (Exercise 35.3).

Figure [](#fig-ch35-association) puts the exchange in order.

```{.figure #fig-ch35-association src="book/figures/tikz/ch35/association.tex" caption="An association and one C-STORE. The data set travels in fragments after its command, and only the C-STORE-RSP's status says the instance is stored." alt="A sequence diagram between the export and the archive: A-ASSOCIATE-RQ with AE titles and presentation contexts; A-ASSOCIATE-AC with the accepted contexts and max PDU; P-DATA-TF with the C-STORE-RQ command; three P-DATA-TF fragments of the data set, the last with its last bit set; C-STORE-RSP with status 0x0000; A-RELEASE-RQ and A-RELEASE-RP." width="75%"}
```

`store` sends the command, then the data set, and returns the status of the answer that names the
same instance:

```{.python include="tools/dicom/net.py" snippet="store"}
```

The archive answers with a C-STORE-RSP. Its status is the only statement about the instance that
counts:

```{.python include="tools/dicom/net.py" snippet="status"}
```

- **Success** is 0x0000.
- **A warning**, such as 0xB000 (coercion of data elements), means the instance was stored but changed. The export
  counts it as sent and journals the status.
- **0xA7xx** means out of resources; retry later.
- **Any other failure** will fail again: 0xA9xx, the data set does not match the SOP class; 0xCxxx,
  the archive cannot understand it.

The first version took 2.07 s to send the 47 slices on loopback, 44 ms per instance (section 5,
maximum PDU 16 KiB). The command and data set went out in small writes; Nagle's algorithm held the
last segment until the previous one was acknowledged, and the receiver delayed its acknowledgment up
to 40 ms. With TCP_NODELAY the series takes 58 to 66 ms, 36 times less; pynetdicom's archive takes
158 to 171 ms. The association's test now checks the option.

Figure [](#fig-ch35-send) shows every configuration of the measurement.

```{.figure #fig-ch35-send src="book/figures/plots/ch35/send.py" caption="Sending the 47-slice series over loopback. The maximum PDU length hardly matters; leaving TCP_NODELAY off costs 36 times the time, because Nagle's algorithm and the delayed acknowledgment wait for each other." alt="A dot plot on a log time axis. The test archive takes 58 to 66 ms at PDU lengths of 4,096, 16,384, 65,536 and none; pynetdicom takes 158 to 171 ms; the test archive at 16,384 without TCP_NODELAY takes 2,072 ms." width="90%" inputs="measurements/ch35/dicom.txt"}
```

## An outbox, not a send

A failed send is normal operation. What must never happen is that an instance is reported sent, or
deleted, before the archive said it stored it. So the export sends from an **outbox**. The inner
loop of `send` in `tools/dicom/outbox.py`, one association per series around it:

```{.python include="tools/dicom/outbox.py" from="for path in files:" to="_move(path, dirs, action)"}
```

The outbox is three directories and a journal, and the export moves every instance through them:

::: {.box-steps #steps-ch35 title="On the job: send a series through an outbox"}
1. Put an instance in `pending/` only once the series has passed its checks.
2. Move it to `sent/` only after a success or warning status.
3. Leave it in `pending/` after a transient failure, a timeout, an abort or a network error.
4. Move it to `failed/` after any other failure, for a person to look at, because sending it again
   will fail again.
5. Append every attempt as a line to `journal.jsonl`, and never rewrite it (SRS-DCM-007). The
   journal answers why the series arrived on Monday at 07:12 and not on Friday.
:::

The measurement aborts the association after 20 of 47 instances; 27 stay pending. The console
exports the same image again and the outbox sends all 47. The archive ends with 47 instances, not
67, because the UIDs were the same. The journal holds 68 lines: 20 stores, the abort, and 47 stores
(section 6).

A success status says the archive accepted the instance, not that it will keep it. That is DICOM's
Storage Commitment service, which a scanner that deletes local copies relies on. The export does not
implement it, and the risk file says so.

Figure [](#fig-ch35-outbox) draws the three directories as states.

```{.figure #fig-ch35-outbox src="book/figures/tikz/ch35/outbox.tex" caption="The outbox's states. An instance moves to sent only on a success or warning status; a transient failure leaves it pending; any other failure moves it to failed for a person to look at." alt="A series written and checked enters pending. From pending, 0x0000 or a warning leads to sent; any other failure leads to failed, for a person; a loop on pending says timeout, abort or 0xA7xx stays and is retried. A journal box records one line per attempt. A note gives the measurement: aborted after 20 of 47, exported again, all 47 sent, and the archive holds 47." width="70%"}
```

## Checking against someone else

An encoder and a decoder written from the same misreading of the standard agree perfectly. So the
tests use two implementations the export does not, approved as test-only tools (TL-45): **pydicom**
reads every file and compares every attribute, and **pynetdicom** is both an archive and a sender.
They also check every tag's keyword and VR and every code against pydicom's dictionaries. In CI's
job python these tests cannot be skipped.

Two findings belong here. The export's first writer put a sequence item's tag as one 32-bit integer,
`00 E0 FE FF` instead of `FE FF 00 E0`. pydicom read it without a warning; the strict reader refused
it. An independent reader is lenient by design, so independence finds disagreements, not every
violation, and the strict reader stays (section 7). An IOD validator such as D. Clunie's dciodvfy
checks more; a product would run one.

The lock file's audit (`tools/lock_audit.py`, TL-39) refused the first pin, pydicom 3.0.1: a
path traversal through a crafted DICOMDIR (CVE-2026-32711). The tests read no DICOMDIRs; the lock
file holds 3.0.2 anyway, because a test-only dependency still runs on developers' machines and in
CI.

Agreement shows two implementations read the standard alike, not that your hospital's archive will.
A product is tested against the archives and viewers it will meet, at IHE connectathons and the
first sites.

::: box-mistakes
- **Rows bottom up with an orientation that says top down.** The image is mirrored in the patient
  and still looks plausible.
- **Treating "the association closed" as "stored".** Only the archive's status for each instance
  says that.
:::

::: box-regulated
- **Classification.** In a scanner the export is software of the medical device. A series filed
  under the wrong patient is a serious hazard (H-15, preliminary hazard HZ-5), which makes the
  item class C under IEC 62304 unless a control outside the software is credited, such as the
  archive's reconciliation of unmatched studies (ask your team and Chapter 14's
  rules).
- **Risk controls.** H-15 to H-17 with RC-47 to RC-51: identifiers from the order only, UIDs
  derived from the content, values within half a slope, every pixel in its place for each
  supported position, and an outbox that keeps every instance until the archive has stored it.
- **Interfaces and conformance.** The DICOM conformance statement (part 2) is part of the
  product's documentation; the SOP classes and syntaxes it lists are the export's interface
  requirements.
- **Personal data and cybersecurity.** The export carries the patient's identity; MiniDAQ's own
  data does not. The threat model records the export as a gap (version 10): plain TCP, an archive
  identified only by its address and AE title, an outbox in its user's files. A product needs its
  own threat model and, under IEC 81001-5-1 and the security guidance of its markets, a reason for
  each of those choices.
- **SOUP and tools.** pydicom and pynetdicom are test tools (TL-45), pinned and audited; a product
  that used a DICOM toolkit in its export would list it as SOUP with its anomaly list.
- **Records.** CR-0022, ADR 0030, TL-44 and TL-45, SRS version 24 (SRS-DCM-001 to SRS-DCM-007),
  the risk file (H-15 to H-17), the threat model version 10, the SOUP list version 19,
  `measurements/ch35/`.
:::

::: box-askteam
1. Which DICOM objects does our scanner send, to which archives, and where is our conformance
   statement? When was it last compared with the code?
2. Where do the patient and study identifiers come from: the worklist, the operator, both? What
   happens when they disagree?
3. How are our UIDs made, and what happens to them when a series is sent again or reconstructed
   again?
4. What does the console do when the archive is down? Where are the unsent images, and who sees
   that they are waiting?
5. Do we use storage commitment before deleting local copies?
6. Which archives and viewers have we tested against, and which are we told the sites use?
7. Who decides the units, the corrections listed and the decay correction reference, and where is
   that recorded?
8. Is DICOM sent over TLS at our sites, and who manages the certificates?
:::

## Exercises {.unnumbered}

**Exercise 35.1 (E): A number a reader gets back.** *Goal:* write a slice's rescale slope as a
Decimal String and store its values so that a reader gets each back within half a slope. *Time:* 1
hour. Files: `exercises/ch35/e1_decimal_string/`.

**Exercise 35.2 (M): Where is this pixel in the patient?** *Goal:* compute Image Position, Image
Orientation and Pixel Spacing for an exported slice, for head first and feet first. *Time:* 2 hours.
Files: `exercises/ch35/e2_image_plane/`.

**Exercise 35.3 (H): Messages out of fragments.** *Goal:* reassemble DIMSE messages from P-DATA-TF
PDUs, as an archive does. *Time:* 3 hours. Files:
`exercises/ch35/e3_pdata/`.

**Exercise 35.4 (M): UIDs that are valid, and derived UIDs that cannot collide.** *Goal:* check a
UID's syntax, write a UUID under 2.25, and derive UIDs that no two different lists of parts share.
*Time:* 1 hour. Files: `exercises/ch35/e4_uids/`.

## MiniDAQ milestone: the image reaches the archive {.unnumbered}

::: box-milestone
**Goal.** The phantom image of Chapter 33 leaves as a DICOM series that an independent reader
reads value for value. It reaches an archive through an outbox that survives an abort, and it cannot be filed
under a patient or study the order did not name. **Start:** tag `ch34`. **End:** tag `ch35`.
:::

1. Write change request CR-0022 and ADR 0030. Add SRS-DCM-001 to SRS-DCM-007 (SRS version 24),
   H-15 to H-17 with RC-47 to RC-51, the preliminary hazard HZ-5, TL-44 and TL-45. Review the
   threat model (version 10) and the SOUP list (version 19).
2. Add `tools/dicom`, `tools/pacs.py`, their tests and the test `tools.dicom`. Pin pydicom and
   pynetdicom in the lock file and require them in CI's job python.
3. Export and send the phantom image; keep the measurements in `measurements/ch35/`.
4. Add Exercises 35.1 to 35.4.

**Definition of done.** `tools.dicom` passes with its independent checks, and fails if
`MINIDAQ_DICOM_ORACLE_REQUIRED=1` and they cannot run. `docs.trace`, `docs.risk`, `docs.baseline`
(the seven requirements named by CR-0022) and the lock audit pass, and every starter of the chapter
fails. Tag `ch35`.

## Summary {.unnumbered}

- A value that breaks its VR is refused, never truncated; units, corrections and the time zone
  carry the image's meaning.
- A slope per slice, written with every digit that fits and used as written, brings every value
  back within half a slope.
- Only off-axis, non-square test data in every supported position proves the geometry.
- Patient and study come from the order unchanged; derived UIDs make a resend the same series.
- Only the archive's status says an instance is stored; the outbox keeps it until then. A scanner's
  export adds the Enhanced PET IOD, compression, storage commitment, DICOM over TLS and a
  conformance statement; O. Pianykh's introduction is a good start.

## Further reading {.unnumbered}

- NEMA, *Digital Imaging and Communications in Medicine (DICOM)*, PS3.1 to PS3.22, current
  edition, <https://www.dicomstandard.org>. Part 3 holds the PET Image IOD (section A.21) and the
  PET modules (C.8.9). Parts 5 and 6 hold the data structures, the encoding and the data dictionary,
  and parts 7, 8 and 10 the message exchange, the network communication and the file format. Part 2
  covers conformance statements, and part 15 security profiles and de-identification.
- O. S. Pianykh, *Digital Imaging and Communications in Medicine (DICOM): A Practical
  Introduction and Survival Guide*, 2nd edition, Springer, 2012.
- IHE International, *IHE Radiology Technical Framework*, volume 1, the Scheduled Workflow
  profile, <https://www.ihe.net>.
- ITU-T Recommendation X.667, on UUIDs and their use as object identifiers under 2.25.
