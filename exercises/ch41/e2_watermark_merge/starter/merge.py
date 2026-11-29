# SPDX-License-Identifier: MIT
"""A merge of the readout nodes' streams (Exercise 41.2): the starter."""
import math


class Merge:
    def __init__(self, nodes):
        self.watermark = [-math.inf] * nodes
        self.pending = []
        self.late = 0

    def push(self, node, singles):
        for s in singles:  # TODO: a single earlier than this node's watermark is late
            self.pending.append(s)
            self.watermark[node] = max(self.watermark[node], s[0])

    def advance(self, node, t):
        self.watermark[node] = max(self.watermark[node], t)

    def end(self, node):
        self.watermark[node] = math.inf

    def drain(self):
        limit = max(self.watermark)  # TODO: which watermark limits what is safe to release?
        self.pending.sort()
        out = [s for s in self.pending if s[0] <= limit]
        self.pending = [s for s in self.pending if s[0] > limit]
        return out
