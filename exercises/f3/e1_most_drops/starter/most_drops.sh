#!/usr/bin/env bash
# Exercise F3.1, starter: the run with the most dropped blocks.
# Usage: most_drops.sh DIR
# It works on the author's directory. It breaks on a file name with a space, on a summary
# without a "dropped:" line, on an empty directory and on a missing argument. Fix it; keep the
# output format "<file name> <N>".
best=$(grep -r "dropped:" $1 | sort -t: -k3 -n | tail -1)
echo $(basename $(echo $best | cut -d: -f1)) $(echo $best | cut -d: -f3)
