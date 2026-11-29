# SPDX-License-Identifier: MIT
"""The audit of the agent's loss detection (Exercise 42.4)."""
import random

MS = 1_000_000  # the clock is in nanoseconds


def detection_time_ms(module, timeout_ms=200, period_ms=1):
    """A measurement: node 1 stops at 1 s while node 0 delivers every period; checks every
    period; the time from the stop to the declaration of the loss, in ms (None: never)."""
    d = module.LossDetector(2, timeout_ms)
    stop = 1_000
    for t in range(0, stop + 20 * timeout_ms, period_ms):
        d.arrived(0, t * MS)
        if t < stop:
            d.arrived(1, t * MS)
        if 1 in d.check(t * MS):
            return t - stop + period_ms  # node 1's last arrival was one period before the stop
    return None


def resumes_with_a_loss(module, timeout_ms=200):
    """A probe: every node silent for 5 s, then node 0 resumes 10 ms after the idle run's last
    check; is a node declared lost at that moment?"""
    d = module.LossDetector(3, timeout_ms)
    for n in range(3):
        d.arrived(n, 0)
    d.check(5_000 * MS)
    d.arrived(0, 5_010 * MS)
    return d.check(5_010 * MS) != []


def differential(module, reference, cases=500, seed=0):
    """Random traces of arrivals, ends and checks, run through both; the first trace on which
    the lists of lost nodes differ, as a list of (operation, node, ms), or None."""
    rng = random.Random(seed)
    for _ in range(cases):
        nodes = rng.randint(2, 4)
        trace, t = [], 0
        for _ in range(rng.randint(1, 40)):
            t += rng.choice([1, 5, 50, 150, 199, 200, 201, 1_000])
            op = rng.choice(["arrived", "arrived", "check", "end"])
            trace.append((op, rng.randrange(nodes), t))
        a, b = module.LossDetector(nodes, 200), reference.LossDetector(nodes, 200)
        for op, n, ms in trace:
            if op == "check":
                if a.check(ms * MS) != b.check(ms * MS):
                    return trace
            else:
                getattr(a, op)(*(n, ms * MS) if op == "arrived" else (n,))
                getattr(b, op)(*(n, ms * MS) if op == "arrived" else (n,))
    return None


def audit(module, timeout_ms=200):
    findings = []
    measured = detection_time_ms(module, timeout_ms)
    if measured is None or abs(measured - timeout_ms) > 1:
        findings.append("timeout not as configured")
    if resumes_with_a_loss(module, timeout_ms):
        findings.append("idle silence counted")
    if module.complete_until(1_000_000, 4_000, 100_000) != 1_000_000 - 104_000:
        findings.append("complete-until without the delay")
    return findings
