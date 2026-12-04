#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Cuts the front cover out of a paperback's full-wrap cover, as a JPEG for the download page.

Usage: book/tools/front_cover.py WRAP.pdf OUT.jpg

The wrap (book/build.sh kdp, book/assets/cover.tex) is back cover, spine and front cover side by
side, with 1/8 inch of bleed on every outside edge. The front is the trim size, 8.5 x 11 inches,
at the right, inside the bleed. A volume of the book has only this cover (build.sh writes a
separate front cover for a one-volume book), so the download page shows each volume's front
this way (the author's request of 2026-12-04). Needs pdftoppm (poppler-utils) and Pillow."""
import pathlib
import subprocess
import sys
import tempfile

from PIL import Image

DPI = 300
BLEED_IN = 0.125
TRIM_IN = (8.5, 11.0)


def front_box(width, height, dpi=DPI):
    """(left, top, right, bottom) in pixels of the front cover in a wrap of this size."""
    bleed = round(BLEED_IN * dpi)
    w, h = round(TRIM_IN[0] * dpi), round(TRIM_IN[1] * dpi)
    if width < 2 * w or abs(height - round((TRIM_IN[1] + 2 * BLEED_IN) * dpi)) > 1:
        raise ValueError(f"{width} x {height} pixels is not a full wrap of {TRIM_IN[0]} x "
                         f"{TRIM_IN[1]} inch pages at {dpi} dpi")
    return width - bleed - w, bleed, width - bleed, bleed + h


def main(argv):
    if len(argv) != 3:
        raise SystemExit(__doc__)
    wrap, out = pathlib.Path(argv[1]), pathlib.Path(argv[2])
    with tempfile.TemporaryDirectory() as tmp:
        stem = pathlib.Path(tmp) / "wrap"
        subprocess.run(["pdftoppm", "-png", "-r", str(DPI), "-singlefile", str(wrap), str(stem)],
                       check=True)
        with Image.open(f"{stem}.png") as im:
            front = im.crop(front_box(*im.size)).convert("RGB")
            front.save(out, "JPEG", quality=92, dpi=(DPI, DPI))
    print(f"wrote {out} ({front.size[0]} x {front.size[1]} pixels)")


if __name__ == "__main__":
    main(sys.argv)
