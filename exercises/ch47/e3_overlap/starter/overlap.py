# SPDX-License-Identifier: MIT
"""Exercise 47.3, the starter: a timeline that ignores streams and engines.

TODO: an operation starts when its engine is free AND the previous operation of its stream has
ended, not when the previous operation of the whole program has. See the README for the model.
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class Op:
    stage: str
    chunk: int
    stream: int
    engine: str
    start: float
    end: float


def issue_order(chunks, order="depth"):
    stages = ("H2D", "K", "D2H")
    if order == "depth":
        return [(s, c) for c in range(chunks) for s in stages]
    if order == "breadth":
        return [(s, c) for s in stages for c in range(chunks)]
    raise ValueError(f"order must be 'depth' or 'breadth', not {order!r}")


def timeline(chunks, h2d, kernel, d2h, streams=1, copy_engines=2, order="depth"):
    length = {"H2D": h2d / chunks, "K": kernel / chunks, "D2H": d2h / chunks}
    now = 0.0
    ops = []
    for stage, c in issue_order(chunks, order):
        ops.append(Op(stage, c, c % streams, "device", now, now + length[stage]))
        now += length[stage]
    return ops


def makespan(chunks, h2d, kernel, d2h, streams=1, copy_engines=2, order="depth"):
    return max(op.end for op in timeline(chunks, h2d, kernel, d2h, streams, copy_engines, order))


def best_case(h2d, kernel, d2h):
    return h2d + kernel + d2h
