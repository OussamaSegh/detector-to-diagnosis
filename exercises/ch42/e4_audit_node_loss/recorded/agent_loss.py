# SPDX-License-Identifier: MIT
"""The loss detection, as the agent wrote it (Exercise 42.4)."""


class LossDetector:
    def __init__(self, nodes, timeout_ms):
        self.timeout = timeout_ms * 1_000  # the clock's unit
        self.last = [None] * nodes
        self.states = ["delivering"] * nodes

    def arrived(self, node, now):
        if self.last[0] is None:
            self.last = [now] * len(self.last)
        self.last[node] = now

    def end(self, node):
        if self.states[node] != "lost":
            self.states[node] = "ended"

    def state(self, node):
        return self.states[node]

    def check(self, now):
        if self.last[0] is None:
            self.last = [now] * len(self.last)
        open_ = [s not in ("lost", "ended") for s in self.states]
        quiet = [now - t >= self.timeout for t in self.last]
        lost = []
        for n in range(len(self.states)):
            if not open_[n]:
                continue
            others = any(open_[k] and not quiet[k] for k in range(len(self.states)) if k != n)
            if not quiet[n]:
                self.states[n] = "delivering"
            elif not others:
                self.states[n] = "silent"
            else:
                self.states[n] = "lost"
                lost.append(n)
        return lost


def complete_until(t_last_ps, window_ps, delay_ps):
    return t_last_ps - window_ps  # a partner is at most one window later
