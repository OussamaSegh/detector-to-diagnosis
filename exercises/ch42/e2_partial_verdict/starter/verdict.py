# SPDX-License-Identifier: MIT
"""The integrity verdict of a run of several readout nodes (Exercise 42.2): the starter."""


def verdict(status, window_ps, delay_ps):
    losses, lost = [], []
    for n, node in enumerate(status.get("nodes") or []):
        if node.get("state") == "lost":
            losses.append({"counter": f"/nodes/{n}/lost", "count": 1})
            lost.append({"node": n, "name": node.get("name"), "t_last_ps": node.get("t_last_ps"),
                         "complete_until_ps": node.get("t_last_ps", 0) - window_ps})  # TODO
        # TODO: a single of a crystal its node does not read
    out = {"complete": not losses, "losses": losses}  # TODO: a fault
    if lost:
        out["lost_nodes"] = lost
    return out


def cut(coincidences, v):
    lost = v.get("lost_nodes", [])
    if not lost:
        return list(coincidences)
    until = lost[0]["complete_until_ps"]  # TODO: which node governs?
    return [c for c in coincidences if c[0][0] <= until]
