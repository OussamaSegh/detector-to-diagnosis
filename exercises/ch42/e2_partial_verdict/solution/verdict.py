# SPDX-License-Identifier: MIT
"""The integrity verdict of a run of several readout nodes, and the explicit cut (Exercise 42.2)."""


def verdict(status, window_ps, delay_ps):
    losses, lost = [], []
    for n, node in enumerate(status.get("nodes") or []):
        if node.get("state") == "lost":
            losses.append({"counter": f"/nodes/{n}/lost", "count": 1})
            t_last = node.get("t_last_ps")
            lost.append({"node": n, "name": node.get("name"), "t_last_ps": t_last,
                         "complete_until_ps": None if t_last is None
                         else t_last - (window_ps + delay_ps)})
        foreign = node.get("foreign_singles", 0)
        if foreign:
            losses.append({"counter": f"/nodes/{n}/foreign_singles", "count": foreign})
    out = {"complete": status.get("fault") is None and not losses, "losses": losses}
    if lost:
        out["lost_nodes"] = lost
    return out


def cut(coincidences, v):
    """Only the coincidences formed with every node's singles; a person asks for this."""
    lost = v.get("lost_nodes", [])
    if not lost:
        return list(coincidences)
    untils = [n["complete_until_ps"] for n in lost]
    if any(u is None for u in untils):
        return []
    until = min(untils)
    return [c for c in coincidences if c[0][0] <= until]
