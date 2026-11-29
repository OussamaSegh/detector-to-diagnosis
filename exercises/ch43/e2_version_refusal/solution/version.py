# SPDX-License-Identifier: MIT
"""The version check of control API 4.0 and its refusal (Exercise 43.2)."""
import re

API = "4.0"
ACCEPTED = re.compile(r"4\.(0|[1-9][0-9]*)")
MIGRATION = "docs/migration-3.0.md"


def negotiate(request):
    api = request.get("api") if isinstance(request, dict) else None
    if isinstance(api, str) and ACCEPTED.fullmatch(api):
        return None
    rid = request.get("id") if isinstance(request, dict) else None
    return {"api": API, "id": rid, "ok": False,
            "error": {"code": "unsupported_api",
                      "message": f"this server speaks API {API} and every request names it "
                                 f"(\"api\"); see {MIGRATION}"}}
