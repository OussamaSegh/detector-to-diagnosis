# SPDX-License-Identifier: MIT
"""Two test suites of the change, as functions of the module under test (given)."""
MS = 1_000_000


def weak(m):
    """The tests the change came with: a node stops and is lost, eventually."""
    d = m.LossDetector(2, 200 * MS)
    d.arrived(0, 0)
    d.arrived(1, 0)
    d.arrived(0, 500 * MS)
    return d.check(500 * MS) == [1]


def strong(m):
    """The boundary, the idle run and the resumption, as SRS-MRG-008 states them."""
    d = m.LossDetector(2, 200 * MS)
    d.arrived(0, 0)
    d.arrived(1, 0)
    d.arrived(0, 199 * MS)
    if d.check(199 * MS) != []:
        return False
    d.arrived(0, 200 * MS)
    if d.check(200 * MS) != [1] or d.check(210 * MS) != []:
        return False
    idle = m.LossDetector(3, 200 * MS)
    idle.arrived(0, 0)
    if idle.check(5_000 * MS) != [] or idle.states != ["silent"] * 3:
        return False
    idle.arrived(0, 5_100 * MS)
    if idle.check(5_199 * MS) != []:
        return False
    idle.arrived(0, 5_199 * MS)
    return idle.check(5_200 * MS) == [1, 2]
