# SPDX-License-Identifier: MIT
"""The check of a schema 3.0 topology (Exercise 41.1): the starter."""
import re


def check(topology, blocks=72):
    problems = []
    nodes = topology.get("nodes", [])
    names = set()
    for n, node in enumerate(nodes):
        at = f"/nodes/{n}"
        name = node.get("name", "")
        if not re.match("[a-z0-9-]+", name):  # TODO: the whole name, at most 32 characters
            problems.append((f"{at}/name", "1 to 32 characters of a-z, 0-9 and '-'"))
        if name in names:
            problems.append((f"{at}/name", f"the name {name!r} is used twice"))
        names.add(name)
        seen = set()  # TODO: a block read by two nodes; every block read; ranges; offsets; udp
        for b in node.get("blocks", []):
            if b in seen:
                problems.append((f"{at}/blocks", f"block {b} is listed twice"))
            seen.add(b)
    return problems
