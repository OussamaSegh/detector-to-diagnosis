# SPDX-License-Identifier: MIT
"""The change under review (Exercise 42.3): the loss detection, with its changed lines marked."""


class LossDetector:
    def __init__(self, nodes, timeout_ns):
        self.timeout = timeout_ns
        self.last = [None] * nodes
        self.states = ["delivering"] * nodes

    def _start(self, now):
        if self.last[0] is None:
            self.last = [now] * len(self.last)

    def arrived(self, node, now):
        self._start(now)
        self.last[node] = now

    def check(self, now):
        self._start(now)
        open_ = [s != "lost" for s in self.states]  # changed
        quiet = [now - t >= self.timeout for t in self.last]  # changed
        another_delivers = any(o and not q for o, q in zip(open_, quiet))  # changed
        lost = []
        for n, (o, q) in enumerate(zip(open_, quiet)):
            if not o:
                continue
            if not q:
                self.states[n] = "delivering"
            elif not another_delivers:  # changed
                self.states[n] = "silent"
                self.last[n] = now
            else:
                self.states[n] = "lost"
                lost.append(n)
        return lost
