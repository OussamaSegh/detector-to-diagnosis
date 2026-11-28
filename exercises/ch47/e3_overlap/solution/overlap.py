# SPDX-License-Identifier: MIT
"""Exercise 47.3, a solution: a timeline of copies and kernels on CUDA streams.

The work is cut into `chunks` equal pieces; each piece is copied to the device (H2D), computed
(K) and copied back (D2H), in a stream of its own, chunk c in stream c mod `streams`. The device
has one compute engine and one or two copy engines: with two, one copies each way. An engine runs
its operations in the order the host issued them (first in, first out); an operation starts when
its engine is free and the previous operation of its stream has ended. The host issues the
operations chunk by chunk ("depth": H2D, K, D2H of chunk 0, then of chunk 1) or stage by stage
("breadth": every H2D, then every K, then every D2H).
"""
from dataclasses import dataclass


@dataclass(frozen=True)
class Op:
    stage: str  # "H2D", "K" or "D2H"
    chunk: int
    stream: int
    engine: str
    start: float
    end: float


def issue_order(chunks, order="depth"):
    """The (stage, chunk) pairs in the order the host issues them."""
    stages = ("H2D", "K", "D2H")
    if order == "depth":
        return [(s, c) for c in range(chunks) for s in stages]
    if order == "breadth":
        return [(s, c) for s in stages for c in range(chunks)]
    raise ValueError(f"order must be 'depth' or 'breadth', not {order!r}")


# [snippet:timeline]
def timeline(chunks, h2d, kernel, d2h, streams=1, copy_engines=2, order="depth"):
    """Every operation with its engine, start and end, in issue order."""
    if chunks < 1 or streams < 1 or copy_engines not in (1, 2):
        raise ValueError("chunks and streams must be at least 1, copy_engines 1 or 2")
    length = {"H2D": h2d / chunks, "K": kernel / chunks, "D2H": d2h / chunks}
    engine_of = {"H2D": "copy", "K": "compute", "D2H": "copy" if copy_engines == 1 else "copy back"}
    engine_free = {}
    stream_free = {}
    ops = []
    for stage, c in issue_order(chunks, order):
        stream = c % streams
        engine = engine_of[stage]
        start = max(engine_free.get(engine, 0.0), stream_free.get(stream, 0.0))
        end = start + length[stage]
        engine_free[engine] = end
        stream_free[stream] = end
        ops.append(Op(stage, c, stream, engine, start, end))
    return ops
# [/snippet:timeline]


def makespan(chunks, h2d, kernel, d2h, streams=1, copy_engines=2, order="depth"):
    """The time from the first operation's start to the last one's end."""
    return max(op.end for op in timeline(chunks, h2d, kernel, d2h, streams, copy_engines, order))


def best_case(h2d, kernel, d2h):
    """No schedule beats the busiest engine with two copy engines: the bound overlap approaches."""
    return max(h2d, kernel, d2h)
