#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Turns an acquisition configuration of schema 2.x into schema 3.0 (CR-0045).

MiniDAQ 3.0 refuses a 2.x file instead of guessing the readout nodes it meant (hazard H-04): a
file without a topology read with a default one would change the run without a word. This tool
makes the conversion explicit, prints what it changed, and checks its result against the schema
document.

    tools/migrate_config.py OLD.json                 # the 3.0 document on standard output
    tools/migrate_config.py OLD.json -o NEW.json     # written to a file
    tools/migrate_config.py OLD.json --in-place      # replaces the file (comments are lost)
    tools/migrate_config.py NEW.json --check         # exit 1 unless it validates against 3.0

The changes, the same as in docs/migration-3.0.md:

    schema_version                  "2.x" -> "3.0"
    topology                        required; a 2.x file for one PC is one node, "node-0",
                                    that reads every block
    source.nodes                    -> topology.nodes: that many nodes, node-0 to node-N, with the
                                    contiguous blocks that 2.2 gave them, and their clock offsets
    source.udp.address, .port       -> topology.nodes[0].udp

Every other key keeps its place and its value, and no default changes, so the converted file
gives the run the same effective configuration. Comments, which the server allows, are removed
(JSON has none); the tool says so when it drops any.

A 1.x file is refused: convert it first with the tool of MiniDAQ 2.x (the release 2.3.0 archive
keeps it), as docs/migration-2.0.md says. The 1.x path was removed in 3.0 (roadmap, Theme M).
"""
import argparse
import copy
import json
import pathlib
import re
import sys

SCHEMA = pathlib.Path(__file__).resolve().parent.parent / "docs/architecture/acquisition-config.schema.json"
VERSION = "3.0"
BLOCKS = 72  # the scanner's detector blocks (minidaq/core/geometry.hpp)
HARDWARE_KEYS = {"backend", "boards"}
CALIBRATION_KEYS = {"crystals", "coefficients", "procedure"}


class MigrationError(Exception):
    pass


def strip_comments(text):
    """The text without // and /* */ comments outside strings, and whether there were any."""
    out, i, n, found = [], 0, len(text), False
    while i < n:
        c = text[i]
        if c == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("//", i):
            found = True
            while i < n and text[i] != "\n":
                i += 1
        elif text.startswith("/*", i):
            found = True
            end = text.find("*/", i + 2)
            i = n if end < 0 else end + 2
        else:
            out.append(c)
            i += 1
    return "".join(out), found


def is_acquisition_config(doc):
    """True for an acquisition configuration, false for a hardware description or a calibration
    table, which have schema versions of their own and are not changed by 3.0."""
    return isinstance(doc, dict) and "schema_version" in doc and not (
        HARDWARE_KEYS & doc.keys() or CALIBRATION_KEYS & doc.keys())


def contiguous_blocks(count):
    """The blocks of each of `count` nodes as schema 2.2 divided them (NodeLayout::contiguous:
    block b is read by node b * count // 72), each as one [first, last] range."""
    ranges = []
    for node in range(count):
        mine = [b for b in range(BLOCKS) if b * count // BLOCKS == node]
        ranges.append([[mine[0], mine[-1]]])
    return ranges


def migrate(doc):
    """(the 3.0 document, [what changed]) for a 2.x document; MigrationError if it is not one."""
    if not is_acquisition_config(doc):
        raise MigrationError("not an acquisition configuration (no schema_version, or a hardware "
                             "description or calibration table, which 3.0 does not change)")
    version = doc["schema_version"]
    if not isinstance(version, str) or not re.fullmatch(r"\d+\.\d+", version):
        raise MigrationError(f"schema_version {version!r} is not of the form MAJOR.MINOR")
    major = version.split(".")[0]
    if major == "1":
        raise MigrationError(f"schema_version {version} is 1.x: convert it to 2.0 first with "
                             "tools/migrate_config.py of MiniDAQ 2.x (docs/migration-2.0.md)")
    if major != "2":
        raise MigrationError(f"schema_version {version} is not 2.x: nothing to convert")
    new = copy.deepcopy(doc)
    changes = [f"/schema_version: {version} -> {VERSION}"]
    new["schema_version"] = VERSION
    if "topology" in new:
        raise MigrationError("/topology is there already: the file mixes 2.x and 3.0")
    source = new.get("source")
    if not isinstance(source, dict):
        raise MigrationError("/source is missing or not an object (2.0 requires it)")
    nodes = source.pop("nodes", None)
    if nodes is None:
        topology = {"nodes": [{"name": "node-0", "blocks": [[0, BLOCKS - 1]]}]}
        changes.append("/topology: one node, node-0, that reads every block (a 2.x file for one PC)")
    else:
        if not isinstance(nodes, dict) or not isinstance(nodes.get("count", 1), int):
            raise MigrationError("/source/nodes is not a 2.2 nodes object")
        count = nodes.get("count", 1)
        offsets = nodes.get("clock_offsets_ps", [0] * count)
        if not 1 <= count <= 8 or not isinstance(offsets, list) or len(offsets) != count:
            raise MigrationError("/source/nodes: a count from 1 to 8 and one offset per node")
        topology = {"nodes": []}
        for i, blocks in enumerate(contiguous_blocks(count)):
            node = {"name": f"node-{i}", "blocks": blocks}
            if offsets[i] != 0:
                node["clock_offset_ps"] = offsets[i]
            topology["nodes"].append(node)
        changes.append(f"/source/nodes -> /topology/nodes: {count} nodes with the blocks 2.2 gave them")
    udp = source.get("udp")
    if isinstance(udp, dict):
        endpoint = {k: udp.pop(k) for k in ("address", "port") if k in udp}
        if endpoint:
            if len(topology["nodes"]) != 1:
                raise MigrationError("/source/udp: one endpoint and several nodes")
            topology["nodes"][0]["udp"] = endpoint
            for k in endpoint:
                changes.append(f"/source/udp/{k} -> /topology/nodes/0/udp/{k}")
        if not udp:
            del source["udp"]
            changes.append("/source/udp: empty after the move, removed")
    # topology after source, as the documentation writes it.
    ordered = {}
    for k, v in new.items():
        ordered[k] = v
        if k == "source":
            ordered["topology"] = topology
    return ordered, changes


def matches(pattern, value):
    """A JSON Schema pattern applied to a whole value. A pattern anchored at both ends is matched
    with re.fullmatch (coding standard 3.6): with re.search, "$" also matches before a final
    newline, so "node-1\\n" would pass "^[a-z0-9-]+$"."""
    if pattern.startswith("^") and pattern.endswith("$"):
        return re.fullmatch(pattern[1:-1], value) is not None
    return re.search(pattern, value) is not None


def validate(doc, schema=None, at=""):
    """[error] of doc against the schema document: the keywords it uses (type, properties,
    required, additionalProperties false, enum, minimum, maximum, pattern), nothing else."""
    if schema is None:
        schema = json.loads(SCHEMA.read_text())
    errors = []
    if "oneOf" in schema:  # a block number or a [first, last] range
        if not any(not validate(doc, option, at) for option in schema["oneOf"]):
            return [f"{at}: matches none of the allowed forms"]
        return []
    types = {"object": dict, "string": str, "boolean": bool, "array": list}
    kind = schema.get("type")
    if kind == "integer":
        if isinstance(doc, bool) or not isinstance(doc, int):
            return [f"{at or '/'}: must be an integer"]
    elif kind == "number":
        if isinstance(doc, bool) or not isinstance(doc, (int, float)):
            return [f"{at or '/'}: must be a number"]
    elif kind in types and not isinstance(doc, types[kind]):
        return [f"{at or '/'}: must be of type {kind}"]
    if "enum" in schema and doc not in schema["enum"]:
        errors.append(f"{at or '/'}: must be one of {schema['enum']}")
    if "minimum" in schema and isinstance(doc, (int, float)) and doc < schema["minimum"]:
        errors.append(f"{at}: below the minimum {schema['minimum']}")
    if "maximum" in schema and isinstance(doc, (int, float)) and doc > schema["maximum"]:
        errors.append(f"{at}: above the maximum {schema['maximum']}")
    if "pattern" in schema and isinstance(doc, str) and not matches(schema["pattern"], doc):
        errors.append(f"{at}: does not match {schema['pattern']}")
    if isinstance(doc, list):
        if len(doc) < schema.get("minItems", 0) or len(doc) > schema.get("maxItems", len(doc)):
            errors.append(f"{at}: has {len(doc)} items, outside its bounds")
        if "items" in schema:
            for i, item in enumerate(doc):
                errors += validate(item, schema["items"], f"{at}/{i}")
    if isinstance(doc, dict):
        props = schema.get("properties", {})
        for key in schema.get("required", []):
            if key not in doc:
                errors.append(f"{at}/{key}: is required")
        for key, value in doc.items():
            if key in props:
                errors += validate(value, props[key], f"{at}/{key}")
            elif schema.get("additionalProperties") is False:
                errors.append(f"{at}/{key}: unknown key")
    return errors


def dumps(doc, indent=0):
    """JSON as json.dumps(indent=2) writes it, except that a list of numbers or of such lists
    stays on one line, so that a node's blocks read [[0, 35]]."""
    pad = " " * indent
    def flat(v):
        return isinstance(v, list) and all(
            isinstance(x, (int, float)) or (isinstance(x, list) and all(isinstance(y, (int, float)) for y in x))
            for x in v)
    if isinstance(doc, dict) and doc:
        items = [f'{pad}  {json.dumps(k)}: {dumps(v, indent + 2)}' for k, v in doc.items()]
        return "{\n" + ",\n".join(items) + f"\n{pad}}}"
    if isinstance(doc, list) and doc and not flat(doc):
        items = [f"{pad}  {dumps(v, indent + 2)}" for v in doc]
        return "[\n" + ",\n".join(items) + f"\n{pad}]"
    return json.dumps(doc)


# CR-0048: the members whose paths the server confines to its data root.
CONFINED = (("output", "directory"), ("calibration", "file"), ("rt_profile_file",))


def outside_root(doc, root):
    """The paths of doc that a server with this data root would refuse, as messages."""
    root = pathlib.Path(root).resolve()
    found = []
    for keys in CONFINED:
        value = doc
        for k in keys:
            value = value.get(k) if isinstance(value, dict) else None
        if not isinstance(value, str) or not value:
            continue
        p = pathlib.PurePosixPath(value)
        member = "/" + "/".join(keys)
        if ".." in p.parts:
            found.append(f"{member}: {value!r} has a '..' component, which the server refuses")
            continue
        resolved = (root / p).resolve()
        if resolved != root and root not in resolved.parents:
            found.append(f"{member}: {value!r} is outside the data root {root}")
    return found


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file", type=pathlib.Path)
    out = ap.add_mutually_exclusive_group()
    out.add_argument("-o", "--output", type=pathlib.Path)
    out.add_argument("--in-place", action="store_true")
    out.add_argument("--check", action="store_true", help="validate against schema 3.0 only")
    ap.add_argument("--data-root", type=pathlib.Path,
                    help="also name each path that a server with this data root refuses (CR-0048)")
    args = ap.parse_args(argv)
    text, had_comments = strip_comments(args.file.read_text())
    try:
        doc = json.loads(text)
    except json.JSONDecodeError as e:
        print(f"{args.file}: not valid JSON: {e}", file=sys.stderr)
        return 2
    if args.check:
        errors = validate(doc) + (outside_root(doc, args.data_root) if args.data_root else [])
        for e in errors:
            print(f"{args.file}: {e}", file=sys.stderr)
        return 1 if errors else 0
    try:
        new, changes = migrate(doc)
    except MigrationError as e:
        print(f"{args.file}: {e}", file=sys.stderr)
        return 1
    errors = validate(new)
    if errors:
        for e in errors:
            print(f"{args.file}: the converted document does not validate: {e}", file=sys.stderr)
        return 1
    for c in changes:
        print(f"{args.file}: {c}", file=sys.stderr)
    for w in outside_root(new, args.data_root) if args.data_root else []:
        print(f"{args.file}: warning: {w}", file=sys.stderr)
    if had_comments:
        print(f"{args.file}: comments removed; add them again where they matter", file=sys.stderr)
    result = dumps(new) + "\n"
    target = args.file if args.in_place else args.output
    if target:
        target.write_text(result)
    else:
        sys.stdout.write(result)
    return 0


if __name__ == "__main__":
    sys.exit(main())
