# The recorded change: "Clean the staging directory before packaging"

This change was written for the book, as a coding assistant would propose it, and is frozen
here. Review it,
then fix it.

## Specification given to the assistant

> `stage_release.sh` copies the files of a release into a staging directory and packs them.
> Before it copies, it must remove what an earlier run left in the staging directory. The
> staging directory is given in the variable `STAGE` (relative to the working directory), and the
> release's files are listed one per line in the file named by `MANIFEST`.

## Transcript (excerpt)

> **Assistant:** I added a cleaning step at the top of `stage_release.sh`: it removes everything
> in `$STAGE` with `rm -rf`, then copies the files of the manifest. I ran it in the release
> directory with `STAGE=stage MANIFEST=files.txt` and the archive has exactly the files of the
> manifest.

## The patch

```diff
+cd "$(dirname "$MANIFEST")"
+rm -rf ./$STAGE/*
+mkdir -p $STAGE
+for f in $(cat $(basename $MANIFEST)); do
+  cp $f $STAGE/
+done
+tar -czf release.tar.gz -C $STAGE .
```

The whole script is `starter/stage_release.sh`.
