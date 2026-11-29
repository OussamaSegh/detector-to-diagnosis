# SPDX-License-Identifier: MIT
"""A merge of the readout nodes' streams that waits for every node (Exercise 41.2; the reference of Exercise 41.4)."""
import heapq
import math


class Merge:
    def __init__(self, nodes):
        if nodes < 1:
            raise ValueError("a merge of no nodes")
        self.watermark = [None] * nodes  # None: the node has said nothing yet
        self.heap = []                   # (time, node, arrival order, single)
        self.order = 0
        self.late = 0

    def push(self, node, singles):
        for s in singles:
            w = self.watermark[node]
            if w is not None and s[0] < w:
                self.late += 1  # earlier than its own promise or its previous single
                continue
            heapq.heappush(self.heap, (s[0], node, self.order, s))
            self.order += 1
            self.watermark[node] = s[0]

    def advance(self, node, t):
        w = self.watermark[node]
        self.watermark[node] = t if w is None else max(w, t)

    def end(self, node):
        self.watermark[node] = math.inf

    def drain(self):
        if any(w is None for w in self.watermark):
            return []
        limit = min(self.watermark)
        out = []
        while self.heap and self.heap[0][0] < limit:  # strictly earlier: a node at `limit` may send more
            out.append(heapq.heappop(self.heap)[3])
        return out
