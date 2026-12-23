# SPDX-License-Identifier: MIT
"""Raster artwork of the covers and of the Part openers: the Counts design (2026-12-23).

One simulated PET scan runs through the whole book. A brain phantom (an FDG-like axial slice)
sits in a detector ring; annihilations are sampled from its activity, each one a line of
response between two crystals; the sinogram gets Poisson noise for a number of recorded
coincidences and is reconstructed with MLEM. The artwork shows that scan at a number of counts:

- one coincidence is one line of response and two lit crystals;
- a thousand are a web of lines that already outlines the head;
- from a few thousand on, the reconstruction appears, noisy at first, and at 64 million it is
  the image a physician reads.

    python3 book/tools/cover_art.py covers [--out book/assets] [--dpi 300]
    python3 book/tools/cover_art.py parts  [--out book/assets/parts]
    python3 book/tools/cover_art.py strip  PNG      (a contact sheet of the fourteen levels)

`covers` writes the fronts cover-front-{events,detector,image,solutions}.jpg (16 coincidences,
1,000, 64 million, and the image on paper) and the backs cover-back-{book,solutions}.jpg, all
with ART_BLEED of bleed around the 8.5 x 11 in design, which serves the paperback (0.125 in of
bleed) and the hardcover (0.591 in of wrap around a larger board) alike. `parts` writes the
ring of each Part opener, part-NN.jpg on the night field, for the screen, and part-NN-bw.jpg
on white in the clinical display, dark for high uptake, for the black ink interior (both at
PART_DPI): Part 0 opens on one coincidence, and every Part has four times the counts of
the Part before, up to 64 million in Part XIII (PART_COUNTS).

The output is deterministic (fixed seeds) and is committed, so building the book needs only
XeLaTeX. Needs numpy, scipy and Pillow (the versions of analysis/requirements.lock).

The back's field is flat, the color cover.tex paints the spine, so the back meets the spine
without a seam; the front's glow fades out before its left edge for the same reason. Positions
are in inches on the trimmed panel (origin at its lower left corner); the constants marked
"shared with cover.tex" must match the ones there.
"""
from __future__ import annotations

import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

TRIM_W, TRIM_H = 8.5, 11.0
ART_BLEED = 0.8                         # shared with cover.tex (\nlfartbleed)

# Shared with cover.tex: the front ring's center and its inner and outer radius on the trim.
# It runs off the right and bottom edges; the type sits above and left of it.
RING_C = (6.05, 2.95)
RING_R = (3.02, 3.62)
# Shared with cover.tex: the back's strip of five rings (centers, and the outer radius).
STRIP_Y, STRIP_R = 2.92, 0.62
STRIP_X = (1.25, 2.75, 4.25, 5.75, 7.25)
STRIP_COUNTS = (1, 100, 10_000, 1_000_000, 64_000_000)
# The counts of the fronts, and of each Part opener (Part 0 to Part XIII): four times the
# counts of the Part before. Shared with book/filters/design.lua, which prints them.
FRONT_COUNTS = {"events": 16, "detector": 1000, "image": 64_000_000, "solutions": 64_000_000}
PART_COUNTS = (1, 4, 16, 64, 250, 1000, 4000, 16_000, 64_000, 250_000, 1_000_000, 4_000_000,
               16_000_000, 64_000_000)

N_CRYSTALS, PER_BLOCK = 192, 4          # 48 blocks of four crystals
IMAGE_SPAN = 0.86                       # half side of the image, over the ring's inner radius

# Night: a night-blue field, the crystals in slate, lit crystals and lines of response in gold,
# the reconstruction in a heat scale from ink to cream.
NIGHT = {
    "bg": "0D1B2A", "glow": "16324F", "gold": "F2B84B", "cream": "FFF3D6", "block": "25425F",
    "slab": "172C44", "tick": "5F7896",
    "cmap": [(0.00, "0B0D1A"), (0.16, "1D1747"), (0.32, "5A1F6B"), (0.50, "A83B5A"),
             (0.66, "E3703A"), (0.83, "F9C56B"), (1.00, "FDF4D8")],
}
# Paper, the solutions manual: the same ring on paper, its crystals in sand, the image in teal.
# The lightness order survives the KDP black-ink profile.
PAPER = {
    "bg": "F3EFE6", "gold": "137A7A", "cream": "0B3D3A", "block": "CFC7B6", "slab": "E0D9C9",
    "tick": "A39B8A", "on_paper": True,
    "cmap": [(0.00, "F3EFE6"), (0.18, "CFE6DC"), (0.45, "5FB3A3"), (0.72, "137A7A"),
             (1.00, "06262E")],
}
# White, the black-ink interior: the clinical display of PET, dark for high uptake.
WHITE = {
    "bg": "FFFFFF", "gold": "3A3A3A", "cream": "000000", "block": "C4C4C4", "slab": "E2E2E2",
    "tick": "9A9A9A", "on_paper": True, "gray": True,
    "cmap": [(0.00, "FFFFFF"), (0.20, "E4E4E4"), (0.50, "8E8E8E"), (0.80, "3A3A3A"),
             (1.00, "0A0A0A")],
}


def rgb(hexstr: str) -> np.ndarray:
    return np.array([int(hexstr[i:i + 2], 16) for i in (0, 2, 4)], dtype=np.float32) / 255.0


def colormap(stops, v: np.ndarray) -> np.ndarray:
    """Maps values in [0, 1] to RGB by linear interpolation between the stops."""
    v = np.clip(v, 0.0, 1.0)
    xs = np.array([s[0] for s in stops])
    cs = np.array([rgb(s[1]) for s in stops])
    return np.stack([np.interp(v, xs, cs[:, k]) for k in range(3)], axis=-1).astype(np.float32)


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


class Scan:
    """The scan: the phantom, its noiseless sinogram, and the MLEM image for a number of
    recorded coincidences (cached in a file when cache is given: a level takes a minute)."""

    def __init__(self, n: int = 256, n_angles: int = 256, cache: Path | None = None):
        self.n, self.cache = n, cache
        self.truth = phantom(n)
        self.truth /= self.truth.max()
        self.angles = np.linspace(0.0, 180.0, n_angles, endpoint=False)
        self.mask = np.hypot(*np.mgrid[-1:1:n * 1j, -1:1:n * 1j]) <= 0.98
        self._ideal = self._sens = None
        self._images: dict[int, np.ndarray] = {}
        if cache and cache.exists():
            with np.load(cache) as z:
                self._images = {int(k): z[k] for k in z.files}

    def image(self, counts: int) -> np.ndarray:
        """The MLEM image of a scan of `counts` coincidences, normalized to about 1 in the
        cortex. Fewer counts get fewer iterations and more smoothing, as a protocol would."""
        if counts in self._images:
            return self._images[counts]
        if self._ideal is None:
            self._ideal = project(self.truth, self.angles)
            self._sens = backproject(np.ones_like(self._ideal), self.angles)
        rng = np.random.default_rng(62304 + int(math.log2(counts) * 16))
        sino = rng.poisson(self._ideal * counts / self._ideal.sum()).astype(np.float64)
        lg = math.log10(counts)
        iters = int(np.clip(round(6 * (lg - 2.2)), 6, 30))
        est = self.mask.astype(np.float64)
        for _ in range(iters):
            ratio = sino / np.maximum(project(est, self.angles), 1e-9)
            est = est * backproject(ratio, self.angles) / np.maximum(self._sens, 1e-9) * self.mask
        est = ndimage.gaussian_filter(est, float(np.clip(1.0 + 1.25 * (7.8 - lg), 1.0, 6.5)))
        est = est / np.percentile(est[self.mask], 99.9)
        self._images[counts] = est
        if self.cache:
            np.savez_compressed(self.cache, **{str(k): v for k, v in self._images.items()})
        return est


def scan(n: int = 192, n_angles: int = 160, counts: float = 1.5e7, iters: int = 24):
    """Returns (phantom, noisy sinogram, MLEM image), all normalized to a maximum of about 1: the
    scan in one call, as the cover proposals (book/docs/proposals/) use it."""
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


def plate_tone(img: np.ndarray, gamma: float = 0.92) -> np.ndarray:
    """The Plate proposal's curve: lift the cortex, keep the bore black."""
    v = np.clip(img, 0, 1) ** gamma
    return np.clip((v - 0.08) / 0.85, 0, 1)


# ---------------------------------------------------------------------------------------------
# Drawing on float RGB canvases (H x W x 3, values in [0, 1]).

class Canvas:
    def __init__(self, w_in: float, h_in: float, dpi: int, pal: dict):
        self.dpi, self.pal = dpi, pal
        self.w, self.h = round(w_in * dpi), round(h_in * dpi)
        self.px = np.broadcast_to(rgb(pal["bg"]), (self.h, self.w, 3)).copy()

    def grid(self, ox: float, oy: float):
        """Pixel-center coordinates in inches relative to (ox, oy) on the panel (y up)."""
        xs = ((np.arange(self.w) + 0.5) / self.dpi - ox).astype(np.float32)
        ys = ((self.h - np.arange(self.h) - 0.5) / self.dpi - oy).astype(np.float32)
        return np.meshgrid(xs, ys)

    def light(self, color: np.ndarray, alpha: np.ndarray):
        """Light on the night field (added), ink on paper (painted over)."""
        if self.pal.get("on_paper"):
            a = np.clip(alpha, 0, 1)[..., None]
            self.px = self.px * (1 - a) + color * a
        else:
            self.px += alpha[..., None] * color

    def over(self, color: np.ndarray, alpha: np.ndarray):
        a = np.clip(alpha, 0, 1)[..., None]
        self.px = self.px * (1 - a) + color * a

    def lines(self, segs, width_in: float, ss: int = 2) -> np.ndarray:
        """Anti-aliased coverage of line segments ((x0, y0, x1, y1) in panel inches), summed
        over batches so that crossing lines add up."""
        acc = np.zeros((self.h, self.w), dtype=np.float32)
        k = self.dpi * ss
        wpx = max(1, round(width_in * k))
        for i in range(0, len(segs), 40):
            img = Image.new("L", (self.w * ss, self.h * ss), 0)
            d = ImageDraw.Draw(img)
            for x0, y0, x1, y1 in segs[i:i + 40]:
                d.line([(x0 * k, (self.h / self.dpi - y0) * k),
                        (x1 * k, (self.h / self.dpi - y1) * k)], fill=255, width=wpx)
            img = img.resize((self.w, self.h), Image.Resampling.BOX)
            acc += np.asarray(img, dtype=np.float32) / 255.0
        return acc

    def blur(self, a: np.ndarray, sigma_in: float) -> np.ndarray:
        """A wide Gaussian blur, done at a quarter of the size."""
        q = 4
        small = np.asarray(Image.fromarray(a).resize((self.w // q, self.h // q), Image.Resampling.BOX))
        small = ndimage.gaussian_filter(small, sigma_in * self.dpi / q)
        return np.asarray(Image.fromarray(small).resize((self.w, self.h), Image.Resampling.BILINEAR))

    def save(self, path: Path, quality: int = 90, subsampling: int = 0):
        out = (np.clip(self.px, 0, 1) * 255 + 0.5).astype(np.uint8)
        img = Image.fromarray(out)
        if self.pal.get("gray"):
            img = img.convert("L")
        if self.pal.get("gray"):
            img.save(path, quality=quality, dpi=(self.dpi, self.dpi))
        else:
            img.save(path, quality=quality, subsampling=subsampling, dpi=(self.dpi, self.dpi))


def place(canvas: Canvas, cx: float, cy: float, rgb_img: np.ndarray, alpha: np.ndarray, size_in: float):
    """Pastes an image (with alpha) centered at (cx, cy), resized to size_in inches square,
    clipped to the canvas."""
    n = round(size_in * canvas.dpi)

    def rs(a):
        return np.asarray(Image.fromarray(np.ascontiguousarray(a, dtype=np.float32))
                          .resize((n, n), Image.Resampling.BICUBIC))
    img = np.stack([rs(rgb_img[..., k]) for k in range(3)], axis=-1)
    al = np.clip(rs(alpha), 0, 1)
    x0 = round(cx * canvas.dpi) - n // 2
    y0 = canvas.h - round(cy * canvas.dpi) - n // 2
    ix0, iy0 = max(0, -x0), max(0, -y0)
    ix1, iy1 = min(n, canvas.w - x0), min(n, canvas.h - y0)
    if ix1 <= ix0 or iy1 <= iy0:
        return
    sub = canvas.px[y0 + iy0:y0 + iy1, x0 + ix0:x0 + ix1]
    a = al[iy0:iy1, ix0:ix1, None]
    canvas.px[y0 + iy0:y0 + iy1, x0 + ix0:x0 + ix1] = sub * (1 - a) + np.clip(img[iy0:iy1, ix0:ix1], 0, 1) * a


def events(img: np.ndarray, n_events: int, r_in: float, rng) -> np.ndarray:
    """Annihilations sampled from the activity image: each gives a line of response between the
    two points where the photons reach the ring's inner face. Rows (x, y, x0, y0, x1, y1, a0,
    a1) relative to the ring center, the image spanning [-IMAGE_SPAN r_in, IMAGE_SPAN r_in]."""
    n = img.shape[0]
    p = np.clip(img, 0, None).ravel() ** 1.5
    idx = rng.choice(p.size, size=n_events, p=p / p.sum())
    half = IMAGE_SPAN * r_in
    y = (1 - (idx // n + rng.random(n_events)) / n * 2) * half
    x = ((idx % n + rng.random(n_events)) / n * 2 - 1) * half
    phi = rng.random(n_events) * math.pi
    dx, dy = np.cos(phi), np.sin(phi)
    b = x * dx + y * dy
    s = np.sqrt(b * b - (x * x + y * y - r_in * r_in))
    x0, y0 = x + (-b + s) * dx, y + (-b + s) * dy
    x1, y1 = x + (-b - s) * dx, y + (-b - s) * dy
    two_pi = 2 * math.pi
    return np.stack([x, y, x0, y0, x1, y1, np.arctan2(y0, x0) % two_pi, np.arctan2(y1, x1) % two_pi], axis=1)


def ring(c: Canvas, cx: float, cy: float, r_in: float, r_out: float, lit: np.ndarray, ticks: bool):
    """The detector in cross-section: 48 blocks of four scintillator crystals on the inner face,
    each block on its photosensor slab, and a scale of degrees around it. lit is the strength
    of each crystal in [0, 1]; a lit crystal is gold and glows."""
    pal = c.pal
    X, Y = c.grid(cx, cy)
    r = np.hypot(X, Y)
    reach = r_out * 1.12
    if not ((r > r_in * 0.97) & (r < reach)).any():
        return
    th = np.mod(np.arctan2(Y, X), 2 * np.pi)
    px = 1.0 / c.dpi
    t = r_out - r_in
    u = th / (2 * np.pi) * N_CRYSTALS
    k = np.floor(u).astype(np.int32) % N_CRYSTALS
    f = u - np.floor(u)
    pitch = r * (2 * np.pi / N_CRYSTALS)                 # inches of arc per crystal
    left = np.where(k % PER_BLOCK == 0, 0.20, 0.06)
    right = np.where(k % PER_BLOCK == PER_BLOCK - 1, 0.20, 0.06)
    across = smoothstep(-px, px, (f - left) * pitch) * smoothstep(-px, px, (1 - right - f) * pitch)
    r1 = r_in + 0.60 * t
    along = smoothstep(r_in - px, r_in + px, r) * smoothstep(r1 + px, r1 - px, r)
    crystal = (across * along).astype(np.float32)
    s = lit[k].astype(np.float32)
    depth = np.clip((r - r_in) / (0.60 * t), 0, 1)
    base = rgb(pal["block"]) * (1.0 - 0.25 * depth[..., None])
    gold, cream = rgb(pal["gold"]), rgb(pal["cream"])
    hot = gold + (cream - gold) * np.clip(s * 1.6 - 0.75, 0, 1)[..., None] * (1 - depth[..., None]) ** 2
    col = base * (1 - s[..., None]) + hot * s[..., None]
    c.over(col, crystal * 0.97)
    # The photosensor slab of each block.
    ub = th / (2 * np.pi) * (N_CRYSTALS // PER_BLOCK)
    fb = ub - np.floor(ub)
    bpitch = r * (2 * np.pi / (N_CRYSTALS // PER_BLOCK))
    r2, r3 = r_in + 0.68 * t, r_out
    slab = (smoothstep(-px, px, (fb - 0.045) * bpitch) * smoothstep(-px, px, (0.955 - fb) * bpitch)
            * smoothstep(r2 - px, r2 + px, r) * smoothstep(r3 + px, r3 - px, r)).astype(np.float32)
    c.over(rgb(pal["slab"]), slab * 0.95)
    if ticks:
        # A scale: a hairline, a tick every 2.5 degrees and a longer one every 15.
        r4 = r_out + 0.20 * t
        hair = smoothstep(1.4 * px, 0.4 * px, np.abs(r - r4))
        deg = np.degrees(th)
        d_small = np.abs((deg / 2.5 - np.round(deg / 2.5)) * 2.5) * (np.pi / 180) * r
        d_big = np.abs((deg / 15 - np.round(deg / 15)) * 15) * (np.pi / 180) * r
        tick = (smoothstep(1.3 * px, 0.4 * px, d_small) * ((r > r4) & (r < r4 + 0.10 * t))
                + smoothstep(1.6 * px, 0.6 * px, d_big) * ((r > r4) & (r < r4 + 0.24 * t)))
        c.over(rgb(pal["tick"]), np.clip(hair + tick, 0, 1).astype(np.float32) * 0.55)
    if not pal.get("on_paper"):
        glow = c.blur(crystal * s, 0.045 * t / 0.6)
        c.px += glow[..., None] * gold * 0.55


def scene(c: Canvas, cx: float, cy: float, r_in: float, r_out: float, counts: int, scan: Scan,
          ticks: bool = True, seed: int = 62304):
    """The scan after `counts` coincidences, in a ring centered at (cx, cy)."""
    pal = c.pal
    paper = bool(pal.get("on_paper"))
    rng = np.random.default_rng(seed)
    n_draw = min(counts, 1400)
    evs = events(scan.truth, n_draw, r_in, rng)
    n_bright = min(counts, 16 if counts <= 1000 else 10)
    lw = 0.0052 * (r_in / RING_R[0]) ** 0.5
    gold, cream = rgb(pal["gold"]), rgb(pal["cream"])
    seg = lambda e: [(cx + a[2], cy + a[3], cx + a[4], cy + a[5]) for a in e]
    has_image = counts >= 4000
    # The web of faint lines: every line adds a little light, so the head shows where they cross.
    if n_draw > n_bright:
        cov = c.lines(seg(evs[n_bright:]), lw)
        a = float(np.clip(2.6 / math.sqrt(n_draw), 0.07, 0.42)) * (0.55 if has_image else 1.0)
        c.light(gold, cov * a * (1.6 if paper else 1.0))
    if has_image:
        img = scan.image(counts)
        n = img.shape[0]
        rr = np.hypot(*np.mgrid[-1:1:n * 1j, -1:1:n * 1j])
        v = np.clip(img, 0, 1) ** 0.9
        strength = float(np.clip(0.55 + 0.45 * (math.log10(counts) - 3.6) / 1.8, 0.55, 1.0))
        alpha = smoothstep(0.04, 0.30, v) * smoothstep(0.995, 0.96, rr) * strength
        place(c, cx, cy, colormap(pal["cmap"], v), alpha, 2 * r_in * IMAGE_SPAN)
    # The bright lines, with the annihilation marked on each.
    if n_bright:
        cov = c.lines(seg(evs[:n_bright]), lw * 1.5)
        a = 0.85 if counts <= 16 else (0.55 if not has_image else 0.32)
        c.light(gold, cov * a)
        if not paper:
            c.px += c.blur(cov, 0.03)[..., None] * gold * (0.55 * a)
        if counts <= 1000:
            X, Y = c.grid(cx, cy)
            dots = np.zeros(X.shape, dtype=np.float32)
            for e in evs[:n_bright]:
                dots = np.maximum(dots, smoothstep(0.034, 0.018, np.hypot(X - e[0], Y - e[1])))
            c.light(cream, dots * (1.0 if counts <= 16 else 0.8))
            if not paper:
                c.px += c.blur(dots, 0.05)[..., None] * gold * 0.8
    # The crystals: the ones a drawn line ends in, and with more counts the whole ring warms up.
    lit = np.zeros(N_CRYSTALS, dtype=np.float32)
    idx = (evs[:, 6:8] / (2 * np.pi) * N_CRYSTALS).astype(int) % N_CRYSTALS
    np.add.at(lit, idx[n_bright:].ravel(), 1.0)
    if lit.max() > 0:
        lit = np.clip(lit / max(1.0, np.percentile(lit[lit > 0], 90)), 0, 1) * (0.6 if n_draw > 200 else 0.9)
    if counts > 1400:
        lit = np.maximum(lit, min(0.62, 0.26 + 0.08 * math.log10(counts / 1400)))
    lit[idx[:n_bright].ravel()] = 1.0
    ring(c, cx, cy, r_in, r_out, lit, ticks)


def field_glow(c: Canvas, cx: float, cy: float, radius: float, fade_left: float | None = None):
    """A soft lighter field behind the ring. fade_left: the glow is gone left of this x (inches
    on the canvas), so the front's left edge is the spine's flat color."""
    if c.pal.get("on_paper"):
        return
    X, Y = c.grid(cx, cy)
    g = np.exp(-(X * X + Y * Y) / (2 * (0.62 * radius) ** 2)).astype(np.float32)
    if fade_left is not None:
        g *= smoothstep(fade_left, fade_left + 2.2, X + cx)
    c.over(rgb(c.pal["glow"]), g * 0.85)


# ---------------------------------------------------------------------------------------------

def front(pal, scan: Scan, dpi: int, path: Path, kind: str):
    """A front, with ART_BLEED on all four sides: the ring at the lower right, running off the
    trim, after FRONT_COUNTS[kind] coincidences."""
    c = Canvas(TRIM_W + 2 * ART_BLEED, TRIM_H + 2 * ART_BLEED, dpi, pal)
    cx, cy = ART_BLEED + RING_C[0], ART_BLEED + RING_C[1]
    field_glow(c, cx, cy, RING_R[1], fade_left=ART_BLEED + 0.15)
    scene(c, cx, cy, RING_R[0], RING_R[1], FRONT_COUNTS[kind], scan)
    c.save(path)


def back(pal, scan: Scan, dpi: int, path: Path):
    """The back: the flat field (it meets the spine) and the strip of five rings, the same scan
    as the counts come in. Bleed on the left, top and bottom; the right edge is the spine."""
    c = Canvas(ART_BLEED + TRIM_W, TRIM_H + 2 * ART_BLEED, dpi, pal)
    for x, counts in zip(STRIP_X, STRIP_COUNTS):
        scene(c, ART_BLEED + x, ART_BLEED + STRIP_Y, STRIP_R * 0.80, STRIP_R, counts, scan,
              ticks=False, seed=14971)
    c.save(path)


PART_R = (2.60, 3.12)                   # the Part opener's ring, on a square of PART_SIDE in
PART_SIDE = 7.2
PART_SEED = 113                         # its first lines of response cross the part of the ring a page shows
PART_DPI = 200                          # the white ring is printed 4.7 in wide: 306 ppi


def part(pal, scan: Scan, dpi: int, path: Path, counts: int):
    c = Canvas(PART_SIDE, PART_SIDE, dpi, pal)
    field_glow(c, PART_SIDE / 2, PART_SIDE / 2, PART_R[1] * 0.9)
    scene(c, PART_SIDE / 2, PART_SIDE / 2, PART_R[0], PART_R[1], counts, scan, seed=PART_SEED)
    # Outside the ring the picture fades into the page's flat field, in a circle, with the
    # glow that the scene drew there: the page shows no edge of the square.
    X, Y = c.grid(PART_SIDE / 2, PART_SIDE / 2)
    edge = smoothstep(PART_SIDE / 2 - 0.02, PART_R[1] * 1.04, np.hypot(X, Y))
    bg = rgb(pal["bg"])
    c.px = bg + (c.px - bg) * edge[..., None]
    c.save(path, quality=80, subsampling=2)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("what", choices=["covers", "parts", "strip"])
    ap.add_argument("png", nargs="?", type=Path)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--dpi", type=int, default=300)
    ap.add_argument("--only", help="one front kind, back volume or Part number")
    ap.add_argument("--cache", type=Path, help="an .npz file that keeps the reconstructions")
    args = ap.parse_args()
    assets = Path(__file__).resolve().parents[1] / "assets"
    scan = Scan(cache=args.cache)
    if args.what == "covers":
        out = args.out or assets
        for kind in FRONT_COUNTS:
            if args.only in (None, kind):
                front(PAPER if kind == "solutions" else NIGHT, scan, args.dpi, out / f"cover-front-{kind}.jpg", kind)
        for vol, pal in (("book", NIGHT), ("solutions", PAPER)):
            if args.only in (None, f"back-{vol}"):
                back(pal, scan, args.dpi, out / f"cover-back-{vol}.jpg")
        print(f"wrote the covers in {out}")
    elif args.what == "parts":
        out = args.out or assets / "parts"
        out.mkdir(parents=True, exist_ok=True)
        for i, counts in enumerate(PART_COUNTS):
            if args.only in (None, str(i)):
                part(NIGHT, scan, PART_DPI, out / f"part-{i:02d}.jpg", counts)
                part(WHITE, scan, PART_DPI, out / f"part-{i:02d}-bw.jpg", counts)
        print(f"wrote the Part openers' rings in {out}")
    else:
        dpi, side = 60, 2.6
        c = Canvas(7 * side, 2 * side, dpi, NIGHT)
        for i, counts in enumerate(PART_COUNTS):
            scene(c, (i % 7 + 0.5) * side, (1.5 - i // 7) * side, 1.0, 1.2, counts, scan, ticks=False)
        c.save(args.png)


if __name__ == "__main__":
    main()
