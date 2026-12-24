# Migrating to MiniDAQ 3.0

MiniDAQ 3.0 is built for acquisition at scale: a scanner read by several acquisition PCs, the
readout nodes. Three interfaces change once, on purpose, and every old form is refused with a
message that points here; nothing old is read with a guess (hazard H-04).

- The acquisition configuration becomes **schema 3.0**, with a required topology of readout
  nodes (CR-0045, ADR 0048).
- The control API becomes **4.0**, with pushed events (CR-0044, ADR 0047).
- The list-mode format becomes **MDQ-L2**, whose records name the readout node of each single
  (CR-0046, ADR 0049). MDQ-L1 files are still read.

The loss of a readout node during a run is new behaviour, described at the end (CR-0047,
ADR 0050). The hardware description (1.1), the calibration table (1.0) and the readout formats
(MDQ-P1 and the readout packet) do not change.

## Acquisition configurations: schema 2.x to 3.0

Convert a file with the migration tool, which says what it changed and checks the result
against `docs/architecture/acquisition-config.schema.json`:

```text
tools/migrate_config.py old.json -o new.json
tools/migrate_config.py old.json --in-place     # comments, which JSON lacks, are removed
tools/migrate_config.py new.json --check        # validate a file against schema 3.0
```

| 2.x | 3.0 | Why |
|---|---|---|
| `"schema_version": "2.x"` | `"schema_version": "3.0"` | A 2.x file is refused, not read with a default topology that would change the run without a word (H-04). |
| no topology: one PC reads every block | `topology` required; a file for one PC has one node, `node-0`, with `"blocks": [[0, 71]]` | Which PC reads which blocks is part of what a run is. |
| `source.nodes` (2.2: a count and clock offsets) | `topology.nodes`: that many nodes, `node-0` to `node-N`, with the contiguous blocks 2.2 gave them and their `clock_offset_ps` | Each node is named, and its blocks are stated, not implied by the count. |
| `source.udp.address`, `source.udp.port` | `topology.nodes[0].udp.address`, `.port` | With several nodes, each stream arrives on its own address and port. The other `source.udp` settings stay where they were and apply to every node. |
| (none) | `topology.loss_timeout_ms`, 20 to 10,000, default 200 | How long a node may be silent while another delivers before it is lost (CR-0047). |

Every other key keeps its place, its name and its meaning, including `output.directory`,
`calibration.file` and `rt_profile_file`; no default changes, so a converted file gives the
same run. One thing a converted file may still need (CR-0048): those three paths must now be
below the server's data root, `--data-root` or its working directory, which is `/var/lib/minidaq`
under the shipped unit; a relative path is taken below it, and `..` or a link that leaves it is
refused at `configure`. Move the directory or the files below the root, or give the server the
root they are in; `tools/migrate_config.py FILE --data-root DIR` names each path that the server
with that root would refuse. A node's blocks are block numbers or `[first, last]` ranges, both ends included; the
nodes together must read every block exactly once, with unique names of `a-z`, `0-9` and `-`.

A topology of two nodes, for example:

```json
"topology": {
  "loss_timeout_ms": 200,
  "nodes": [
    {"name": "east", "blocks": [[0, 35]], "udp": {"address": "192.0.2.10", "port": 7701}},
    {"name": "west", "blocks": [[36, 71]], "clock_offset_ps": -1200,
     "udp": {"address": "192.0.2.11", "port": 7701}}
  ]
}
```

**A 1.x file is refused**, with a message that names the tool of MiniDAQ 2.x: the conversion
from schema 1.x was removed in 3.0. Convert such a file with the `tools/migrate_config.py` of
release 2.3.0 first, as [docs/migration-2.0.md](migration-2.0.md) says, then with this one.

## Control clients: API 3.x to 4.0

Every request names `"api": "4.0"` (any 4.x is accepted); a request with another major version
is refused with the code `unsupported_api` and a message that names this document. Every
command, parameter, error code and status field of 3.1 keeps its name and meaning, so a 3.x
client needs its version string changed. A client that sends a configuration must also convert the
document to schema 3.0.

What is new, in [docs/formats/control-api.md](formats/control-api.md):

- **Events.** `subscribe` with a list of kinds (`state`, `fault`, `integrity`, `node`, `audit`)
  returns a snapshot and a sequence number; from then on the server sends one event line per
  change, with nothing missed between the snapshot and the first event. `unsubscribe` ends it.
  A client that does not read loses events, and is told so by one `events_lost` line.
- **Order.** A command's response comes after the events the command caused, and at the end of
  a run the `integrity` event comes before the `state` event. A client waits for an event
  instead of polling `status`; `minidaq_ctl wait` does, and `minidaq_ctl events` prints them.
- **`status.nodes`**: each readout node of a topology of several, with its state, its singles
  and its last delivered time; `null` for one node.

## List-mode files: MDQ-L1 to MDQ-L2

MiniDAQ 3.0 writes MDQ-L2 only, for one node or several
([docs/formats/mdq-l2.md](formats/mdq-l2.md)). A record is 20 bytes, the MDQ-L1 record followed
by `node_a` and `node_b`, the readout nodes of its two singles, and a reserved u16; the major
version is 2. The metadata states the topology, and the run record's format is
`"MDQ-L2 run record"`.

- **Readers of MiniDAQ 3.0** (the C++ reader, `minidaq_listmode`, the analysis package, the
  reconstruction tool's reader) read both versions. They take the record size from the major
  version and refuse a file whose record size is not that version's. An MDQ-L1 file's nodes are
  unknown (`0xFF`).
- **A reader of 2.x refuses an MDQ-L2 file** by its major version, as it must. Read new files
  with the tools of 3.0.
- `minidaq_listmode verify` also checks each record's nodes against the topology in the
  metadata and fails a file with a mismatch; it says when a file has no topology to check.
- A new tag kind, 3, `node_lost`, names a readout node whose singles end there.

## A lost readout node (new in 3.0)

With several nodes, a node from which nothing arrives for `loss_timeout_ms` while another node
delivers is **lost**. The server then:

1. stops the run as a stop command does, so that the other nodes' data is drained, and closes
   the files with a run record whose integrity verdict is incomplete and names the node, its
   last delivered time `t_last_ps` and the time `complete_until_ps` up to which the run's
   coincidences are complete;
2. records `node_lost` in the audit trail, sends a `node` event and writes a `node_lost` tag
   into the list-mode data;
3. enters the fault state with the fault `node <name> lost`, which an operator acknowledges
   with `reset` before the next run.

The QC report fails such a run and names the node. A scan that lost a node is repeated, or used
in part up to `complete_until_ps` by a person's explicit decision: MiniDAQ 3.0 does not cut a
run itself. A node silent while every node is silent is not lost: the run is idle.
