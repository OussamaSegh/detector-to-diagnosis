# SPDX-License-Identifier: MIT
"""Loads a merge implementation by path and replays node streams through it (given)."""
import importlib.util
import pathlib

HERE = pathlib.Path(__file__).resolve().parent


def load(which):
    """The Merge class of tests/agent/merge.py or tests/reference/merge.py."""
    spec = importlib.util.spec_from_file_location(f"merge_{which}", HERE / which / "merge.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.Merge


def replay(merge_class, nodes):
    """Round robin, one single at a time: node 0's first, node 1's first, ..., draining after
    each; then every node ends. Returns (merge, released singles)."""
    m = merge_class(len(nodes))
    out = []
    for i in range(max((len(s) for s in nodes), default=0)):
        for n, stream in enumerate(nodes):
            if i < len(stream):
                m.push(n, [stream[i]])
                out += m.drain()
    for n in range(len(nodes)):
        m.end(n)
    out += m.drain()
    return m, out


def oracle(nodes):
    """Every single, in time order; equal times in node order, then in each node's order."""
    return [x[3] for x in sorted((s[0], n, i, s) for n, ss in enumerate(nodes)
                                 for i, s in enumerate(ss))]
