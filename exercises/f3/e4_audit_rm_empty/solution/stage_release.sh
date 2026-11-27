#!/usr/bin/env bash
# Exercise F3.4 (audit), solution: stage and pack the files of a manifest.
# Usage: STAGE=dir MANIFEST=path/to/files.txt stage_release.sh
# [snippet:fixed]
set -euo pipefail

# ${VAR:?message} stops the script when VAR is unset or empty: an empty STAGE must never reach
# an rm -rf. A stage that is "." or ".." or absolute, or that climbs out with "..", is refused too.
stage="${STAGE:?STAGE must name the staging directory}"
manifest="${MANIFEST:?MANIFEST must name the list of files}"
case "$stage" in
  . | .. | /* | ../* | */.. | */../*) echo "refusing STAGE=$stage" >&2; exit 2 ;;
esac
[[ -f "$manifest" ]] || { echo "no manifest: $manifest" >&2; exit 2; }

cd "$(dirname "$manifest")"
rm -rf -- "./$stage"          # the directory itself, not a glob inside it
mkdir -p -- "$stage"
while IFS= read -r f || [[ -n "$f" ]]; do
  [[ -n "$f" ]] || continue
  cp -- "$f" "$stage/"         # a missing file stops the script (set -e): no partial release
done < "$(basename "$manifest")"
tar -czf release.tar.gz -C "$stage" .
# [/snippet:fixed]
