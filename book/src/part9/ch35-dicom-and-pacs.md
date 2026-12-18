# DICOM and PACS: getting the image to the hospital {#ch35}

::: box-why
An image that stays on the acquisition computer helps no one. A radiologist reads it in a viewer
that has never heard of your scanner, from the hospital's archive, under the patient and study the
hospital's systems created. The only language they share is DICOM. The export is a small piece of
code at the end of the chain. It can file an image under the wrong patient, flip left and right,
shrink every value to zero, or lose the image while the console says "sent", and the image still
looks right. This chapter writes the export byte by byte and makes each mistake fail a test.
:::

**A day in the life.** A PET scan finishes late on a Friday. Halfway through the send, the
archive's storage node restarts and drops the connection. The technologist presses "send again".
The export gives every send fresh identifiers, so the archive now holds two series of the same
scan: one with 112 of its 220 slices, one complete. On Monday the viewer opens the earlier one. A
small lesion in the lower slices is not in it.

**Before you start.** Chapter 12 (the list-mode file and its run record), Chapter 15 (hazards and
risk controls), Chapters 28 and 30 (the reconstructed image and its figures of merit) and Chapter 33
(the chain end to end, whose phantom image this chapter exports). Some Python and numpy. Reading:
about 3 hours. Exercises: 7 hours. Milestone: 3 hours. If time is short, do Exercise 35.2.

## What leaves the scanner, and where it goes

DICOM (Digital Imaging and Communications in Medicine) is a free NEMA standard in many parts.
This chapter uses four things it defines:

- **Information objects.** An Information Object Definition (IOD) says what a kind of object
  holds: a CT image, a PET image, a report. It is made of **modules**, groups of attributes such
  as Patient or Image Plane, each mandatory, conditional or optional. Part 3.
- **Encodings.** A data set is a list of data elements, each with a tag, a value representation
  (VR), a length and a value. Transfer syntaxes fix the byte order and whether the VR is written.
  Parts 5 and 6.
- **Services.** Store an object (C-STORE), check the other end answers (C-ECHO), find, move,
  get, commit to keeping. A **SOP class** (service-object pair) is a service applied to an IOD:
  "PET Image Storage", UID 1.2.840.10008.5.1.4.1.1.128. Parts 4 and 7.
- **Files and the network.** A DICOM file (part 10) and the protocol that carries services over
  TCP (part 8).

Part 2 asks every product to publish a **conformance statement**: which SOP classes it supports,
in which role, with which transfer syntaxes. A hospital's integration engineer reads it before
connecting your scanner.

Around the scanner, the hospital runs three systems:

- a radiology information system (RIS) that schedules the exam;
- a **picture archive and communication system** (PACS) that stores the images and serves them
  to viewers;
- often a **modality worklist** server, from which the console fetches the scheduled patients and
  their identifiers, so that nobody types a patient ID twice.

IHE, an initiative of users and vendors, describes how they work together in profiles such as
Scheduled Workflow.

This chapter's export does the last step only. It takes the image, the identifiers the console
got from the worklist (the **order**) and the acquisition's facts, and sends a series to the
archive. The code is `tools/dicom` with its command `tools/pacs.py`, a tool outside MiniDAQ's
product. In a scanner it belongs to the console's software.

Records: TL-44, SRS-DCM-001 to SRS-DCM-007, CR-0022, ADR 0030.

Figure [](#fig-ch35-flow) shows the path this chapter builds.

```{.figure #fig-ch35-flow src="book/figures/tikz/ch35/flow.tex" caption="What leaves the scanner and where it goes. The order comes in through the worklist; the series goes out through an outbox to the archive, which serves it to the viewers." alt="The RIS feeds the modality worklist, which the console queries with C-FIND for the patient and study. The console passes them to the reconstruction, then the DICOM export makes a PET Image series, the outbox holds it in pending, sent and failed with a journal, and C-STORE sends it to the PACS archive, which serves viewers that fuse it with CT. A note says patient and study come from the order unchanged." width="100%"}
```

## A data set, byte by byte

A **data element** is a tag, a value representation, a length and a value. The tag is two 16-bit
numbers, group and element, written (0010,0020) for Patient ID. The VR says what kind of value it
is: PN a person's name, LO a long string, UI a unique identifier, DS a decimal number written as
text, US an unsigned 16-bit integer, SQ a sequence of nested data sets, OW a run of 16-bit words,
and about thirty more. The package's dictionary holds the tags it uses:

```{.python include="tools/dicom/dictionary.py" snippet="dictionary"}
```

A **transfer syntax** fixes how elements become bytes. The export writes Explicit VR Little Endian
(UID 1.2.840.10008.1.2.1): little-endian numbers, each element carrying its VR. There are two
header forms, and choosing between them is the first thing a hand-written encoder gets wrong:

```{.python include="tools/dicom/encode.py" snippet="encode_element"}
```

Most VRs get a 2-byte length. The VRs that can be long (OB, OW, SQ, UN, UT and a few others) get
two reserved bytes and a 4-byte length. Implicit VR Little Endian, the default and the syntax of
every DIMSE command, writes no VR. A reader takes it from its dictionary, so with an unknown tag it
cannot tell a string from a number.

Figure [](#fig-ch35-element) shows one element of each form.

```{.figure #fig-ch35-element src="book/figures/tikz/ch35/element.tex" caption="Two data elements in Explicit VR Little Endian, byte by byte: a person name with a 2-byte length, and the pixel data with two reserved bytes and a 4-byte length." alt="Two rows of hexadecimal bytes. Patient Name: 10 00 10 00 for the tag, 50 4E for PN, 10 00 for a length of 16, then the 16 bytes of MINIDAQ caret PHANTOM and a space. Pixel Data: E0 7F 10 00 for the tag, 4F 57 for OW, 00 00 reserved, 00 80 00 00 for a length of 32,768, then the pixels. A note explains the little-endian order." width="100%"}
```

The writer enforces three rules on every value, rather than leaving them to the caller:

- **Even length.** Every value has an even number of bytes. A UID is padded with a zero byte,
  other text with a space, binary with a zero.
- **Ascending order.** Elements ascend by tag; streaming readers and diff tools rely on it.
- **Limits per VR.** A short string (SH) holds 16 characters, a long string 64, a UID 64. A code
  string (CS) holds 16 capitals, digits, spaces and underscores. A person name holds 64 per
  component group. A backslash separates multiple values, so it cannot appear inside one.

The writer refuses a value that breaks a rule; it never truncates. An accession number of 17
characters cut to 16 is another accession number, and the archive files the series under it
without complaint. For names, the export writes Specific Character Set (0008,0005) ISO_IR 192
(UTF-8), and refuses a name the declared set cannot encode.

Numbers written as text need care. A **Decimal String** (DS) is at most 16 characters, and a
reader reads that text, not the number in your program:

```{.python include="tools/dicom/encode.py" snippet="format_ds"}
```

The function tries `%.16g` first, then fewer digits until the text fits. A plain decimal keeps 15
or 16 significant digits; a value with an exponent keeps at least 10 (`-1.234567890e-09` is 16
characters). Most quick exporters write six decimals with `f"{x:.6f}"`. Exercise 35.1 shows where
that ends: the phantom image of Chapter 33 has a rescale slope of 1.43e-7, six decimals write
`0.000000`, and a viewer shows every pixel as zero.

A **DICOM file** wraps one data set:

```{.python include="tools/dicom/encode.py" snippet="write_file"}
```

It starts with a 128-byte preamble and the four characters `DICM`. Then comes the file meta
information, group 0002, always Explicit VR Little Endian and led by its group length. It names
the SOP class and instance, the data set's transfer syntax and the writer. A file without `DICM`
at byte 128 is not a DICOM file; a reader that guesses accepts garbage.

The package also has a reader, as strict as the writer (SRS-DCM-001). It refuses an odd length, a
length that runs past its input, elements out of order, nesting deeper than eight sequences, and
any transfer syntax but the two it knows. Its bytes come from archives and the network: a length
field of four billion is a test case, not a curiosity.

## The PET Image object

The PET Image IOD (part 3, section A.21) lists its modules. The mandatory ones are Patient,
General Study, General Series, PET Series, PET Isotope, NM/PET Patient Orientation, Frame of
Reference, General Equipment, General Acquisition, General Image, Image Plane, Image Pixel, PET
Image and SOP Common. PET Multi-gated Acquisition is required for a gated series; the rest are
optional. Each attribute of a module has a **type**:

- type 1: present, with a value;
- type 2: present, but may be empty when the sender does not know the value;
- type 3: may be left out;
- types 1C and 2C: type 1 or 2 under a condition.

The export keeps the attributes it must write in two lists, and its check of a series uses the
same lists:

```{.python include="tools/dicom/pet.py" snippet="required"}
```

A few attributes carry the image's meaning. Each is a decision to make with the physicists:

- **Units** (0054,1001). `BQML` (Bq/mL) for an image calibrated to activity concentration.
  MiniDAQ has no dose calibration, so its images are proportional counts, `PROPCNTS`, a defined
  term of the PET Series module. A viewer computes a standardized uptake value only from `BQML`;
  writing it for an uncalibrated image would let it compute a wrong one.
- **Corrected Image** (0028,0051). Which corrections were applied: `NORM`, `ATTN`, `SCAT`, `RAN`,
  `DECY` and others. Chapter 33's phantom has normalization, attenuation and randoms, and no
  scatter correction; the attribute says so.
- **Decay Correction** (0054,1102). The time the image is decay corrected to: `START` of the
  acquisition, or `NONE`. The two attributes describe one fact, so the export refuses `START`
  without `DECY` among the corrections, and `DECY` without `START`.
- **Series Type** (0054,1000). `STATIC\IMAGE` here: one frame, reconstructed (not reprojected).
  A dynamic or gated series needs more attributes and other image indices.
- **Frame Reference Time** (0054,1300) and the **decay factor**. The frame reference time is an
  offset in milliseconds from the series time. The export writes the time at which the activity
  equals its mean over the frame, ln(λT/(1 − e^−λT^))/λ, a little before the frame's middle. With
  decay correction, the Decay Factor (0054,1321) is λT/(1 − e^−λT^). For a frame one half-life
  long that is 2 ln 2, about 1.386, which the tests check.
- **The radiopharmaceutical.** The radionuclide as a coded entry (fluorine-18 is SNOMED CT
  77004003, scheme `SCT`, meaning `^18^Fluorine`), its half-life (6586.2 s), its positron fraction
  (0.9686, the DDEP value; NNDC gives 0.9673) and, when known, the injected activity and time. The
  physical values must match the table the dose calibrator and decay correction share.
- **Times.** DICOM dates and times carry no time zone unless the object says so: a TM of 093000 is
  half past nine where the scanner is. The export accepts the acquisition's start only with a UTC
  offset, and writes Timezone Offset From UTC (0008,0201). Without it, a series acquired the night
  the clocks change has a decay correction one hour wrong.

The patient's orientation is coded too (recumbent, supine, head or feet first), as SNOMED CT
codes the tests compare with pydicom's dictionary. An archive that checks them refuses codes it
does not know.

## Pixel values: 16-bit storage and the rescale slope

The PET Image IOD stores pixels as 16-bit integers, with bits allocated and stored both 16. A
rescale slope and an intercept, for PET always zero, map them to values. The export gives every
slice its own slope:

```{.python include="tools/dicom/pet.py" snippet="quantize"}
```

Those lines make three choices (SRS-DCM-003):

- **A slope per slice.** The slope maps the slice's largest value to the largest stored value.
  One slope for a whole volume is simpler and costs dearly where the activity is low. Take a
  47-slice volume made from the phantom image, with one slice ten times hotter. Inside the object,
  the median relative error is 1.8e-5 in every slice with a slope per slice. With one slope for the
  volume it is 2.4e-4 in the cold slices, 14 times larger (`measurements/ch35/dicom.txt`,
  section 2).
- **Signed when needed.** An OSEM image has no negative values; a filtered backprojection does.
  A negative value in unsigned 16-bit pixels wraps to a large positive one, which a viewer shows
  as a hot spot. The export writes Pixel Representation 1 (signed) for a slice with a negative
  value, and 0 otherwise.
- **The slope as written.** The stored values are divided by `float(slope_text)`, the number a
  reader will parse, not by the slope the program computed. With 16 characters the two differ by
  less than 5e-10 relatively. The rule still matters: it makes "every value comes back within half
  a slope" a property of the code for every slope, not of the slopes that were tested. On the
  phantom image the largest error is 0.4999 of a slope, 7.6e-6 of the image's maximum (section 2).

A NaN or an infinity has no 16-bit representation; the export refuses the image rather than
write a zero or a maximum in its place.

## Where the pixel is

Three attributes place a slice in the patient:

- Image Position (Patient): the position of the center of the first pixel;
- Image Orientation (Patient): the direction cosines of a row and of a column;
- Pixel Spacing: the distance between rows, then between columns.

They are in the **patient coordinate system**, in millimeters: x to the patient's left, y to the
back (posterior), z to the head, often called LPS. A viewer uses them to show the slice the right
way up, with the patient's left on the right of the screen, to measure, and to fuse the PET
with a CT of the same frame of reference.

The reconstruction knows none of that. Its image is in MiniDAQ's gantry frame: x along a row, to
the right seen from the front of the gantry; y up; z along the axis, into the gantry. Between the
two frames is the patient's position on the bed, which the console knows:

```{.python include="tools/dicom/pet.py" snippet="geometry"}
```

Take a patient on their back, head first into the gantry (HFS). The patient's left is on the right
seen from the front, the head goes in first and up is anterior: gantry (x, y, z) is LPS
(x, −y, z). Feet first (FFS), it is (−x, −y, −z). The export writes the rows top down, so the
column direction points to the patient's back, as every viewer expects of an axial slice. The
first pixel is then the left one of the top row, and its position follows from the signs.

Any other patient position is refused (SRS-DCM-004). A prone patient needs the gantry frame and
the bed's direction confirmed by the people who built them, and a table of signs is not that
confirmation (assumption: confirm with team the gantry frame of your scanner and the positions it
supports).

The image index numbers the slices by their position along the slice normal, the cross product of
the two orientation vectors. For a static series it is the slice index itself. The tests place one
hot pixel off the axis, at gantry x = +19 mm and y = +29 mm in the third slice. They require it at
LPS (19, −29, z) for HFS and (−19, −29, −z) for FFS, computed from the three attributes as a viewer
computes it. On the phantom image the cylinder's centroid comes out at (0.12, −0.30, 0) mm, within
a sixth of a pixel of the axis (section 4).

A centered object would hide a sign error, square pixels the order of Pixel Spacing (rows
first), one patient position the mapping. So the tests use an off-axis point and both positions,
and Exercise 35.2 adds pixels that are not square.

Figure [](#fig-ch35-coords) draws the three frames side by side.

```{.figure #fig-ch35-coords src="book/figures/tikz/ch35/coords.tex" caption="Where the pixel is. The reconstruction's gantry frame, the patient's LPS frame for a patient on their back, head first, and the slice as written, with the first pixel's position and the row and column directions." alt="Left, the gantry seen from the front with x to the right, y up and z into the gantry. Middle, a patient lying supine with x to the patient's left, y posterior and z toward the head. Right, a 4 by 4 grid with a dot at the top-left pixel's center, labelled Image Position, an arrow along the row (1, 0, 0), an arrow down the column (0, 1, 0), and a 2 mm spacing." width="100%"}
```

## Identifiers: which patient, which study, which object

Every object carries identifiers at four levels, and the archive files it by them:

- the patient: Patient ID, with the name and birth date as the patient's attributes;
- the study: Study Instance UID, and the order's accession number;
- the series: Series Instance UID;
- the instance: SOP Instance UID.

Two of this chapter's hazards are about them.

**The patient and the study come from the order, unchanged** (SRS-DCM-005). The export never
invents a patient ID, never reuses the previous study's, never fills an empty one with a default,
and never edits what it is given. It refuses an order without a patient ID or name, a study UID
that is not a valid UID, a birth date that is not a date, and a time without a UTC offset. Before
the series is written, every instance is checked to carry the same patient, study, series and
frame of reference. An order can still be wrong, if someone picks the wrong patient from the
worklist. The export cannot know that; the risk file says which controls outside the software
cover it (H-15).

**The other identifiers are UIDs**: at most 64 characters of digits and dots, globally unique. An
organization usually registers a root and numbers below it. The root 2.25 lets anyone make a UID
from a UUID instead: "2.25." and the UUID as one decimal number (ITU-T X.667), 44 characters at
most. The usual way is a random UUID for every new object. The export does something else:

```{.python include="tools/dicom/uid.py" snippet="derived"}
```

The series UID is derived from the study UID and a SHA-256 digest of the image and all its
metadata. Each instance UID comes from the series UID and the slice; the frame of reference from
the study and the acquisition. The same image with the same metadata gives the same UIDs on any
machine. Any change, one pixel or the reconstruction's description, gives different ones.

That is what the day in the life lacked: a series sent again after a failure is the same series.
What an archive does with an instance it already has is a site setting: keep the first, replace
it, or refuse the second. Under none of them does it add a second series. A new reconstruction of
the same scan is a new series and never replaces the old one.

Figure [](#fig-ch35-hierarchy) shows the four levels and where each identifier comes from.

```{.figure #fig-ch35-hierarchy src="book/figures/tikz/ch35/hierarchy.tex" caption="The identifiers of an object. Patient and study come from the order unchanged; the series and instance UIDs are derived from the study, the image and its metadata." alt="A tree: patient with ID, name and birth date; study with Study Instance UID and accession; series with Series Instance UID; and instances for slices 0, 1, 2 and so on to 47. Notes say the top two come from the order and are never invented or edited, the lower ones are derived as 2.25 and a digest, and that the same image sent again is the same series." width="75%"}
```

## Sending: associations and C-STORE

DICOM's network protocol (part 8) runs on TCP. Before any service, the two sides make an
**association**. The sender, the service class user (SCU), sends an A-ASSOCIATE-RQ. It carries
both sides' AE titles (application entity titles, up to 16 characters, which the archive uses to
decide whom it talks to). It also lists **presentation contexts**: for each SOP class the sender
wants, the transfer syntaxes it can send. The archive, the service class provider (SCP), answers
with an A-ASSOCIATE-AC or an A-ASSOCIATE-RJ. The AC accepts or refuses each context, names the
chosen syntax and gives the archive's maximum PDU length; the RJ gives a reason.

Every protocol header is big-endian; the data sets inside are little-endian.

```{.python include="tools/dicom/net.py" snippet="associate"}
```

The export proposes PET Image Storage and Verification, each with Explicit and Implicit VR Little
Endian. It sets a time limit on every read: an archive that stops answering must end the attempt
with an error, not hang the console.

A DIMSE message is a **command set** and, for C-STORE, the data set. The command is always
Implicit VR Little Endian, in group 0000. It holds the affected SOP class and instance, the command
field (C-STORE-RQ is 0x0001), a message ID, and Command Data Set Type, which says whether a data set
follows. Both travel in P-DATA-TF PDUs, cut into fragments that fit the archive's maximum:

```{.python include="tools/dicom/net.py" snippet="fragments"}
```

Each fragment is a PDV item: its length, the presentation context and a control byte. Bit 0 of
that byte says command or data set; bit 1 says last fragment. A receiver reassembles the
fragments, which is the harder half of the protocol to get right (Exercise 35.3).

Figure [](#fig-ch35-association) puts the exchange in order.

```{.figure #fig-ch35-association src="book/figures/tikz/ch35/association.tex" caption="An association and one C-STORE. The data set travels in fragments after its command, and only the C-STORE-RSP's status says the instance is stored." alt="A sequence diagram between the export and the archive: A-ASSOCIATE-RQ with AE titles and presentation contexts; A-ASSOCIATE-AC with the accepted contexts and max PDU; P-DATA-TF with the C-STORE-RQ command; three P-DATA-TF fragments of the data set, the last with its last bit set; C-STORE-RSP with status 0x0000; A-RELEASE-RQ and A-RELEASE-RP." width="75%"}
```

```{.python include="tools/dicom/net.py" snippet="store"}
```

The archive answers with a C-STORE-RSP. Its status is the only statement about the instance that
counts:

```{.python include="tools/dicom/net.py" snippet="status"}
```

- **Success** is 0x0000.
- **A warning** means the archive stored the instance but changed something in it or did not check
  it; 0xB000, coercion of data elements, is the common one. The export counts it as sent and keeps
  the status in its journal, because someone may need to know which attribute the archive
  rewrote.
- **0xA7xx** means the archive is out of resources; retry later.
- **Any other failure** will fail again the same way: 0xA9xx, the data set does not match the SOP
  class; 0xCxxx, the archive cannot understand it.

The first version took 2.07 s to send the 47 slices on loopback, 44 ms per instance (section 5,
with a maximum PDU of 16 KiB). The encoding was not the cause. The command and data set went out
in separate small writes; the kernel held the last segment until the previous one was acknowledged
(Nagle's algorithm), and the receiver delayed its acknowledgment up to 40 ms. With TCP_NODELAY on
the socket, the series takes 58 to 66 ms, 36 times less; pynetdicom's archive takes 158 to 171 ms.
The association's test now checks the option.

Figure [](#fig-ch35-send) shows every configuration of the measurement.

```{.figure #fig-ch35-send src="book/figures/plots/ch35/send.py" caption="Sending the 47-slice series over loopback. The maximum PDU length hardly matters; leaving TCP_NODELAY off costs 36 times the time, because Nagle's algorithm and the delayed acknowledgment wait for each other." alt="A dot plot on a log time axis. The test archive takes 58 to 66 ms at PDU lengths of 4,096, 16,384, 65,536 and none; pynetdicom takes 158 to 171 ms; the test archive at 16,384 without TCP_NODELAY takes 2,072 ms." width="90%" inputs="measurements/ch35/dicom.txt"}
```

## An outbox, not a send

A failed send is normal operation: the archive is down for maintenance, or refuses one object.
What must never happen is that an instance is reported as sent, or deleted, before the archive has
said it stored it. So the export writes the series into an **outbox** and sends from there:

```{.python include="tools/dicom/outbox.py" snippet="send"}
```

The outbox is three directories and a journal:

- An instance enters `pending/` once the series has passed its checks.
- It moves to `sent/` only after a success or warning status.
- It stays in `pending/` after a transient failure, a timeout, an abort or a network error.
- It moves to `failed/` after any other failure, for a person to look at, because sending it again
  will fail again.

Every attempt is a line in `journal.jsonl`, appended and never rewritten (SRS-DCM-007). When the
radiologist asks on Monday why the series arrived at 07:12 and not on Friday, the answer is there.

The measurement aborts the association after 20 of 47 instances; the outbox keeps 27 pending and
reports the error. The console exports the same image again, as the technologist did, and the outbox
sends all 47. The archive ends with 47 instances, not 67, because the UIDs were the same; it
replaced the 20 it had (keeping the first copy would also end with 47). The journal holds 68 lines:
20 stores, the abort, and 47 stores (section 6). Sending again what was already stored costs time,
not correctness.

A success status says the archive accepted the instance, not that it will keep it. DICOM's
Storage Commitment service asks for that, and a scanner that deletes local copies relies on it.
The export does not implement it, and the risk file says so.

Figure [](#fig-ch35-outbox) draws the three directories as states.

```{.figure #fig-ch35-outbox src="book/figures/tikz/ch35/outbox.tex" caption="The outbox's states. An instance moves to sent only on a success or warning status; a transient failure leaves it pending; any other failure moves it to failed for a person to look at." alt="A series written and checked enters pending. From pending, 0x0000 or a warning leads to sent; any other failure leads to failed, for a person; a loop on pending says timeout, abort or 0xA7xx stays and is retried. A journal box records one line per attempt. A note gives the measurement: aborted after 20 of 47, exported again, all 47 sent, and the archive holds 47." width="70%"}
```

## Checking against someone else

An encoder and a decoder written from the same misreading of the standard agree perfectly. So the
export's tests use two
implementations the export does not use itself, approved as test-only tools (TL-45):

- **pydicom** reads every file the export writes and compares every attribute;
- **pynetdicom** is an archive the export sends to, and a sender the export's test archive
  receives from.

They also check the dictionary: every tag's keyword and VR must agree with pydicom's, and every
code with pydicom's code dictionary. In CI's job python these tests cannot be skipped.

Two findings from that work belong here. The first came from the export's own reader. Its first
version wrote a sequence item's tag as one 32-bit integer, so the bytes came out `00 E0 FE FF`
instead of `FE FF 00 E0`. pydicom read the file without a warning; the strict reader refused it at
once. An independent reader is lenient by design: it accepts what real files contain, which is not
always what the standard says. Independence finds disagreements, not every violation, so the strict
reader stays (section 7). An IOD validator such as D. Clunie's dciodvfy checks still more; the
export does not run one, and a product would.

The second came from the lock file's audit (Chapter 31's `tools/lock_audit.py`). The first pin,
pydicom 3.0.1, had a published vulnerability on the day it was added: a path traversal through a
crafted DICOMDIR (CVE-2026-32711, listed under two advisory identifiers). The tests do not read
DICOMDIRs, and the audit refused the pin anyway; the lock file holds 3.0.2, which fixes it. A
test-only dependency is still code that runs on developers' machines and in CI, with their rights.

Agreement shows that two implementations read the standard the same way, not that your
hospital's archive will. A product is tested against the archives and viewers it will meet, at IHE
connectathons and the first sites.

::: box-mistakes
- **Truncating a value to fit.** A shortened ID or accession number is another one; refuse it.
- **Six decimals for a slope.** A small slope becomes zero; write the most digits that fit in 16
  characters, and compute with the slope as written.
- **One slope for a volume.** Cold slices lose an order of magnitude of precision.
- **Unsigned pixels for an image with negative values.** They wrap into hot spots.
- **Rows bottom up with an orientation that says top down.** The image is mirrored in the patient
  and still looks plausible.
- **Testing geometry with a centered object and square pixels.** Both hide the mistakes that
  matter; use an off-axis point, non-square pixels and every supported position.
- **A time without its time zone.** Decay correction and the order of series depend on it.
- **Random UIDs on every send.** A resend becomes a second series.
- **Treating "the association closed" as "stored".** Only the archive's status for each instance
  says that; keep everything else.
- **Trusting one reader.** Your reader and an independent one, and still a validator.
:::

## What this leaves out

A scanner's export adds much more: the Enhanced PET IOD, compressed transfer syntaxes, dynamic and
gated series, standardized uptake values, the worklist and performed procedure step services,
storage commitment, query and retrieve, DICOM over TLS and de-identification (part 15), raw data as
DICOM objects, and a conformance statement. O. Pianykh's practical introduction is a good start,
and the standard itself is more readable than its size suggests.

::: box-regulated
- **Classification.** In a scanner the export is software of the medical device. A series filed
  under the wrong patient is a serious hazard (H-15, preliminary hazard HZ-5), which makes the
  item class C under IEC 62304 unless a control outside the software is credited, such as the
  archive's reconciliation of unmatched studies (assumption: confirm with team and Chapter 14's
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
hour. The starter, the acceptance tests and the hints are in `exercises/ch35/e1_decimal_string/`.

**Exercise 35.2 (M): Where is this pixel in the patient?** *Goal:* compute Image Position, Image
Orientation and Pixel Spacing for an exported slice, for head first and feet first. *Time:* 2 hours.
The starter, the acceptance tests and the hints are in `exercises/ch35/e2_image_plane/`.

**Exercise 35.3 (H): Messages out of fragments.** *Goal:* reassemble DIMSE messages from P-DATA-TF
PDUs, as an archive does. *Time:* 3 hours. The starter, the acceptance tests and the hints are in
`exercises/ch35/e3_pdata/`.

**Exercise 35.4 (M): UIDs that are valid, and derived UIDs that cannot collide.** *Goal:* check a
UID's syntax, write a UUID under 2.25, and derive UIDs that no two different lists of parts share.
*Time:* 1 hour. The starter, the acceptance tests and the hints are in `exercises/ch35/e4_uids/`.

## MiniDAQ milestone: the image reaches the archive {.unnumbered}

::: box-milestone
**Goal.** The phantom image of Chapter 33 leaves as a DICOM series that an independent reader
reads value for value, reaches an archive through an outbox that survives an abort, and cannot be
filed under a patient or study the order did not name. **Start:** tag `ch34`. **End:** tag `ch35`.
:::

1. Write change request CR-0022 and ADR 0030; add SRS-DCM-001 to SRS-DCM-007 (SRS version 24),
   H-15 to H-17 with RC-47 to RC-51 and the preliminary hazard HZ-5, TL-44 and TL-45; review the
   threat model (version 10) and the SOUP list (version 19).
2. Add `tools/dicom`, `tools/pacs.py`, their tests and the test `tools.dicom`; pin pydicom and
   pynetdicom in the lock file and require them in CI's job python.
3. Export and send the phantom image; keep the measurements in `measurements/ch35/`.
4. Add Exercises 35.1 to 35.4.

**Definition of done.** `tools.dicom` passes with its independent checks, and fails if
`MINIDAQ_DICOM_ORACLE_REQUIRED=1` and they cannot run; `docs.trace`, `docs.risk`, `docs.baseline`
(the seven requirements named by CR-0022) and the lock audit pass; every starter of the chapter
fails. Tag `ch35`.

## Summary {.unnumbered}

- DICOM defines objects, their encoding, the services that move them, the file and the network
  protocol. An export stores a series in the archive with C-STORE; the conformance statement says
  what it supports.
- Values have even lengths, elements ascend, and a value that breaks its VR is refused, never
  truncated.
- Units, corrections, decay correction, frame reference time, the radiopharmaceutical and the time
  zone carry the image's meaning.
- Each slice gets its own slope, signed pixels when needed, and the slope as written: every value
  comes back within half a slope.
- Only off-axis, non-square test data in every supported patient position shows the geometry is
  right.
- Patient and study come from the order unchanged; UIDs derived from the content make a resend the
  same series.
- Only the archive's status for each instance says it is stored; an outbox keeps every instance
  until then and journals every attempt.
- Independent implementations find disagreements, not every violation.

## Further reading {.unnumbered}

- NEMA, *Digital Imaging and Communications in Medicine (DICOM)*, PS3.1 to PS3.22, current
  edition, <https://www.dicomstandard.org>: parts 3 (the PET Image IOD, section A.21, and the PET
  modules, C.8.9), 5 (data structures and encoding), 6 (the data dictionary), 7 (message
  exchange), 8 (network communication) and 10 (the file format); part 2 on conformance statements
  and part 15 on security profiles.
- O. S. Pianykh, *Digital Imaging and Communications in Medicine (DICOM): A Practical
  Introduction and Survival Guide*, 2nd edition, Springer, 2012.
- IHE International, *IHE Radiology Technical Framework*, volume 1, the Scheduled Workflow
  profile, <https://www.ihe.net>.
- ITU-T Recommendation X.667, on UUIDs and their use as object identifiers under 2.25.
