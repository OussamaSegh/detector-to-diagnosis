# SPDX-License-Identifier: MIT
"""The loss detection of the node merge (Exercise 42.1): the starter."""


class LossDetector:
    def __init__(self, nodes, timeout_ns):
        self.timeout = timeout_ns
        self.last = [0] * nodes  # TODO: when does each node's clock start?
        self.states = ["delivering"] * nodes

    def arrived(self, node, now):
        self.last[node] = now

    def end(self, node):
        self.states[node] = "ended"

    def state(self, node):
        return self.states[node]

    def check(self, now):
        lost = []
        for n, t in enumerate(self.last):
            if now - t >= self.timeout:  # TODO: and while every node is silent?
                self.states[n] = "lost"
                lost.append(n)
        return lost
