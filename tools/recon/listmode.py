# SPDX-License-Identifier: MIT
"""The coincidences of list-mode files, as numpy arrays: MDQ-L2 (docs/formats/mdq-l2.md) and the
MDQ-L1 files of earlier releases (docs/formats/mdq-l1.md), which have no readout nodes.

The reader checks what the C++ reader checks: the magic numbers, the version and its record size
(16 bytes in an MDQ-L1 file, 20 in an MDQ-L2 file, any other pair refused), both CRC-32s of every
block (zlib's CRC is the same one, IEEE 802.3) and the sequence of blocks. A damaged file is an
error here, not a partial result: the corrections of Chapter 27 are computed once per run, and a
run with a hole in it needs a person, not a guess.
"""
import json
import pathlib
import zlib

import numpy as np

FILE_MAGIC = b"MDQL\r\n\x1a\n"
BLOCK_MAGIC = b"MDQB"
TAG_CRYSTAL = 0x7FFF
DELAYED_BIT = 0x8000
ENERGY_LSB_KEV = 1.0 / 32.0
NO_NODE = 0xFF

# [snippet:record]
RECORD = np.dtype([("time_offset", "<u4"), ("crystal_a", "<u2"), ("crystal_b", "<u2"),
                   ("dt_ps", "<i4"), ("energy_a", "<u2"), ("energy_b", "<u2"),
                   ("node_a", "u1"), ("node_b", "u1"), ("reserved", "<u2")])
# [/snippet:record]
RECORD_L1 = np.dtype([("time_offset", "<u4"), ("crystal_a", "<u2"), ("crystal_b", "<u2"),
                      ("dt_ps", "<i4"), ("energy_a", "<u2"), ("energy_b", "<u2")])
RECORDS = {2: RECORD, 1: RECORD_L1}  # by major version


class FormatError(ValueError):
    """A list-mode file that is not a valid MDQ-L2 or MDQ-L1 file."""


def _u32(b, at):
    return int.from_bytes(b[at:at + 4], "little")


def read_file(path):
    """(metadata dict, coincidences dict of arrays) of one list-mode file.

    The arrays: time_ps (int64, the earlier single's time), crystal_a and crystal_b (int32, the
    earlier and the later single), delayed (bool), dt_ps (int32), energy_a_kev and energy_b_kev
    (float32), node_a and node_b (uint8, the readout node of each single; NO_NODE in an MDQ-L1
    file). Tags are left out."""
    raw = pathlib.Path(path).read_bytes()
    if raw[:8] != FILE_MAGIC:
        raise FormatError(f"{path}: not a list-mode file")
    major = int.from_bytes(raw[8:10], "little")
    if major not in RECORDS:
        raise FormatError(f"{path}: version {major}, this reader reads 1 and 2")
    dtype = RECORDS[major]
    size = dtype.itemsize
    header_bytes, meta_bytes = _u32(raw, 12), _u32(raw, 16)
    if _u32(raw, header_bytes - 8) != zlib.crc32(raw[:header_bytes - 8]):
        raise FormatError(f"{path}: file header CRC")
    if _u32(raw, 24) != size:
        raise FormatError(f"{path}: records of {_u32(raw, 24)} bytes in a version {major} file")
    meta = json.loads(raw[32:32 + meta_bytes].decode("utf-8"))
    parts = []
    bases = []
    at, seq = header_bytes, 0
    while at < len(raw):
        h = raw[at:at + 32]
        if len(h) < 32 or h[:4] != BLOCK_MAGIC:
            raise FormatError(f"{path}: block {seq} at byte {at}: no block header")
        if _u32(h, 28) != zlib.crc32(h[:28]):
            raise FormatError(f"{path}: block {seq}: header CRC")
        if _u32(h, 4) != seq:
            raise FormatError(f"{path}: block {seq}: sequence {_u32(h, 4)}")
        n = _u32(h, 8)
        body = raw[at + 32:at + 32 + size * n]
        if len(body) != size * n or _u32(h, 24) != zlib.crc32(body):
            raise FormatError(f"{path}: block {seq}: records CRC")
        parts.append(np.frombuffer(body, dtype=dtype))
        bases.append(np.full(n, int.from_bytes(h[16:24], "little", signed=True), dtype=np.int64))
        at += 32 + size * n
        seq += 1
    rec = np.concatenate(parts) if parts else np.zeros(0, dtype=dtype)
    base = np.concatenate(bases) if bases else np.zeros(0, dtype=np.int64)
    a = rec["crystal_a"]
    event = (a & ~np.uint16(DELAYED_BIT)) != TAG_CRYSTAL
    rec, base = rec[event], base[event]
    a = rec["crystal_a"]
    return meta, {
        "time_ps": base + rec["time_offset"].astype(np.int64),
        "crystal_a": (a & ~np.uint16(DELAYED_BIT)).astype(np.int32),
        "crystal_b": rec["crystal_b"].astype(np.int32),
        "delayed": (a & np.uint16(DELAYED_BIT)) != 0,
        "dt_ps": rec["dt_ps"].astype(np.int32),
        "energy_a_kev": rec["energy_a"].astype(np.float32) * np.float32(ENERGY_LSB_KEV),
        "energy_b_kev": rec["energy_b"].astype(np.float32) * np.float32(ENERGY_LSB_KEV),
        "node_a": _nodes(rec, "node_a"),
        "node_b": _nodes(rec, "node_b"),
    }


def _nodes(rec, name):
    if name in rec.dtype.names:
        return rec[name].copy()
    return np.full(len(rec), NO_NODE, dtype=np.uint8)


def read_run(record_path):
    """(run record dict, coincidences) of a whole run, from its .run.json: every file it lists, in
    order, joined."""
    record_path = pathlib.Path(record_path)
    record = json.loads(record_path.read_text())
    parts = [read_file(record_path.parent / f)[1] for f in record["files"]]
    if not parts:
        raise FormatError(f"{record_path}: the run has no files")
    joined = {k: np.concatenate([p[k] for p in parts]) for k in parts[0]}
    return record, joined
