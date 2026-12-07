# SPDX-License-Identifier: MIT
"""Raster artwork of the covers (book/assets/cover.tex): the Ring design (2026-12-06).

A brain phantom (an FDG-like axial slice) is forward projected into a sinogram, given Poisson
noise and reconstructed with MLEM. Each front shows a detector ring that runs off the trim at
the lower right: Volume 1 (cover-front-vol1.jpg) the ring with lines of response drawn from
the phantom's activity, the detector; Volume 2 and the whole book (cover-front-book.jpg) the
reconstruction inside the ring, the diagnosis; the solutions manual (cover-front-solutions.jpg)
that image on paper. cover.tex sets the type above and left of the ring. Each back is the field
its spine uses (night blue for the book, paper for the solutions), with the four steps of the
pipeline.

    python3 book/tools/cover_art.py [--out book/assets] [--dpi 300]

writes the three fronts and cover-back-<volume>.jpg for volume = book and solutions. With
--bleed 0.8 it writes the same art with 0.8 in of bleed around the 8.5 x 11 design, as
cover-*-hc.jpg, for the hardcover, whose cover wraps 0.591 in around a larger board. The
output is deterministic (fixed seeds) and is committed, so building the book needs only
XeLaTeX. Needs numpy, scipy and Pillow (the versions of analysis/requirements.lock).

The field is flat, the same color cover.tex paints the spine, so the back panel meets the spine
without a seam. Positions are in inches on the trimmed panel (origin at its lower left corner);
the constants marked "shared with cover.tex" must match the ones there.
"""
from __future__ import annotations

import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

TRIM_W, TRIM_H, BLEED = 8.5, 11.0, 0.125

# Shared with cover.tex. The back panels sit above the barcode area (x 6.25..8.25,
# y 0.25..1.45), which cover.tex leaves empty.
IMAGE_SPAN = 0.86                       # half side of a panel image, over the panel ring radius
PANEL_Y, PANEL_S = 2.55, 1.42          # back panels: bottom edge and side
PANEL_X = (0.75, 2.62, 4.49, 6.36)     # back panels: left edges

# The Ring design (2026-12-06): a night-blue field, the detector's crystals in slate, lit ones
# and lines of response in gold, the reconstruction in a heat scale from ink to cream.
_PLATE = {
    "bg_top": "0D1B2A", "bg_bottom": "0D1B2A",
    "gold": "F2B84B", "cream": "F3EFE6", "block": "24405E",
    "cmap": [(0.00, "0B0D1A"), (0.16, "1D1747"), (0.32, "5A1F6B"), (0.50, "A83B5A"),
             (0.66, "E3703A"), (0.83, "F9C56B"), (1.00, "FDF4D8")],
}
# The solutions manual: the same ring on paper, its crystals in sand, the image in the Part I
# teal. The lightness order survives the KDP black-ink profile.
_INVERSE = {
    "bg_top": "F3EFE6", "bg_bottom": "F3EFE6",
    "gold": "137A7A", "cream": "0D1B2A", "block": "CFC7B6", "on_paper": True,
    "cmap": [(0.00, "06141A"), (0.25, "0B3B47"), (0.50, "137A7A"), (0.75, "5FC1A8"),
             (1.00, "E7F5EA")],
}
PALETTES = {"book": _PLATE, "solutions": _INVERSE}


def rgb(hexstr: str) -> np.ndarray:
    return np.array([int(hexstr[i:i + 2], 16) for i in (0, 2, 4)], dtype=np.float64) / 255.0


def colormap(stops, v: np.ndarray) -> np.ndarray:
    """Maps values in [0, 1] to RGB by linear interpolation between the stops."""
    v = np.clip(v, 0.0, 1.0)
    xs = np.array([s[0] for s in stops])
    cs = np.array([rgb(s[1]) for s in stops])
    return np.stack([np.interp(v, xs, cs[:, k]) for k in range(3)], axis=-1)


def smoothstep(e0: float, e1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------------------------------------
# The simulated scan.

def phantom(n: int) -> np.ndarray:
    """An FDG-like axial brain slice at the level of the basal ganglia, on an n x n grid spanning
    [-1, 1]^2 (front at the top): a folded cortical ribbon, white matter, the deep gray nuclei
    and cold ventricles."""
    y, x = np.mgrid[1:-1:n * 1j, -1:1:n * 1j]
    rng = np.random.default_rng(1)

    def ellipse(cx, cy, a, b, deg=0.0):
        t = math.radians(deg)
        u = (x - cx) * math.cos(t) + (y - cy) * math.sin(t)
        w = -(x - cx) * math.sin(t) + (y - cy) * math.cos(t)
        return (u / a) ** 2 + (w / b) ** 2

    def field(sigma):
        f = ndimage.gaussian_filter(rng.standard_normal((n, n)), sigma * n)
        return f / f.std()

    th = np.arctan2(y, x)
    # The outline: an ellipse, a little wider at the back, with a wavy surface.
    outline = 1 + 0.035 * np.sin(23 * th) + 0.02 * np.sin(31 * th + 1.3) - 0.04 * np.sin(th)
    rho = np.sqrt(ellipse(0, 0, 0.74, 0.90)) / outline
    brain = rho <= 1.0
    img = np.where(brain, 0.36, 0.0)                      # white matter
    # The cortical ribbon, folded: its inner edge moves with smooth noise.
    folds = 0.73 + 0.07 * field(0.035) + 0.03 * np.sin(18 * th)
    gray = brain & (rho > folds)
    img[gray] = 1.0
    sulci = brain & (rho > 0.80) & (np.abs(field(0.02)) < 0.16)
    img[sulci] = 0.42
    img[gray] *= 1 + 0.12 * smoothstep(-0.35, -0.75, y[gray])   # visual cortex
    img[brain & (np.abs(x - 0.01 * y) < 0.022) & (np.abs(y) > 0.42)] = 0.12   # fissure
    for s in (-1, 1):
        img[ellipse(0.25 * s, 0.08, 0.13, 0.22, -18 * s) <= 1] = 0.62         # internal capsule
        img[ellipse(0.17 * s, 0.22, 0.065, 0.13, 22 * s) <= 1] = 1.10         # caudate
        img[ellipse(0.29 * s, 0.01, 0.08, 0.18, -14 * s) <= 1] = 1.12         # putamen
        img[ellipse(0.085 * s, -0.17, 0.10, 0.13, -10 * s) <= 1] = 1.02       # thalamus
        img[ellipse(0.07 * s, 0.17, 0.035, 0.16, 20 * s) <= 1] = 0.05         # ventricles
        img[ellipse(0.43 * s, 0.02, 0.03, 0.18, -8 * s) <= 1] = 0.80          # insula
    scalp = (np.sqrt(ellipse(0, 0, 0.82, 0.98)) / outline <= 1.0) & ~brain
    img[scalp] = 0.05
    return ndimage.gaussian_filter(img, 0.9)


def project(img: np.ndarray, angles: np.ndarray) -> np.ndarray:
    """Parallel-beam projections: rotate and sum the columns (a matched pair with backproject)."""
    return np.stack([ndimage.rotate(img, a, reshape=False, order=1).sum(axis=0) for a in angles])


def backproject(sino: np.ndarray, angles: np.ndarray) -> np.ndarray:
    n = sino.shape[1]
    out = np.zeros((n, n))
    for row, a in zip(sino, angles):
        out += ndimage.rotate(np.tile(row, (n, 1)), -a, reshape=False, order=1)
    return out


def scan(n: int = 192, n_angles: int = 160, counts: float = 1.5e7, iters: int = 24):
    """Returns (phantom, noisy sinogram, MLEM image), all normalized to a maximum of 1."""
    truth = phantom(n)
    angles = np.linspace(0.0, 180.0, n_angles, endpoint=False)
    ideal = project(truth, angles)
    rng = np.random.default_rng(62304)
    sino = rng.poisson(ideal * counts / ideal.sum()).astype(np.float64)
    mask = np.hypot(*np.mgrid[-1:1:n * 1j, -1:1:n * 1j]) <= 0.98
    sens = backproject(np.ones_like(sino), angles)
    est = mask.astype(np.float64)
    for _ in range(iters):
        ratio = sino / np.maximum(project(est, angles), 1e-9)
        est = est * backproject(ratio, angles) / np.maximum(sens, 1e-9) * mask
    est = ndimage.gaussian_filter(est, 1.0)
    return truth / truth.max(), sino / sino.max(), est / np.percentile(est[mask], 99.95)


# ---------------------------------------------------------------------------------------------
# Drawing helpers on float RGB canvases (H x W x 3, values in [0, 1]).

class Canvas:
    def __init__(self, w_in: float, h_in: float, dpi: int, pal: dict, y0_in: float = 0.0):
        """A panel w_in x h_in in; y0_in is the height of its bottom edge on the sheet, so that
        the background gradient runs over the whole sheet height (trim plus both bleeds)."""
        self.dpi, self.pal = dpi, pal
        self.w, self.h = round(w_in * dpi), round(h_in * dpi)
        sheet_h = TRIM_H + 2 * BLEED
        ys = (np.arange(self.h)[::-1] + 0.5) / dpi + y0_in        # height on the sheet
        t = (ys / sheet_h)[:, None, None]
        top, bottom = rgb(pal["bg_top"]), rgb(pal["bg_bottom"])
        self.px = np.broadcast_to(bottom + (top - bottom) * t, (self.h, self.w, 3)).copy()

    def grid(self, ox: float, oy: float):
        """Pixel-center coordinates in inches relative to (ox, oy) on the panel (y up)."""
        xs = (np.arange(self.w) + 0.5) / self.dpi - ox
        ys = (self.h - np.arange(self.h) - 0.5) / self.dpi - oy
        return np.meshgrid(xs, ys)

    def add(self, color: np.ndarray, alpha: np.ndarray):
        """Additive light: color * alpha added to the canvas."""
        self.px += alpha[..., None] * color

    def over(self, color: np.ndarray, alpha: np.ndarray):
        a = np.clip(alpha, 0, 1)[..., None]
        self.px = self.px * (1 - a) + color * a

    def lines(self, segs, width_in: float, ss: int = 3) -> np.ndarray:
        """Anti-aliased coverage of line segments ((x0, y0, x1, y1) in panel inches)."""
        img = Image.new("L", (self.w * ss, self.h * ss), 0)
        d = ImageDraw.Draw(img)
        k = self.dpi * ss
        wpx = max(1, round(width_in * k))
        for x0, y0, x1, y1 in segs:
            d.line([(x0 * k, (self.h / self.dpi - y0) * k), (x1 * k, (self.h / self.dpi - y1) * k)],
                   fill=255, width=wpx)
        img = img.resize((self.w, self.h), Image.Resampling.LANCZOS)
        return np.asarray(img, dtype=np.float64) / 255.0

    def save(self, path: Path):
        out = (np.clip(self.px, 0, 1) * 255 + 0.5).astype(np.uint8)
        Image.fromarray(out).save(path, quality=90, subsampling=0, dpi=(self.dpi, self.dpi),
                                  optimize=True)


def place(canvas: Canvas, cx: float, cy: float, rgb_img: np.ndarray, alpha: np.ndarray, size_in: float):
    """Pastes an image (with alpha) centered at (cx, cy), resized to size_in inches square."""
    n = round(size_in * canvas.dpi)
    def rs(a):
        return np.asarray(Image.fromarray((np.clip(a, 0, 1) * 65535).astype(np.uint16) if a.ndim == 2
                                          else (np.clip(a, 0, 1) * 255).astype(np.uint8))
                          .resize((n, n), Image.Resampling.BICUBIC), dtype=np.float64)
    img = np.stack([rs(rgb_img[..., k]) / 65535.0 for k in range(3)], axis=-1)
    al = rs(alpha) / 65535.0
    x0 = round(cx * canvas.dpi) - n // 2
    y0 = canvas.h - round(cy * canvas.dpi) - n // 2
    # Clipped to the canvas: the front's ring and image run off its edges.
    ix0, iy0 = max(0, -x0), max(0, -y0)
    ix1, iy1 = min(n, canvas.w - x0), min(n, canvas.h - y0)
    sub = canvas.px[y0 + iy0:y0 + iy1, x0 + ix0:x0 + ix1]
    a = np.clip(al[iy0:iy1, ix0:ix1], 0, 1)[..., None]
    canvas.px[y0 + iy0:y0 + iy1, x0 + ix0:x0 + ix1] = sub * (1 - a) + img[iy0:iy1, ix0:ix1] * a


def gold_ring(canvas: Canvas, cx, cy, r_in, r_out, pal, n_blocks=28, lit=None):
    """A detector ring in the plate's gold, with a few crystals lit in cream."""
    X, Y = canvas.grid(cx, cy)
    r = np.hypot(X, Y)
    th = np.mod(np.arctan2(Y, X), 2 * np.pi)
    sector = 2 * np.pi / n_blocks
    local = th / sector - np.floor(th / sector)
    radial = (r - r_in) / (r_out - r_in)
    gap = 0.10
    block = (radial >= 0) & (radial <= 1) & (local > gap / 2) & (local < 1 - gap / 2)
    shade = 0.55 + 0.45 * np.clip(1 - radial, 0, 1)
    canvas.over(rgb(pal["gold"]) * shade[..., None], block.astype(np.float64) * 0.92)
    if lit:
        hits = np.zeros(block.shape)
        for ang, strength in lit:
            cell = block & (np.abs(np.arctan2(np.sin(th - ang), np.cos(th - ang))) < sector * 0.28)
            cell = cell & (radial < 0.55)
            hits = np.maximum(hits, cell * strength)
        if pal.get("on_paper"):
            canvas.over(rgb("0B3D3A"), hits)
        else:
            canvas.add(rgb(pal["cream"]), hits * 0.85)


def events(img: np.ndarray, n_events: int, r_in: float, rng) -> list:
    """Annihilations sampled from the activity image: each gives a line of response between the
    two points where the photons reach the ring's inner face. Returns (x0, y0, x1, y1, a0, a1)
    relative to the ring center, the image spanning [-0.86 r_in, 0.86 r_in]."""
    n = img.shape[0]
    p = np.clip(img, 0, None).ravel() ** 1.5
    idx = rng.choice(p.size, size=n_events, p=p / p.sum())
    half = IMAGE_SPAN * r_in
    ys = (1 - (idx // n + rng.random(n_events)) / n * 2) * half
    xs = ((idx % n + rng.random(n_events)) / n * 2 - 1) * half
    out = []
    for x, y in zip(xs, ys):
        phi = rng.random() * math.pi
        dx, dy = math.cos(phi), math.sin(phi)
        b = x * dx + y * dy
        c = x * x + y * y - r_in * r_in
        s = math.sqrt(b * b - c)
        t0, t1 = -b + s, -b - s
        p0 = (x + t0 * dx, y + t0 * dy)
        p1 = (x + t1 * dx, y + t1 * dy)
        out.append((*p0, *p1, math.atan2(p0[1], p0[0]) % (2 * math.pi),
                    math.atan2(p1[1], p1[0]) % (2 * math.pi)))
    return out


def plate_tone(img: np.ndarray, gamma: float = 0.92) -> np.ndarray:
    """The Plate proposal's curve: lift the cortex, keep the bore black."""
    v = np.clip(img, 0, 1) ** gamma
    return np.clip((v - 0.08) / 0.85, 0, 1)


def disc_image(img: np.ndarray, pal, gamma: float = 0.92):
    """The reconstructed image colored with the palette, and its alpha (activity and a disc)."""
    v = plate_tone(img, gamma)
    col = colormap(pal["cmap"], v)
    n = img.shape[0]
    rr = np.hypot(*np.mgrid[-1:1:n * 1j, -1:1:n * 1j])
    alpha = smoothstep(0.03, 0.22, v) * smoothstep(1.0, 0.9, rr)
    return col, alpha


# ---------------------------------------------------------------------------------------------

# The front ring, shared with cover.tex: its center and radii in inches on the trim (origin at
# the lower left corner). It runs off the right and bottom edges; the type sits above and left.
RING_C = (6.30, 2.50)
RING_R = (2.74, 3.34)
RING_BLOCKS = 72


def crystal_ring(c: Canvas, cx: float, cy: float, pal, lit: dict, n_blocks: int = RING_BLOCKS):
    """The detector: n_blocks blocks of three crystals, radially, with soft (anti-aliased) edges.
    lit maps a block index to a strength in [0, 1]; a lit block is gold, its inner crystal
    brightest."""
    r_in, r_out = RING_R
    X, Y = c.grid(cx, cy)
    r = np.hypot(X, Y)
    th = np.mod(np.arctan2(Y, X), 2 * np.pi)
    sector = 2 * np.pi / n_blocks
    k = np.floor(th / sector).astype(int) % n_blocks
    px = 1.0 / c.dpi
    # Distance (inches) from the block's angular center line, against its half width.
    half_w = (r * sector) * 0.39
    d_ang = np.abs((th / sector - np.floor(th / sector) - 0.5) * sector * r)
    across = smoothstep(half_w + px, half_w - px, d_ang)
    depth = (r_out - r_in) / 3
    gold, block = rgb(pal["gold"]), rgb(pal["block"])
    strength = np.vectorize(lambda i: lit.get(int(i), 0.0))(k)
    for j in range(3):
        r0 = r_in + j * depth
        r1 = r0 + depth * 0.80
        along = smoothstep(r0 - px, r0 + px, r) * smoothstep(r1 + px, r1 - px, r)
        a = across * along
        on = strength * (1 - 0.22 * j)
        col = block[None, None, :] * (1 - on[..., None]) + gold[None, None, :] * on[..., None]
        c.over(col, a * 0.95)


def lor_lines(c: Canvas, evs, cx: float, cy: float, pal, alpha: float, width_in: float = 0.006):
    segs = [(cx + e[0], cy + e[1], cx + e[2], cy + e[3]) for e in evs]
    cov = c.lines(segs, width_in)
    c.over(rgb(pal["gold"]), np.clip(cov * alpha, 0, 1))


def lit_blocks(evs, n_blocks: int = RING_BLOCKS) -> dict:
    lit = {}
    for e in evs:
        for a in (e[4], e[5]):
            i = int(a / (2 * np.pi) * n_blocks) % n_blocks
            lit[i] = 1.0
    return lit


def front(pal, data, dpi: int, path: Path, kind: str):
    """The Ring front, with bleed on all four sides. kind is detector (Volume 1: the ring and
    lines of response drawn from the phantom's activity), image (Volume 2 and the whole book:
    the reconstruction inside the ring) or solutions (the image on paper)."""
    truth, _, recon = data
    c = Canvas(TRIM_W + 2 * BLEED, TRIM_H + 2 * BLEED, dpi, pal)
    cx, cy = BLEED + RING_C[0], BLEED + RING_C[1]
    rng = np.random.default_rng(62304)
    evs = events(truth, 900, RING_R[0], rng)
    if kind == "detector":
        lor_lines(c, evs, cx, cy, pal, 0.10)
        lor_lines(c, evs[:34], cx, cy, pal, 0.75)
        crystal_ring(c, cx, cy, pal, lit_blocks(evs[:34]))
    else:
        d = 2 * RING_R[0] * 0.93
        n = recon.shape[0]
        rr = np.hypot(*np.mgrid[-1:1:n * 1j, -1:1:n * 1j])
        col = colormap(pal["cmap"], np.clip(recon, 0, 1) ** 0.9)
        place(c, cx, cy, col, smoothstep(0.995, 0.975, rr), d)
        if kind == "image":
            lor_lines(c, evs[:14], cx, cy, pal, 0.35)
        crystal_ring(c, cx, cy, pal, lit_blocks(evs[:14]) if kind == "image" else {})
    c.save(path)


def back(pal, data, dpi: int, path: Path):
    """Ink field (it meets the spine) and the four steps, in the plate colors."""
    truth, sino, recon = data
    # Bleed on the left; the right edge is the spine.
    c = Canvas(BLEED + TRIM_W, TRIM_H + 2 * BLEED, dpi, pal)
    rng = np.random.default_rng(14971)
    evs = events(truth, 80, 0.50, rng)
    cy = BLEED + PANEL_Y + PANEL_S / 2
    centers = [BLEED + x + PANEL_S / 2 for x in PANEL_X]
    rr_in, rr_out = 0.50, 0.62
    # 1 singles: the ring, a few crystals lit.
    lit = [(rng.random() * 2 * math.pi, 0.9) for _ in range(8)]
    gold_ring(c, centers[0], cy, rr_in, rr_out, pal, lit=lit)
    # 2 coincidences: lines of response across the bore.
    segs = [(centers[1] + e[0], cy + e[1], centers[1] + e[2], cy + e[3]) for e in evs[:36]]
    cov = c.lines(segs, 0.007)
    if pal.get("on_paper"):
        c.over(rgb(pal["gold"]), cov * 0.9)
    else:
        c.add(rgb(pal["cream"]), cov * 0.55 + ndimage.gaussian_filter(cov, dpi * 0.012) * 0.45)
    gold_ring(c, centers[1], cy, rr_in, rr_out, pal)
    # 3 sinogram.
    cols = np.flatnonzero(sino.max(axis=0) > 0.02)
    s = np.clip(sino[:, cols[0]:cols[-1] + 1], 0, 1) ** 0.8
    s = np.asarray(Image.fromarray((s * 65535).astype(np.uint16)).resize((s.shape[1], s.shape[1])),
                   dtype=np.float64) / 65535.0
    place(c, centers[2], cy, colormap(pal["cmap"], s), np.ones_like(s) * 0.98, PANEL_S - 0.12)
    # 4 the reconstruction.
    col, alpha = disc_image(recon, pal)
    place(c, centers[3], cy, col, alpha, PANEL_S - 0.08)
    c.save(path)


def main() -> None:
    global BLEED
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", type=Path, default=Path(__file__).resolve().parents[1] / "assets")
    ap.add_argument("--dpi", type=int, default=300)
    ap.add_argument("--volume", choices=["book", "solutions", "both"], default="both")
    ap.add_argument("--bleed", type=float, default=BLEED,
                    help="inches around the design; other than 0.125, the files end in -hc")
    args = ap.parse_args()
    hc = "" if args.bleed == BLEED else "-hc"
    BLEED = args.bleed
    # A finer scan than the Plate's (2026-12-06), so the image inside the ring is sharp.
    data = scan(n=256, n_angles=256, counts=6.0e7, iters=30)
    for vol in (["book", "solutions"] if args.volume == "both" else [args.volume]):
        pal = PALETTES[vol]
        if vol == "book":
            front(pal, data, args.dpi, args.out / f"cover-front-book{hc}.jpg", "image")
            front(pal, data, args.dpi, args.out / f"cover-front-vol1{hc}.jpg", "detector")
        else:
            front(pal, data, args.dpi, args.out / f"cover-front-solutions{hc}.jpg", "solutions")
        back(pal, data, args.dpi, args.out / f"cover-back-{vol}{hc}.jpg")
        print(f"wrote the {vol} covers in {args.out}")


if __name__ == "__main__":
    main()
