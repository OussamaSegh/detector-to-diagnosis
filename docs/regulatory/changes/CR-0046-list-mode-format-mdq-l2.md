# CR-0046: List-mode format MDQ-L2, each coincidence carries its nodes

The decision records (ADR X-a to X-d) and the new requirements take the next free numbers when
they are merged; the requirements named here are the existing ones.

**The name.** The roadmap and the brief called the new format "MDQ-P2". In the repository,
MDQ-P1 is the 64-bit packed single that the front-end boards send (SRS-FMT-010,
`packed_single.hpp`, ICD-FEB); the list-mode format is MDQ-L1 (`docs/formats/mdq-l1.md`). The
boards' word does not change in 3.0 and has no room for a node (the node is the stream a word
arrives on). This CR therefore changes the list-mode format and names its new major version
**MDQ-L2**; MDQ-P1 is untouched, and the roadmap's Theme M is corrected in one line.

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-29, by the software lead (roadmap 3.0.0, Theme M) |
| Source | improvement, roadmap 3.0.0, Theme M and Chapter 42 |
| Decision | approved, 2026-11-29, by the coordinator under the software lead's standing delegation (2026-11-23), with the name MDQ-L2 |
| Commits | 45527ce (MDQ-L2), merged in d246ef9 |

## Description

1. **Records of 20 bytes.** An MDQ-L2 record is the MDQ-L1 record followed by `node_a` (u8, the
   node that delivered the earlier single), `node_b` (u8, the later single's) and a reserved u16
   that is 0. A tag's `node_a` is the node it concerns, or 0xFF when it concerns none. The file
   header's major version is 2 and its `record_bytes` 20; the magic, the blocks, the CRCs, the
   closing block, the segments, the crash rules and the run record do not change.
2. **A new tag kind**, 3 `node_lost`, from the range that MDQ-L1 reserved: its time is the lost
   node's last delivered time, its `node_a` the node, its value the loss timeout in µs. It is
   written by CR-0047's node-loss path, so the evidence of a partial scan is in the data itself,
   not only in the run record.
3. **Metadata.** `format` is `"MDQ-L2"`; a new member `topology` copies the configuration's
   topology (nodes, their blocks and offsets); `configuration` is of schema 3.0.
4. **Readers read both.** The C++ reader, `minidaq_listmode`, the Python readers of the
   analysis package and of the exercises read MDQ-L1 (major 1, 16-byte records, nodes reported
   as unknown) and MDQ-L2 (major 2, 20-byte records); any other major version or a record size
   that does not match the major version is refused, as MDQ-L1's section 3.1 requires.
5. **The writer writes only MDQ-L2**, one node or several.
6. **A check a reader can make.** A record whose node does not read the crystal it names (by the
   metadata's topology) is reported by the reader as inconsistent and counted; `minidaq_listmode
   verify` fails a file with such a record.

The specification becomes `docs/formats/mdq-l2.md` (format version 2.0); `mdq-l1.md` stays, as
the specification of the files written before 3.0.

## Reason

With several nodes, a run's data must say which node delivered each single: to check a file
against the topology it was written with (a cabling or configuration error shows as a crystal
delivered by the wrong node), to count per node in an analysis that does not have the server's
status, and to show in the data where a lost node's coincidences end (Chapter 42: what a run
keeps). The node can be derived from the crystal and the topology, and the record still carries
it, because the derivation is exactly what the check needs to compare against: a record that
held only the crystal could never show that the topology in the metadata is not the one the data
was taken with (H-12's principle: inputs that do not belong to the data). It does not fit in
MDQ-L1's 16 bytes (crystal_b's bit 15 is the only free bit), so the record grows and the major
version changes, as MDQ-L1's section 10 requires.

## Impact analysis

### Requirements

Changed: **SRS-LMF-003** (the codec rejects an unknown major version, now any but 1 and 2, and a
record size that does not match its major); **SRS-LMF-004** (restores the nodes exactly);
**SRS-OUT-012** (the metadata holds the topology).

Added (list-mode group):

- The list-mode reader shall read MDQ-L1 files, reporting their nodes as unknown, and MDQ-L2
  files with each record's nodes, and refuse a file whose record size does not match its major
  version.
- The list-mode writer shall write MDQ-L2 files whose records carry the node of each single, and
  a `node_lost` tag at the lost node's last delivered time when a node is lost.
- The list-mode reader shall report and count every record whose node does not read its crystal
  in the file's topology.

Repeated: SRS-LMF-001 to 008 and SRS-OUT-001 to 014 (the format and the writer as a whole), the
independent-implementation test (SRS-LMF-008) with a new MDQ-L2 test vector written from the
specification by a Python implementation.

### Software items and safety class

`format` (class B): the codec, the reader of both versions. `output` (class B): the writer, the
node of each record, the tag. `core` (class B): `Coincidence` and `Single` gain the node (one
byte, 0xFF unknown). `listmode` app and `analysis` (Python, class A for the analysis): the reader.
No item's class or segregation changes.

### Risk

- H-03 (stored data corrupted): the CRCs cover the new fields; the reader's checks keep RC-08 to
  RC-10 true. New cause: a reader of one major version that reads the other with the wrong record
  size would misread every record. Control: the record size is checked against the major version
  (requirement above), with a test for each mismatch.
- H-12: the node check (requirement above) is a new protective control.
- H-X (CR-0047): the `node_lost` tag is part of its control.
- No estimate changes.

### SOUP

None.

### Interfaces and data formats

List-mode format MDQ-L2 (format version 2.0), not readable by a reader of MiniDAQ 2.x, which
refuses its major version clearly (as it must). MDQ-L1 files are still read by 3.0. The run
record's format name becomes "MDQ-L2 run record", its content gains `nodes` (CR-0047). The packed
single MDQ-P1 and the readout formats do not change.

### Documents

`docs/formats/mdq-l2.md` (new, version 1 of the specification, format version 2.0);
`docs/formats/mdq-l1.md` (a history row: superseded for writing by MDQ-L2, still read); the SRS;
the risk file; ADR X-c (why 20 bytes and not a node table per block, why the writer does not
offer MDQ-L1); `docs/migration-3.0.md` (list-mode section); the CHANGELOG; Chapters 12, 27 and 42
and the exercises that read list-mode files (ch12 e2, e5; ch27) updated to read both.

### Regulatory

The intended use does not change. The stored data is not exchanged with clinical systems
(MDQ-L1 section 9 stays true for L2).

## Verification

- Unit tests of the codec: round trip with nodes; an MDQ-L1 file read with unknown nodes (the
  existing test vectors); a major 1 file with 20-byte records and a major 2 file with 16-byte
  records refused (the old form refused clearly); the `node_lost` tag; a record with the wrong
  node reported.
- A new independent test vector `fuzz/corpus/listmode/two_nodes.mdql2` written by a Python
  implementation from the specification and read by the C++ reader; the fuzz target reads both
  versions.
- The exercises' and the analysis package's tests with files of both versions.
- `docs.interfaces`; the release checks.

The tests that verify it include `ListMode.FileHeaderRejectsDamageAndUnknownVersions`,
`ListMode.EveryRecordCarriesTheReadoutNodeOfEachSingle`,
`ListMode.ReadsAnMdqL1FileWithItsSixteenByteRecords`,
`ListMode.RefusesARecordSizeThatIsNotItsVersions`,
`ListMode.ReadsAnMdqL2FileWrittenByAnIndependentImplementation`,
`ListMode.ARecordWhoseNodesDoNotReadItsCrystalsIsInconsistent`,
`ListModeSink.WritesTheReadoutNodeOfEachSingleFromTheTopology`,
`ListModeSink.ReadsTheTopologyFromMetadataAsUntrustedInput`,
`test_reads_an_mdq_l1_file_without_nodes`,
`test_reads_the_readout_nodes_and_an_mdq_l1_file_without_them` and
`test_refuses_a_record_size_that_is_not_its_versions`.

## Implementation notes

- The requirements added are SRS-LMF-009 (the readers read both versions and refuse a record
  size that is not the version's), SRS-LMF-010 (the sink writes each single's node from the
  topology) and SRS-LMF-011 (the verifier's node check); SRS-LMF-003, SRS-LMF-004 (the codec
  restores the nodes, so it carries what the description's second added requirement said of the
  codec), SRS-LMF-008 (an independent MDQ-L2 vector as well) and SRS-OUT-012 (the topology in
  the metadata) are changed (SRS version 43). The writing of the `node_lost` tag is verified with
  the node-loss path, under CR-0047's requirements. ADR X-c is ADR 0049.
- **The node is set by the writer, not carried in `Single`.** The description's software-item
  paragraph named `Coincidence` and `Single` gaining the node. `Single` stays 16 bytes (a quarter
  of a cache line, a `static_assert` the sorter's budget relies on); the sink sets each record's
  nodes from the run's topology (`ListModeSinkConfig::node_of_block`). This is equivalent because
  CR-0047's merge drops, and counts, a single whose crystal is not in its node's blocks; ADR 0049
  records the choice and its consequence. The `core` item does not change.
- The test vector is `fuzz/corpus/listmode/two_nodes.mdql`: the corpus's files all end in
  `.mdql`, and the version is in the header, not the name.
- The node check lives in `listmode::nodes_consistent` (format) and
  `control::metadata_node_of_block` (the topology read from metadata as untrusted input, fuzzed
  by `fuzz_documents` mode 5); `minidaq_listmode verify` fails a file with a mismatch and says
  when a file has no topology to check against. `info` prints the count.
- The exercises of Chapter 12 teach MDQ-L1 and keep their MDQ-L1 test files; exercise 12.1's
  test now shows that its MDQ-L1 reader refuses MiniDAQ's MDQ-L2 file by its major version and
  reads the same coincidences once they are rewritten as MDQ-L1. The measurement of Chapter 31
  keeps writing its synthetic file as MDQ-L1, so its recorded numbers stay reproducible.
- Risk: H-03's sequence names the new cause and RC-57 is its control; H-12 names the topology
  cause and RC-58 (the node check) is a new protective control. No estimate changes.

## Decision

Approved on 2026-11-29 by the coordinator, under the software lead's standing delegation of
2026-11-23 ("I am the customer, you are the planner and builder, you approve and decide").
The new major version of the list-mode format is named MDQ-L2 (MDQ-P1 stays the boards'
packed word); the roadmap's Theme M is corrected in one line.
