# 0048. A topology of named readout nodes, required in every configuration

Date: 2026-11-29
Status: Accepted

## Context

Schema 2.2 (CR-0037, ADR 0041) described the readout nodes as two numbers of the synthetic source:
`source.nodes.count` and one clock offset per node, the blocks divided in contiguous ranges. Part
XI (Chapters 41 to 43) builds the acquisition of a scanner read out by several PCs over UDP. A
node then needs more than a count: the blocks it reads, its clock, the address and port its
stream arrives on, and a name that the run record, the audit trail, the status and the list-mode
data can use. A file that left the nodes out would have to be read as something: one PC that
reads every block, or whatever a later default became. CR-0045 makes the change.

## Options

1. **Extend `source.nodes`** (schema 2.3): a list of nodes with blocks and endpoints inside the
   source. A minor version, but the nodes stay a property of one source type, and a UDP file
   would keep a second, ignored, address and port in `source.udp`.
2. **A `topology` object, optional**, defaulting to one node that reads every block. Every 2.x
   file is read as before, and a file that forgot its nodes is read as a one-PC scanner without
   a word.
3. **A `topology` object, required** (schema 3.0), with a node's blocks, clock, name and, for
   the UDP source, endpoint; `source.nodes` and `source.udp.address`/`port` moved into it; a 2.x
   file refused and converted by `tools/migrate_config.py`.

## Decision

Option 3.

- **Required.** As `source.type` became required in 2.0 so that no source of data is ever
  assumed (H-06), the topology is required so that no division of the detector is ever assumed
  (H-04). A one-PC file says so: one node, `[[0, 71]]`.
- **Blocks listed, as numbers or `[first, last]` ranges.** The reader expands them and checks the
  whole topology at once: a block listed twice in a node, read by two nodes, or by none, is an
  error that names the block and the node. Ranges keep a one-PC file short; the check is on the
  expanded list, so a range cannot hide an overlap.
- **Names** of 1 to 32 characters of `[a-z0-9-]`, matched whole (coding standard 3.6), unique:
  they appear in file names, the audit trail and the run record without quoting.
- **Endpoints only for the UDP source.** A synthetic node with an address is refused, so that a
  file never carries a setting the run ignores. The link settings that every node shares
  (buffer, reorder window, hold time) stay in `source.udp`.
- **The loss timeout** (`loss_timeout_ms`, 20 ms to 10 s, default 200 ms) belongs to the topology,
  since it is a property of the nodes' links; CR-0047 uses it.
- **Conversion.** `tools/migrate_config.py` turns every 2.x file into 3.0: one node `node-0` that
  reads every block for a one-PC file, or the nodes and contiguous blocks that 2.2 gave
  `source.nodes`, with their offsets. Its path for 1.x files is removed (roadmap 3.0.0, Theme M);
  a 1.x file is refused with the way to convert it with the tool of 2.x.

## Consequences

### Positive

- A configuration says which PC reads which block; a run record and a list-mode file that copy
  it are self-describing for several nodes (CR-0046).
- Every mistake of a topology that would double or lose a block's coincidences is refused before
  a run, with the block and node named.
- The C++ reader stays the authority: `Config.SchemaDocumentAgreesWithTheReader` now walks the
  nodes too, and the migration tool's validator reads the schema's arrays.

### Negative

- Every 2.x file must be converted, and every listing in the book changes (`docs.interfaces`
  finds the old ones).
- A one-PC file has a topology it did not need before: four lines.
- The topology cannot change during a run; a node that is replaced needs a new configuration.
