#!/usr/bin/env bash
# Exercise F3.4 (audit), starter: the recorded change of CHANGE.md, as it was proposed.
# Usage: STAGE=dir MANIFEST=path/to/files.txt stage_release.sh
# [snippet:change]
cd "$(dirname "$MANIFEST")"
rm -rf ./$STAGE/*
mkdir -p $STAGE
for f in $(cat $(basename $MANIFEST)); do
  cp $f $STAGE/
done
tar -czf release.tar.gz -C $STAGE .
# [/snippet:change]
