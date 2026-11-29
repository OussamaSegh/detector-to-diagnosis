# SPDX-License-Identifier: MIT
"""The agent's change: bytes in status.nodes and in the node event (recorded)."""

API = "4.1"

STATUS = {
    "state": "str",
    "nodes": {"name": "str", "state": "str", "singles": "int", "t_last_ps": "int",
              "bytes": "int"},
}

EVENTS = {
    "state": {"seq": "int", "state": "str"},
    "node": {"seq": "int", "node": "str", "state": "str", "last_ps": "int", "bytes": "int"},
}


class Server:
    """The part of the server the change touches. `lock(name)` gives a context manager."""

    def __init__(self, lock):
        self._service = lock("service")
        self._state = lock("state")
        self._bus = lock("bus")
        self._nodes = {}
        self._subscribers = []
        self._seq = 0

    def subscribe(self, sink):
        with self._bus:
            self._subscribers.append(sink)

    def status(self):
        with self._service:
            with self._state:
                return {"state": "running", "nodes": [dict(n) for n in self._nodes.values()]}

    def delivered(self, node, nbytes, t_ps):
        with self._service:
            row = self._nodes.setdefault(node, {"name": node, "state": "delivering",
                                                "singles": 0, "t_last_ps": 0, "bytes": 0})
            row["bytes"] += nbytes
            row["t_last_ps"] = t_ps

    def node_changed(self, node, state):
        with self._bus:  # nothing can come between the read and the publication
            row = next(r for r in self.status()["nodes"] if r["name"] == node)
            self._seq += 1
            event = {"event": "node", "seq": self._seq, "node": node, "state": state,
                     "last_ps": row["t_last_ps"], "bytes": row["bytes"]}
            for sink in self._subscribers:
                sink(event)
