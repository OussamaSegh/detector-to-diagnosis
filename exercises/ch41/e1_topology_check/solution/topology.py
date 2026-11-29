# SPDX-License-Identifier: MIT
"""The check of a schema 3.0 topology (Exercise 41.1)."""
import re

NAME = re.compile(r"[a-z0-9-]{1,32}")
MAX_NODES = 8
MAX_OFFSET_PS = 1_000_000


def _is_int(v):
    return isinstance(v, int) and not isinstance(v, bool)


def _blocks_of(spec, path, blocks, problems):
    """The block numbers a node's `blocks` names, in order, with the problems of its form."""
    if not isinstance(spec, list) or not spec:
        problems.append((path, "a non-empty list of blocks and [first, last] ranges"))
        return []
    out = []
    for i, item in enumerate(spec):
        at = f"{path}/{i}"
        if _is_int(item):
            first = last = item
        elif (isinstance(item, list) and len(item) == 2 and _is_int(item[0])
              and _is_int(item[1])):
            first, last = item
            if first > last:
                problems.append((at, f"the range [{first}, {last}] is empty"))
                continue
        else:
            problems.append((at, "a block number or a [first, last] range"))
            continue
        if first < 0 or last >= blocks:
            problems.append((at, f"blocks are 0 to {blocks - 1}"))
            continue
        out += [(b, at) for b in range(first, last + 1)]
    return out


def check(topology, blocks=72):
    problems = []
    nodes = topology.get("nodes") if isinstance(topology, dict) else None
    if not isinstance(nodes, list) or not 1 <= len(nodes) <= MAX_NODES:
        return [("/nodes", f"a list of 1 to {MAX_NODES} nodes")]
    names, reader, endpoints = set(), {}, {}
    for n, node in enumerate(nodes):
        at = f"/nodes/{n}"
        if not isinstance(node, dict):
            problems.append((at, "a node is an object"))
            continue
        name = node.get("name")
        if not isinstance(name, str) or not NAME.fullmatch(name):
            problems.append((f"{at}/name", "1 to 32 characters of a-z, 0-9 and '-'"))
        elif name in names:
            problems.append((f"{at}/name", f"the name {name!r} is used twice"))
        else:
            names.add(name)
        for b, where in _blocks_of(node.get("blocks"), f"{at}/blocks", blocks, problems):
            if b in reader:
                problems.append((where, f"block {b} is already read by node {reader[b]}"))
            else:
                reader[b] = n
        if "clock_offset_ps" in node:
            o = node["clock_offset_ps"]
            if not _is_int(o) or abs(o) > MAX_OFFSET_PS:
                problems.append((f"{at}/clock_offset_ps",
                                 f"an integer from -{MAX_OFFSET_PS} to {MAX_OFFSET_PS}"))
        udp = node.get("udp")
        if isinstance(udp, dict):
            key = (udp.get("address", "127.0.0.1"), udp.get("port", 7701))
            if key in endpoints:
                problems.append((f"{at}/udp", f"node {endpoints[key]} already listens on "
                                              f"{key[0]}:{key[1]}"))
            else:
                endpoints[key] = n
    unread = [b for b in range(blocks) if b not in reader]
    if unread:
        problems.append(("/nodes", f"block {unread[0]} is read by no node"
                                   + (f" ({len(unread)} blocks are not read)" if len(unread) > 1 else "")))
    return problems
