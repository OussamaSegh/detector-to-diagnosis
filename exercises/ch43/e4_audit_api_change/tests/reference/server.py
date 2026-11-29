# SPDX-License-Identifier: MIT
"""A reference change written from the rules: bytes added, nothing renamed."""

API = "4.1"

STATUS = {
    "state": "str",
    "nodes": {"name": "str", "state": "str", "singles": "int", "t_last_ps": "int",
              "bytes": "int"},
}

EVENTS = {
    "state": {"seq": "int", "state": "str"},
    "node": {"seq": "int", "node": "str", "state": "str", "t_last_ps": "int", "bytes": "int"},
}


class Server:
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
        # The event is made under the service's mutex, which comes first in the order, and the
        # bus's lock is taken after it; the sinks are called with no lock held.
        with self._service:
            row = dict(self._nodes[node])
            with self._bus:
                self._seq += 1
                event = {"event": "node", "seq": self._seq, "node": node, "state": state,
                         "t_last_ps": row["t_last_ps"], "bytes": row["bytes"]}
                sinks = list(self._subscribers)
        for sink in sinks:
            sink(event)
