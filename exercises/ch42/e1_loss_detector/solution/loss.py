# SPDX-License-Identifier: MIT
"""The loss detection of the node merge (Exercise 42.1)."""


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

    def end(self, node):
        if self.states[node] != "lost":
            self.states[node] = "ended"

    def state(self, node):
        return self.states[node]

    def check(self, now):
        self._start(now)
        open_ = [s not in ("lost", "ended") for s in self.states]
        quiet = [now - t >= self.timeout for t in self.last]
        another_delivers = any(o and not q for o, q in zip(open_, quiet))
        lost = []
        for n, (o, q) in enumerate(zip(open_, quiet)):
            if not o:
                continue
            if not q:
                self.states[n] = "delivering"
            elif not another_delivers:
                self.states[n] = "silent"
                self.last[n] = now  # silence counts only while another node delivers
            else:
                self.states[n] = "lost"
                lost.append(n)
        return lost
