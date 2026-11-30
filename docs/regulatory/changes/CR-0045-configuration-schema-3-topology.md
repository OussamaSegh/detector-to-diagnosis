# CR-0045: Configuration schema 3.0, a topology of readout nodes

The decision records (ADR X-a to X-d) and the new requirements take the next free numbers when
they are merged; the requirements named here are the existing ones.

| Field | Value |
|---|---|
| Status | implemented |
| Requested | 2026-11-29, by the software lead (roadmap 3.0.0, Theme M) |
| Source | improvement, roadmap 3.0.0, Theme M and Chapter 41; follows CR-0037 |
| Decision | approved, 2026-11-29, by the coordinator under the software lead's standing delegation (2026-11-23) |
| Commits | ccd7237 (configuration schema 3.0), merged in d246ef9 |

## Description

The acquisition configuration describes the scanner as a topology of readout nodes, so that a
node is a part of the configuration in its own right rather than a parameter of the synthetic
source, and a UDP acquisition can read several nodes.

1. **`topology`**, a required top-level object:

   ```json
   "topology": {
     "loss_timeout_ms": 200,
     "nodes": [
       {"name": "node-a", "blocks": [0, 1, 2, ...], "clock_offset_ps": 0,
        "udp": {"address": "127.0.0.1", "port": 7701}},
       {"name": "node-b", "blocks": [36, 37, ...], "clock_offset_ps": -1200,
        "udp": {"address": "127.0.0.1", "port": 7702}}
     ]
   }
   ```

   - 1 to 8 nodes; every block of the scanner read by exactly one node (a block listed twice or
     not at all is an error naming the block); node names unique, 1 to 32 characters of
     `[a-z0-9-]`, matched whole (coding standard 3.6);
   - `clock_offset_ps` within 1 µs either way (as CR-0037);
   - `udp` in each node when `source.type` is `"udp"`, refused otherwise; two nodes on the same
     address and port refused;
   - `loss_timeout_ms` from 20 to 10,000, default 200: used by CR-0047 (a node silent that long
     while the others deliver is lost).
2. **What moves.** Schema 2.2's `source.nodes` (`count`, `clock_offsets_ps`) is replaced by
   `topology`; `source.udp.address` and `source.udp.port` move into each node's `udp`; the other
   UDP settings (`receive_buffer_bytes`, `reorder_window_packets`, `max_hold_us`) stay in
   `source.udp` and apply to every node.
3. **A 2.x configuration is a one-node topology.** `tools/migrate_config.py` converts every 2.x
   document (2.0, 2.1, 2.2) into 3.0: one node `node-0` with every block, offset 0, and the
   2.x address and port; a 2.2 `source.nodes` becomes that many nodes with contiguous blocks,
   as CR-0037's division made them, and their offsets. It says what it changed, and checks its
   result against the schema document. No default changes, so a converted file gives the same
   run (the effective configurations are compared by a test).
4. **The 1.x path is removed** from `tools/migrate_config.py` (roadmap, Theme M): a 1.x document
   is refused with a message that says to convert it with the tool of MiniDAQ 2.x first, which
   the release archive of 2.3.0 keeps.
5. **The server reads 3.0 only.** A 2.x document is refused, with the JSON Pointer of the
   version and a message that names the tool and `docs/migration-3.0.md`; nothing old is read
   with a guess (hazard H-04), as CR-0030 did for 1.x.

Not in this change: nodes as separate processes managed by the server (the nodes are the
senders; the server is the merging PC), a node's own configuration file, a topology that changes
during a run.

## Reason

With CR-0037, nodes exist only for the synthetic source, as two numbers inside `source`. The
multi-PC acquisition of Part XI (Chapters 41 to 43) needs a node to have its blocks, its clock,
its address and its loss timeout, for the UDP source as well, and a run record and a list-mode
file that name it. A 2.x key that silently became a part of a node would change a run without a
word, so the schema's major version changes, the old form is refused and a tool converts it.

## Impact analysis

### Requirements

Changed:

- **SRS-CFG-001** and **SRS-CFG-002**: the major version they accept becomes 3.
- **SRS-CFG-010**: the UDP settings it reads are the shared ones; the address and port are each
  node's.
- **SRS-CFG-014**: "...reject a document of schema version 2.x, and the keys that version 3.0
  moved, with a message that names `tools/migrate_config.py` and `docs/migration-3.0.md`."
- **SRS-CFG-015**: "The migration tool shall turn every 2.x acquisition configuration that the
  repository and the book have shown into a document that validates against schema 3.0, keeps
  every value of the old document at its new place and gives the same effective configuration,
  and refuse a 1.x document with a message that names the tool of MiniDAQ 2.x."

Withdrawn: **SRS-CFG-017** (`source.nodes`), replaced by the requirement below.

Added (configuration group):

- The acquisition configuration shall require a `topology` with 1 to 8 uniquely named nodes
  that together read every block of the scanner exactly once, each with a clock offset of at
  most 1 µs either way and, for the UDP source only, its own address and port, no two the same,
  and a loss timeout from 20 ms to 10 s, and report each violation with the JSON Pointer of the
  value and the block or node at fault.

Repeated: SRS-CFG-003, 004, 011 to 013, 016; SRS-MRG-006 and SRS-MRG-007 and SRS-SIM-025 with
nodes taken from the topology; SRS-PIPE-010 and SRS-PERF-020 with one node.

### Software items and safety class

`config` (class B): the topology, the new checks, the refusal of 2.x. `sim` (not shipped): the
node layout from the topology. `control` adapters (class B): the detector factory builds one
UDP receiver per node (with CR-0047). `tools` (not shipped): `migrate_config.py`. No item's class
or segregation changes.

### Risk

- H-04 (settings other than intended): the refusal of 2.x and the explicit conversion keep RC-11
  and RC-12 true; new cause: a block read by two nodes, or by none, would double or lose its
  coincidences without a word. Control: the topology check (requirement above), with a test for
  each violation.
- H-01: a block missing from the topology would never be read. Same control.
- No estimate changes.

### SOUP

None.

### Interfaces and data formats

Configuration schema 3.0, not compatible with 2.x: refused with the tool's name; converted by the
tool. `docs/architecture/acquisition-config.schema.json` gets version 3.0. The effective
configuration that `status`, the audit trail, the run record and the list-mode metadata copy is
of schema 3.0 from MiniDAQ 3.0; files written earlier keep theirs (MDQ-L1 files carry 2.x
configurations and are still read, CR-0046). Depends on CR-0044 (API 4.0's `configure`).

### Documents

The SRS; the risk file (H-04's new cause); the schema document 3.0 and its documentation;
`docs/migration-3.0.md` (configuration section); ADR X-b (why a topology, why the node names,
why every block listed rather than ranges); the configurations in `minidaq/configs/` and in the
book converted; the CHANGELOG; Chapters 6, 9, 38 and 41 where they show a configuration.

### Regulatory

The intended use does not change. A configuration that the device refuses to read with a guess
is the same principle as CR-0030; no safety-relevant function changes except the check of the
topology, which is added.

## Verification

- Unit tests of the configuration reader: a valid topology; each violation (a block twice, a
  block missing, two nodes on one port, `udp` with the synthetic source, a name that is not
  matched whole, an offset or timeout out of range) reported with its pointer; a 2.x document
  refused with the tool's name (the old form refused clearly).
- Tests of `tools/migrate_config.py`: every 2.x configuration in the repository and the book
  converted, validated against the schema 3.0 document, and its effective configuration equal to
  the 2.x one read by MiniDAQ 2.3.0's rules; a 1.x document refused with the message.
- `docs.interfaces`, the property tests of the node merge with the topology's nodes, the release
  checks with one node.

The tests that verify it include `Config.TheTopologyNamesItsNodesTheirBlocksAndClocks`,
`Config.EveryBlockIsReadByExactlyOneNode`, `Config.NodeNamesClocksTimeoutsAndCountsAreChecked`,
`Config.OnlyTheUdpSourceGivesItsNodesEndpointsAndNoTwoShareOne`,
`Config.AVersion2FileIsRefusedWithTheWayToConvertIt`,
`Config.KeysThatSchema3MovedAreRefusedInTheirOldPlaces` and
`Conversion.test_every_2x_configuration_converts_into_a_valid_3_0_document`.

## Implementation notes

- Requirement SRS-CFG-018 is the added one; SRS-CFG-017 is withdrawn (SRS version 41). ADR 0048.
- A node's blocks are written as block numbers or `[first, last]` ranges, both ends included;
  the reader expands them and checks the expanded list, so that the description's "every block
  listed" holds for the check while a one-PC file stays one line (`[[0, 71]]`).
- A node's `udp` object is optional for the UDP source: its address and port default to those of
  2.x (127.0.0.1, 7701), so that two nodes without endpoints are refused as sharing one.
- A 1.x file is refused by the reader with a message that names the tool of MiniDAQ 2.x, since
  this release's tool converts only 2.x.
- `tools/req_lint.py` reads a row whose text is "Withdrawn (CR-NNNN): ..." as a withdrawn
  requirement, as SRS section 1 defines it; no row had been withdrawn before.

## Decision

Approved on 2026-11-29 by the coordinator, under the software lead's standing delegation of
2026-11-23 ("I am the customer, you are the planner and builder, you approve and decide").
