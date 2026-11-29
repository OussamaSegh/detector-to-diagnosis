# SPDX-License-Identifier: MIT
"""The node merge, as the agent wrote it from draft 1 (Exercise 41.4)."""
import heapq
import math


class Merge:
    def __init__(self, nodes):
        self.watermark = [None] * nodes
        self.heap = []
        self.order = 0
        self.released = -math.inf
        self.late = 0

    def push(self, node, singles):
        for s in singles:
            if s[0] <= self.released:
                continue  # every node reached this time, so it is a repeat: skip it
            heapq.heappush(self.heap, (s[0], node, self.order, s))
            self.order += 1
            w = self.watermark[node]
            self.watermark[node] = s[0] if w is None else max(w, s[0])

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
        while self.heap and self.heap[0][0] <= limit:  # every node has reached this time
            t, _, _, s = heapq.heappop(self.heap)
            self.released = t
            out.append(s)
        return out
