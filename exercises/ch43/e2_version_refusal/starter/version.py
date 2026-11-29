# SPDX-License-Identifier: MIT
"""The version check of control API 4.0 (Exercise 43.2): the starter."""
API = "4.0"


def negotiate(request):
    api = str(request.get("api", ""))
    if api.startswith("4"):  # TODO: the whole value, with re.fullmatch
        return None
    return {"api": API, "ok": False, "error": {"code": "unsupported_api",
                                              "message": "unsupported API"}}  # TODO: id, note
