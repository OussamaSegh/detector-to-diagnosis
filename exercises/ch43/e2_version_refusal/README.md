# Exercise 43.2 (E): A refusal that protects old clients

**Goal.** A new major version of an interface keeps its old clients safe only if the server
refuses them clearly, instead of answering in a form they misread. Write the version check of
control API 4.0 and the refusal it sends (SRS-CTL-022), and the tests that a reviewer of any later
change will rely on.

**Time.** 1 hour.

**What to write** (`version.py`): `negotiate(request)`, for a parsed request, returns `None` if
the request may be served, else the error response: `{"api": "4.0", "id": ..., "ok": False,
"error": {"code": "unsupported_api", "message": ...}}`, with the request's `id` when it has one
(else `None`). A request may be served when its `api` is a string of the form `4.N`, `N` a
whole number without a leading zero (`4.0`, `4.1`, `4.12`); the whole value is checked with
`re.fullmatch`. The message names the server's version and `docs/migration-3.0.md`.

**Starter.** `starter/version.py` accepts any `api` that starts with `"4"`.

**Acceptance** (`tests/test_version.py`): 4.0 and later minor versions are served; a 3.x client,
a request without `api`, and forms such as `"40.0"`, `"4"`, `"4.0 "`, `"4.01"` and the number
`4.0` are refused, each with the code, the request's id and the migration note.
