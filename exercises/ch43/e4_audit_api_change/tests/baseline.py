# SPDX-License-Identifier: MIT
"""The interface before the change: control API 4.0 (given)."""

API = "4.0"

STATUS = {
    "state": "str",
    "nodes": {"name": "str", "state": "str", "singles": "int", "t_last_ps": "int"},
}

EVENTS = {
    "state": {"seq": "int", "state": "str"},
    "node": {"seq": "int", "node": "str", "state": "str", "t_last_ps": "int"},
}

LOCK_ORDER = ["service", "state", "bus", "subscription"]
