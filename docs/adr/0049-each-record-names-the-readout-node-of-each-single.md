# 0049. Each list-mode record names the readout node of each single

Date: 2026-11-29
Status: Accepted

## Context

With several readout nodes (CR-0045, ADR 0048) a run's coincidences come from singles that
different PCs delivered. Three uses need to know which node delivered each single: checking a
file against the topology it was written with (a cabling or configuration error shows as a
crystal delivered by the wrong node), counting per node in an analysis that has no access to the
server's status, and showing in the data itself where a lost node's coincidences end (CR-0047,
Chapter 42). MDQ-L1 has no room for it: its 16-byte record has one free bit (bit 15 of
crystal_b). CR-0046 makes the change.

## Options

1. **Derive the node** from the crystal and the topology in the metadata, and change nothing in
   the records. No new format, but then the check above compares the topology with itself: a
   file whose metadata holds the wrong topology could never show it.
2. **A node table per block**: one byte per record in a table after the block's records, or one
   node per block with the writer closing a block at every change of node. The first is a second
   layout to get right in every reader; the second makes blocks very short when coincidences
   span nodes, which most of them do.
3. **A 20-byte record**: the MDQ-L1 record followed by `node_a`, `node_b` (u8 each) and a
   reserved u16 that is 0, in a new major version, MDQ-L2.
4. **The node inside `Single`**, in memory as well as on disk, from the receiver to the writer.

## Decision

Option 3, with the nodes set by the writer from the run's topology.

- **20 bytes, a new major version.** MDQ-L1's section 10 requires a new major version for a new
  record size, and its section 3.1 already makes every reader check `record_bytes`. A reader of
  2.x refuses an MDQ-L2 file by its version, as it must; MiniDAQ 3.0 reads both, choosing the
  record size from the major version and refusing a file whose `record_bytes` is not the one of
  its version, because a reader that used the wrong size would misread every record (a new
  cause of H-03).
- **The reserved u16** keeps records 4-byte aligned and leaves room for a later minor version
  (a per-single flag, a node of more than 255) without a new record size.
- **A tag names a node** in `node_a` (0xFF when it concerns none): the new tag kind 3,
  `node_lost`, from the range MDQ-L1 reserved, names the node whose singles stop there.
- **The writer sets the nodes from the topology**, not from a field carried in `Single`
  (option 4). `Single` stays 16 bytes, one quarter of a cache line, which the sorter's
  throughput budget and a `static_assert` rely on. This is equivalent to carrying the node
  because the merge of the nodes' streams drops a single whose crystal is not in its node's
  blocks (CR-0047, counted as `foreign_singles`): every single that reaches the writer came
  from the node that the topology names for its crystal.
- **A reader can check the nodes** against the metadata's topology, which the writer copies into
  every file (`listmode::nodes_consistent`, `control::metadata_node_of_block`);
  `minidaq_listmode verify` fails a file with a record whose nodes do not read its crystals.
- **The writer writes only MDQ-L2**, for one node or several, so that there is one writer path
  to test; MDQ-L1 is read, never written.

## Consequences

### Positive

- A file states, record by record, which node delivered each single, and the check of a file
  against its topology is a comparison of two independent things.
- MDQ-L1 files of every earlier release are still read, with their nodes reported as unknown;
  the existing independent test vector `three_blocks.mdql` keeps testing that path, and a new
  one, `two_nodes.mdql`, written from the specification in Python, tests MDQ-L2.
- The blocks, the CRCs, the segments, the crash rules and the run record do not change; every
  recovery procedure of Chapter 12 applies.

### Negative

- Files are 25 % larger per record (20 bytes instead of 16): at the sorter's peak rate the
  writer moves a quarter more bytes (measured again in the release's benchmark).
- Every reader changes: the C++ codec, the analysis package, the reconstruction tool, the
  system test, the crash tool and the exercises that read MiniDAQ's own files.
- Because the node is derived at write time, a single that the merge let through with the wrong
  node would be written with the node the topology names. The merge's check is what makes the
  record right; its test is part of CR-0047.
