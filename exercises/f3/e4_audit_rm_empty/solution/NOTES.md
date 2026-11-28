# Notes on the solution (and the review)

**Finding 1, the severe one: an empty `STAGE` deletes the working directory's files.** With
`STAGE` empty or unset, `rm -rf ./$STAGE/*` becomes `rm -rf ./*`: every file next to the
manifest is removed, and the script carries on and packs an empty archive. Run from a home or
repository directory, it deletes that. Fix: `${STAGE:?}` stops the script when the variable is
empty or unset, and `set -u` stops it on any unset variable.

**Finding 2: names split on spaces.** `for f in $(cat ...)` splits the manifest at every space,
and the unquoted `cp $f` splits again. Fix: read line by line with `while IFS= read -r`, and
quote every expansion.

**Finding 3: errors are ignored.** Without `set -e`, a failed `cp` (a missing file) is reported
and the script packs a release without the file. A release must fail instead.

**Finding 4: the glob misses hidden files.** `./$STAGE/*` does not match `.hidden`, so a dot
file of an earlier run ends up in the next release. Removing the directory itself, and making
it again, cleans everything.

**Finding 5: the test proved the happy path.** The transcript ran the script once with both
variables set. The review asks what each line does when its inputs are wrong.

**Rule.** Every `rm -rf` in a script deserves its own line in the review: what exactly can the
argument expand to?
