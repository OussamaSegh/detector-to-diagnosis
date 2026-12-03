#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests of tools/recon, the corrections of Chapter 27 (tool TL-30).

Synthetic data with known answers for each correction, and, when the directory of MiniDAQ's
programs is given, one simulated run end to end: the list-mode reader and the bin of every
coincidence must agree exactly with minidaq_listmode sino.

    test_recon.py [DIR_OF_MINIDAQ_SIM_AND_MINIDAQ_LISTMODE]
"""
import json
import pathlib
import subprocess
import sys
import tempfile
import unittest
from unittest import mock
import zlib

try:
    import numpy as np
except ImportError:  # ctest counts exit status 77 as skipped
    print("numpy is not installed: skipped")
    sys.exit(77)

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from tools.recon import chain, corrections as cor, fbp, listmode, mlem, project  # noqa: E402
from tools.recon import quality, sinogram as sg  # noqa: E402

BIN_DIR = None
N = sg.CRYSTALS_PER_RING


def header(fov=120.0, mrd=47):
    r_max = int(np.floor(np.arcsin(min(fov / sg.RADIUS_MM, 1.0)) * N / np.pi))
    return sg.Header(path=pathlib.Path("x.hdr"), radial_bins=2 * r_max + 1, views=N // 2,
                     slices=95, tof_bins=1, first_r=-r_max, max_ring_difference=mrd,
                     fov_radius_mm=fov, files={})


class Geometry(unittest.TestCase):
    def test_each_bin_holds_one_transaxial_pair(self):
        h = header(fov=149.0)
        ti, tj = sg.crystal_pairs(h)
        self.assertTrue((ti >= 0).all())
        self.assertTrue((ti < tj).all())
        pairs = set(zip(ti.ravel().tolist(), tj.ravel().tolist()))
        self.assertEqual(len(pairs), ti.size)

    def test_a_bins_line_is_where_its_coordinates_say(self):
        h = header()
        ti, tj = sg.crystal_pairs(h)
        ang = lambda t: (t + 0.5) * 2 * np.pi / N  # noqa: E731
        xa, ya = sg.RADIUS_MM * np.cos(ang(ti)), sg.RADIUS_MM * np.sin(ang(ti))
        xb, yb = sg.RADIUS_MM * np.cos(ang(tj)), sg.RADIUS_MM * np.sin(ang(tj))
        # Distance of the line from the axis, and its normal's angle modulo pi.
        dist = np.abs(xa * yb - xb * ya) / np.hypot(xb - xa, yb - ya)
        self.assertLess(np.abs(dist - np.abs(h.s_mm)[None, :]).max(), 1e-9)
        normal = np.mod(np.arctan2(ya + yb, xa + xb), np.pi)
        diff = np.abs(np.mod(normal - h.phi[:, None] + np.pi / 2, np.pi) - np.pi / 2)
        off_axis = np.abs(h.s_mm) > 1.0  # a line through the axis has no midpoint direction
        self.assertLessEqual(diff[:, off_axis].max(), 0.5 * np.pi / N + 1e-9)

    def test_axial_sum_is_the_sum_over_ring_pairs(self):
        rng = np.random.default_rng(1)
        a, b = rng.random((sg.RINGS, 3)), rng.random((sg.RINGS, 3))
        for mrd in (47, 10, 0):
            want = np.zeros((95, 3))
            for ra in range(sg.RINGS):
                for rb in range(sg.RINGS):
                    if abs(ra - rb) <= mrd:
                        want[ra + rb] += a[ra] * b[rb]
            self.assertLess(np.abs(sg.axial_sum(a, b, mrd) - want).max(), 1e-9, mrd)
        self.assertEqual(sg.ring_pairs_per_slice()[47], 48)
        self.assertEqual(sg.ring_pairs_per_slice()[0], 1)


class Randoms(unittest.TestCase):
    def test_singles_in_coincidence_are_subtracted(self):
        h = header()
        s = np.full(sg.RINGS * N, 1e5)
        r = cor.randoms_from_singles(s, 4000, 10.0, h, in_coincidence=np.full(sg.RINGS * N, 2e4))
        want = cor.randoms_from_singles(np.full(sg.RINGS * N, 8e4), 4000, 10.0, h)
        self.assertLess(np.abs(r - want).max(), 1e-12)

    def test_uniform_singles(self):
        h = header()
        s = np.full(sg.RINGS * N, 1e5)  # counts in 10 s: 10 kHz per crystal
        r = cor.randoms_from_singles(s, 4000, 10.0, h)
        per_lor = 2 * 4000e-12 * 1e4 * 1e4 * 10.0  # 2 tau s_a s_b t
        want = per_lor * sg.ring_pairs_per_slice()[:, None, None]
        self.assertLess(np.abs(r / want - 1).max(), 1e-9)

    def test_follows_each_crystals_rate(self):
        h = header()
        s = np.full((sg.RINGS, N), 1e5)
        s[5, 10] *= 3.0
        r = cor.randoms_from_singles(s.ravel(), 4000, 10.0, h, max_ring_difference=0)
        ti, tj = sg.crystal_pairs(h)
        hot = (ti == 10) | (tj == 10)
        self.assertAlmostEqual(r[10][hot].mean() / r[10][~hot].mean(), 3.0, places=9)
        self.assertAlmostEqual(r[12][hot].mean() / r[12][~hot].mean(), 1.0, places=9)
        self.assertEqual(r[11].max(), 0.0, "an odd slice holds no ring pair at mrd 0")


def efficiency_scan(rng, eff, m):
    """m coincidences of a centered source: crystal a anywhere, b in a fan of +-60 across the ring
    and in any ring, kept with the probability eff_a * eff_b."""
    a = rng.integers(0, sg.RINGS * N, m)
    ta = a % N
    tb = (ta + N // 2 + rng.integers(-60, 61, m)) % N
    b = rng.integers(0, sg.RINGS, m) * N + tb
    keep = rng.random(m) < eff.ravel()[a] * eff.ravel()[b]
    return a[keep], b[keep]


class Normalization(unittest.TestCase):
    def test_fan_sums_find_each_crystals_efficiency(self):
        rng = np.random.default_rng(2)
        eff = np.clip(rng.normal(0.9, 0.05, (sg.RINGS, N)), 0.05, 1.0)
        a, b = efficiency_scan(rng, eff, 40_000_000)
        found = cor.crystal_efficiencies(a, b, np.zeros(a.size, dtype=bool))
        truth = eff / eff.mean(axis=1, keepdims=True)
        err = found / truth - 1
        expected = 1 / np.sqrt(2 * a.size / eff.size)  # Poisson, per fan
        self.assertLess(err.std(), 1.15 * expected)
        self.assertLess(abs(err.mean()), 1e-3)

    def test_delayeds_are_subtracted(self):
        a = np.array([0, 0, 1])
        b = np.array([400, 401, 402])
        f = cor.fan_sums(a, b, np.where(np.array([False, True, False]), -1.0, 1.0))
        self.assertEqual(f.ravel()[0], 0.0)
        self.assertEqual(f.ravel()[1], 1.0)

    def test_products_are_the_mean_over_ring_pairs(self):
        h = header()
        eff = np.ones((sg.RINGS, N))
        eff[0, 3] = 0.5
        p = cor.efficiency_products(eff, h)
        ti, tj = sg.crystal_pairs(h)
        with3 = (ti == 3) | (tj == 3)
        self.assertAlmostEqual(p[0][with3].max(), 0.5)  # slice 0 is ring pair (0, 0) only
        self.assertAlmostEqual(p[1][with3].max(), 0.75)  # (0, 1) and (1, 0)
        self.assertAlmostEqual(p[1][~with3 & (ti >= 0)].min(), 1.0)

    def test_geometric_factors_divide_out_the_source(self):
        h = header()
        rng = np.random.default_rng(3)
        g_true = (1.0 + 0.2 * np.cos(h.s_mm / 40.0))[None, :] * np.linspace(0.5, 1.0, 95)[:, None]
        eff = np.clip(rng.normal(1.0, 0.05, (sg.RINGS, N)), 0.5, 1.5)
        prod = cor.efficiency_products(eff, h)
        chord = cor.cylinder_chords(h, 118.0)
        scan = prod * g_true[:, None, :] * chord[None, None, :]
        g = cor.geometric_factors(scan, prod, h, 118.0)
        inside = chord >= 20.0
        ratio = g[:, inside] / g_true[:, inside]
        self.assertLess(ratio.std() / ratio.mean(), 1e-9)


class Attenuation(unittest.TestCase):
    def test_a_line_in_the_plane(self):
        h = header()
        a = cor.attenuation_factors(h, 90.0, max_ring_difference=0)
        want = np.exp(-cor.MU_WATER_PER_MM * cor.cylinder_chords(h, 90.0))
        self.assertLess(np.abs(a[0, 0] - want).max(), 1e-12)
        self.assertLess(np.abs(a[1, 0] - 1.0).max(), 1e-12,
                        "an odd slice holds no ring pair at mrd 0")
        self.assertAlmostEqual(a[0, 0, h.radial_bins // 2], np.exp(-0.0096 * 180.0), places=12)

    def test_oblique_lines_are_longer(self):
        h = header()
        a = cor.attenuation_factors(h, 90.0)
        flat = cor.attenuation_factors(h, 90.0, max_ring_difference=0)
        mid = h.radial_bins // 2
        self.assertLess(a[47, 0, mid], flat[0, 0, mid])
        self.assertEqual(a[0, 0, mid], flat[0, 0, mid])  # slice 0: ring pair (0, 0) only
        outside = np.abs(h.s_mm) > 90.0
        self.assertTrue((a[:, :, outside] == 1.0).all())


class Scatter(unittest.TestCase):
    def test_tail_fit_recovers_a_gaussian_scatter(self):
        h = header()
        s = h.s_mm
        rng = np.random.default_rng(4)
        scale = rng.uniform(50, 100, (95, 1))  # one scale per slice, shared by its views
        scatter = np.broadcast_to(scale[..., None] * np.exp(-0.5 * (s / 70.0) ** 2),
                                  (95, h.views, h.radial_bins))
        trues = 400.0 * cor.cylinder_chords(h, 80.0) / 160.0
        est, sigma = cor.tail_fit_scatter(scatter + trues, h, 80.0, margin_mm=5.0, width_mm=40.0)
        self.assertAlmostEqual(sigma, 70.0, places=6)
        self.assertLess(np.abs(est / scatter - 1).max(), 1e-9)

    def test_tail_fit_scales_a_model_shape(self):
        h = header()
        s = h.s_mm
        shape = np.clip(1.0 - (s / 100.0) ** 2, 0.0, None) ** 2  # not a Gaussian
        scatter = 3.0 * np.broadcast_to(shape, (95, h.views, h.radial_bins))
        trues = 400.0 * cor.cylinder_chords(h, 80.0) / 160.0
        est, sigma = cor.tail_fit_scatter(scatter + trues, h, 80.0, shape=shape)
        self.assertIsNone(sigma)
        self.assertLess(np.abs(est - scatter).max(), 1e-9)

    def test_tail_fit_of_poisson_counts_with_low_sensitivity_bins(self):
        # Bins whose sensitivity n is 0.01 to 1 (the axial ends, a dead crystal's neighbors) and
        # a few counts each in the tails, one scale per slice: the likelihood scale's error is the
        # Poisson error of the slice's tail counts. A least-squares fit to counts / n weights the
        # bins of low n as much as the others and is 1.5 times as noisy here.
        h = header()
        s = h.s_mm
        rng = np.random.default_rng(5)
        shape = np.broadcast_to(np.exp(-0.5 * (s / 60.0) ** 2), (95, h.views, h.radial_bins))
        n = rng.uniform(0.01, 1.0, shape.shape)
        counts = rng.poisson(0.5 * shape * n)
        est, _ = cor.tail_fit_scatter(counts / n, h, 80.0, shape=shape, sensitivity=n)
        scale = est[:, 0, 113] / 0.5
        tails = (np.abs(s) >= 82.0) & (np.abs(s) <= 102.0)
        poisson = 1.0 / np.sqrt((0.5 * shape * n)[..., tails].sum(axis=(1, 2)))
        self.assertLess(np.sqrt(((scale - 1) ** 2).mean()), 1.2 * np.sqrt((poisson ** 2).mean()))
        self.assertAlmostEqual(scale.mean(), 1.0, delta=0.01)


class DeadTimeAndDecay(unittest.TestCase):
    def test_live_fractions(self):
        n = np.array([1e5, 5e5, 1e6])  # true rates per s
        tau = 200.0                     # ns
        m_np = n / (1 + n * tau * 1e-9)
        live = cor.live_fractions(m_np * 10, 10.0, tau)
        self.assertLess(np.abs(live - m_np / n).max(), 1e-12)
        m_p = n * np.exp(-n * tau * 1e-9)
        live = cor.live_fractions(m_p * 10, 10.0, tau, "paralyzable")
        self.assertLess(np.abs(live - m_p / n).max(), 1e-9)
        with self.assertRaises(ValueError):
            cor.live_fractions(n, 1.0, tau, "linear")
        self.assertAlmostEqual(cor.pair_live_fraction([0.9, 0.9, 0.9]), 0.81)
        self.assertAlmostEqual(cor.pair_live_fraction([1.0, 0.5]), 0.5)

    def test_decay(self):
        half = 6586.2  # s: F-18, 109.77 minutes
        self.assertAlmostEqual(cor.decay_factor(half, 0.0, half), 2.0)
        self.assertAlmostEqual(cor.decay_factor(0.0, 1e-6, half), 1.0, places=9)
        # The mean activity over a frame, integrated numerically.
        t = np.linspace(600.0, 1800.0, 200_001)
        mean = np.exp(-np.log(2) * t / half).mean()
        self.assertAlmostEqual(cor.decay_factor(600.0, 1200.0, half) * mean, 1.0, places=6)


class Compatibility(unittest.TestCase):
    def records(self):
        c = {"format": 1, "energy_window_kev": [435.0, 585.0], "coincidence_window_ps": 4000,
             "window_mode": "fixed"}
        cal = {"id": "CAL-0002", "version": 2, "crc32": "6c696a72"}
        return ({"run": {"corrections": dict(c), "calibration": dict(cal)}},
                {"run": {"corrections": dict(c), "calibration": dict(cal)}})

    def test_refuses_a_normalization_from_other_settings(self):
        # REQ: SRS-COR-003
        norm, run = self.records()
        self.assertEqual(cor.incompatibilities(norm, run), [])
        for key, value in (("energy_window_kev", [425.0, 650.0]), ("coincidence_window_ps", 3000),
                           ("window_mode", "per_single")):
            norm, run = self.records()
            norm["run"]["corrections"][key] = value
            problems = cor.incompatibilities(norm, run)
            self.assertEqual(len(problems), 1, key)
            self.assertIn(key, problems[0])
        norm, run = self.records()
        run["run"]["calibration"]["crc32"] = "00000000"
        self.assertIn("calibration", cor.incompatibilities(norm, run)[0])
        norm, run = self.records()
        del norm["run"]["calibration"]  # a simulated scan: the identity, unlike the run's table
        self.assertIn("calibration", cor.incompatibilities(norm, run)[0])
        norm, run = self.records()
        del run["run"]["corrections"]
        self.assertIn("no corrections", cor.incompatibilities(norm, run)[0])


DEFAULT_METADATA = b'{"records":{"delayed_window_ps":100000}}'


def write_listmode(path, records, metadata=DEFAULT_METADATA, damage=None, major=None, size=None):
    """A minimal list-mode file, as docs/formats/mdq-l2.md specifies it: one block. Records of
    listmode.RECORD_L1 make an MDQ-L1 file (docs/formats/mdq-l1.md); `major` and `size` override
    the header's version and record size."""
    size = records.dtype.itemsize if size is None else size
    if major is None:
        major = 1 if records.dtype == listmode.RECORD_L1 else 2
    meta_pad = metadata + b"\0" * (-len(metadata) % 8)
    head = bytearray(b"MDQL\r\n\x1a\n" + major.to_bytes(2, "little") + (0).to_bytes(2, "little"))
    head += (40 + len(meta_pad)).to_bytes(4, "little") + len(metadata).to_bytes(4, "little")
    head += bytes(4) + size.to_bytes(4, "little") + bytes(4) + meta_pad
    head += zlib.crc32(head).to_bytes(4, "little") + bytes(4)
    body = records.tobytes()
    block = bytearray(b"MDQB" + (0).to_bytes(4, "little") + len(records).to_bytes(4, "little"))
    block += (1).to_bytes(4, "little") + (1000).to_bytes(8, "little", signed=True)
    block += zlib.crc32(body).to_bytes(4, "little")
    block += zlib.crc32(block).to_bytes(4, "little")
    raw = bytearray(head + block + body)
    if damage is not None:
        raw[damage] ^= 0x01
    pathlib.Path(path).write_bytes(raw)


class Projection(unittest.TestCase):
    make = project.Projector  # tools/test_recon_cpp.py runs these tests on the C++ projector

    @classmethod
    def setUpClass(cls):
        cls.h = header()
        cls.s, cls.phi = project.bin_lines(cls.h)
        cls.A = cls.make(cls.s, cls.phi, n=96, pixel_mm=2.5)

    def test_each_view_interleaves_two_angles(self):
        # REQ: SRS-REC-001
        # The pair (i, j) has its normal at (i + j + 1) pi / N; r odd and r even alternate.
        ti, tj = sg.crystal_pairs(self.h)
        v, c = 10, np.flatnonzero(ti[10] >= 0)[:6]
        k = ti[v, c] + tj[v, c] + 1
        k = np.where(k >= sg.CRYSTALS_PER_RING, k - sg.CRYSTALS_PER_RING, k)
        self.assertTrue(np.allclose(self.phi[v, c], k * np.pi / sg.CRYSTALS_PER_RING))
        self.assertAlmostEqual(self.phi[v].mean(), self.h.phi[v], delta=0.01 * np.pi / 384)

    def test_the_backprojector_is_the_adjoint(self):
        # REQ: SRS-REC-001
        rng = np.random.default_rng(6)
        x = rng.random((96, 96))
        y = rng.random(self.s.shape)
        lhs = (self.A.forward(x) * y).sum()
        rhs = (x * self.A.back(y)).sum()
        self.assertAlmostEqual(lhs / rhs, 1.0, delta=1e-6)

    def test_a_disc_projects_to_its_chords(self):
        xs, ys = self.A.pixel_centers()
        disc = ((xs ** 2 + ys ** 2) <= 80.0 ** 2).astype(float)
        got = self.A.forward(disc)
        want = 2.0 * np.sqrt(np.clip(80.0 ** 2 - self.s ** 2, 0.0, None))
        inner = np.abs(self.s) < 70.0
        # A disc of square pixels has a ragged edge: about half a pixel of chord on each side.
        self.assertLess(np.abs(got - want)[inner].mean(), 1.0)
        self.assertLess(np.abs(got - want)[inner].max(), 4.0)

    def test_an_off_center_object_lies_on_its_sinusoid(self):
        # REQ: SRS-REC-001
        xs, ys = self.A.pixel_centers()
        blob = np.exp(-0.5 * ((xs - 40.0) ** 2 + (ys + 25.0) ** 2) / 3.0 ** 2)
        got = self.A.forward(blob)
        peak = self.s[np.arange(self.s.shape[0]), got.argmax(axis=1)]
        want = 40.0 * np.cos(self.phi[:, 0]) - 25.0 * np.sin(self.phi[:, 0])
        self.assertLess(np.abs(peak - want).max(), 1.6)  # half a radial bin at s = 47 mm


class Reconstruction(unittest.TestCase):
    make = project.Projector

    @classmethod
    def setUpClass(cls):
        cls.h = header()
        s, phi = project.bin_lines(cls.h)
        cls.A = cls.make(s, phi, n=64, pixel_mm=3.75)
        xs, ys = cls.A.pixel_centers()
        x = ((xs ** 2 + ys ** 2) <= 80.0 ** 2).astype(float)
        x[(xs - 35.0) ** 2 + ys ** 2 <= 15.0 ** 2] = 4.0
        cls.truth = x
        rng = np.random.default_rng(7)
        cls.mult = rng.uniform(0.3, 1.0, s.shape)  # normalization and attenuation
        cls.add = np.full(s.shape, 0.5)            # randoms and scatter
        cls.mean = mlem.expected(x, cls.A, cls.mult, cls.add)
        cls.y = rng.poisson(cls.mean).astype(float)

    def test_mlem_never_lowers_the_likelihood(self):
        # REQ: SRS-REC-002
        ll = []
        mlem.osem(self.y, self.A, self.mult, self.add, 12,
                  callback=lambda it, x: ll.append(
                      mlem.log_likelihood(self.y, mlem.expected(x, self.A, self.mult, self.add))))
        self.assertTrue(all(b >= a - 1e-6 * abs(a) for a, b in zip(ll, ll[1:])), ll)

    def test_one_subset_is_mlem_and_subsets_go_faster(self):
        # REQ: SRS-REC-003
        a = mlem.osem(self.y, self.A, self.mult, self.add, 3, n_subsets=1)
        b = mlem.osem(self.y, self.A, self.mult, self.add, 3)
        self.assertTrue(np.array_equal(a, b))
        ll = lambda x: mlem.log_likelihood(self.y, mlem.expected(x, self.A, self.mult, self.add))
        fast = mlem.osem(self.y, self.A, self.mult, self.add, 3, n_subsets=8)
        slow = mlem.osem(self.y, self.A, self.mult, self.add, 24)
        self.assertGreater(ll(fast), ll(a))
        self.assertAlmostEqual((ll(fast) - ll(a)) / (ll(slow) - ll(a)), 1.0, delta=0.05)

    def test_noiseless_data_give_the_object(self):
        # REQ: SRS-REC-002
        x = mlem.osem(self.mean, self.A, self.mult, self.add, 40, n_subsets=8)
        xs, ys = self.A.pixel_centers()
        inside = (xs ** 2 + ys ** 2 <= 70.0 ** 2) & ((xs - 35.0) ** 2 + ys ** 2 > 20.0 ** 2)
        hot = (xs - 35.0) ** 2 + ys ** 2 <= 10.0 ** 2
        self.assertAlmostEqual(x[inside].mean(), 1.0, delta=0.02)
        self.assertAlmostEqual(x[hot].mean(), 4.0, delta=0.12)
        self.assertGreaterEqual(x.min(), 0.0)

    def test_subsets_must_cover_the_views(self):
        # REQ: SRS-REC-003
        groups = mlem.subsets(192, 8)
        self.assertEqual(sorted(sum(groups, [])), list(range(192)))
        for g in groups:  # interleaved: every eighth view
            self.assertEqual(set(np.diff(g)), {8})
        for count in (0, 193):
            with self.assertRaises(ValueError):
                mlem.subsets(192, count)

    def test_unmeasured_bins_take_no_part(self):
        # REQ: SRS-REC-002
        mult = self.mult.copy()
        mult[:, ::7] = 0.0   # gaps: no line of response measured there
        y = self.y.copy()
        y[:, ::7] = 0.0
        noisy = self.y.copy()
        noisy[:, ::7] = 1000.0
        keep = noisy.copy()
        a = mlem.osem(y, self.A, mult, self.add, 2, n_subsets=4)
        b = mlem.osem(noisy, self.A, mult, self.add, 2, n_subsets=4)
        self.assertTrue(np.allclose(a, b, rtol=1e-12, atol=0.0))
        self.assertTrue(np.array_equal(noisy, keep))  # the counts are left as measured


class TofProjection(unittest.TestCase):
    """The projector with time of flight (Chapter 39); tools/test_recon_cpp.py runs these tests on
    the C++ projector too."""
    make = project.TofProjector

    @classmethod
    def setUpClass(cls):
        cls.h = header()
        cls.s, cls.phi = project.bin_lines(cls.h)
        # 25 bins of 100 ps cover +-187 mm along every line: the whole field of view.
        cls.A = cls.make(cls.s, cls.phi, n=96, pixel_mm=2.5, tof_bins=25, tof_bin_ps=100.0,
                         ctr_fwhm_ps=300.0)
        cls.plain = project.Projector(cls.s, cls.phi, n=96, pixel_mm=2.5)

    def test_the_backprojector_is_the_adjoint(self):
        # REQ: SRS-REC-007
        rng = np.random.default_rng(39)
        x = rng.random((96, 96))
        y = rng.random((*self.s.shape, 25))
        lhs = (self.A.forward(x) * y).sum()
        rhs = (x * self.A.back(y)).sum()
        self.assertAlmostEqual(lhs / rhs, 1.0, delta=1e-6)

    def test_the_tof_bins_add_up_to_the_projection_without_tof(self):
        # REQ: SRS-REC-007
        # An object within 110 mm of the axis: every step of it lies inside the TOF bins' range
        # with 3 standard deviations to spare.
        xs, ys = self.A.pixel_centers()
        x = np.random.default_rng(40).random((96, 96)) * (np.hypot(xs, ys) < 110.0)
        got = self.A.forward(x).sum(axis=2)
        want = self.plain.forward(x)
        self.assertLess(np.abs(got - want).max() / want.max(), 1e-5)

    def test_a_point_lies_where_its_time_of_flight_says(self):
        # REQ: SRS-REC-007
        # Along each line, from endpoint a (negative l) towards b, the TOF profile of a small blob
        # peaks at the blob's own position on the line, l = p . (-sin phi, cos phi).
        xs, ys = self.A.pixel_centers()
        px, py = 40.0, -25.0
        blob = np.exp(-0.5 * ((xs - px) ** 2 + (ys - py) ** 2) / 2.0 ** 2)
        got = self.A.forward(blob)
        centers = project.tof_bins_mm(25, 100.0)
        through = got.sum(axis=2).argmax(axis=1)
        for v in range(0, self.s.shape[0], 12):
            profile = got[v, through[v]]
            phi = self.phi[v, through[v]]
            want = -px * np.sin(phi) + py * np.cos(phi)
            mean = (profile * centers).sum() / profile.sum()
            self.assertAlmostEqual(mean, want, delta=2.0, msg=f"view {v}")

    def test_the_kernel_has_the_width_of_the_timing_resolution(self):
        # REQ: SRS-REC-007
        # A point at the center: the profile along every line is a Gaussian of FWHM c * 300 ps / 2
        # = 45 mm, sampled by bins of 15 mm (and blurred by them a little).
        xs, ys = self.A.pixel_centers()
        point = (np.hypot(xs, ys) < 2.0).astype(float)  # the four central pixels
        got = self.A.forward(point)
        centers = project.tof_bins_mm(25, 100.0)
        profile = got[0, got[0].sum(axis=1).argmax()]
        mean = (profile * centers).sum() / profile.sum()
        sd = np.sqrt((profile * (centers - mean) ** 2).sum() / profile.sum())
        want = np.sqrt((45.0 / 2.3548) ** 2 + 15.0 ** 2 / 12.0)
        self.assertAlmostEqual(sd, want, delta=1.0)

    def test_refuses_a_timing_that_cannot_be(self):
        # REQ: SRS-REC-007
        for bad in ({"tof_bins": 0}, {"tof_bin_ps": 0.0}, {"ctr_fwhm_ps": -1.0}):
            with self.assertRaises(ValueError, msg=bad):
                self.make(self.s, self.phi, n=16, pixel_mm=10.0, **bad)


class TofReconstruction(unittest.TestCase):
    make = project.TofProjector

    def test_noiseless_tof_data_give_the_object(self):
        # REQ: SRS-REC-002, SRS-REC-007
        s, phi = project.bin_lines(header())
        A = self.make(s, phi, n=64, pixel_mm=3.75, tof_bins=13, tof_bin_ps=200.0,
                      ctr_fwhm_ps=400.0)
        xs, ys = A.pixel_centers()
        x = ((xs ** 2 + ys ** 2) <= 80.0 ** 2).astype(float)
        x[(xs - 35.0) ** 2 + ys ** 2 <= 15.0 ** 2] = 4.0
        mult = np.random.default_rng(41).uniform(0.3, 1.0, s.shape)[..., None]
        mean = mlem.expected(x, A, mult, 0.05)
        got = mlem.osem(mean, A, mult, 0.05, 20, n_subsets=8)
        inside = (xs ** 2 + ys ** 2 <= 70.0 ** 2) & ((xs - 35.0) ** 2 + ys ** 2 > 20.0 ** 2)
        hot = (xs - 35.0) ** 2 + ys ** 2 <= 10.0 ** 2
        self.assertAlmostEqual(got[inside].mean(), 1.0, delta=0.02)
        self.assertAlmostEqual(got[hot].mean(), 4.0, delta=0.12)


class TofGuard(unittest.TestCase):
    """What a run record must say before its events are placed along their lines."""

    def run_record(self, **run):
        return {"run": {"timing": {"alarm_intervals": 0, "blocks": [{"alarm_intervals": 0}] * 3},
                        "hardware": {"boards": [{"clock_lock_losses": 0}] * 2}, **run}}

    def test_a_run_whose_time_base_held_passes(self):
        # REQ: SRS-REC-008
        chain.check_time_base_for_tof(self.run_record())
        chain.check_time_base_for_tof({"run": {"simulation": {}}})

    def test_a_run_at_alarm_is_refused_and_its_blocks_are_named(self):
        # REQ: SRS-REC-008
        r = self.run_record(timing={"alarm_intervals": 2, "blocks": [
            {"alarm_intervals": 0}, {"alarm_intervals": 2}, {"alarm_intervals": 0}]})
        with self.assertRaisesRegex(chain.TimeBaseError, r"2 intervals \(blocks \[1\]\)"):
            chain.check_time_base_for_tof(r)

    def test_a_lock_loss_or_no_verdict_is_refused(self):
        # REQ: SRS-REC-008
        r = self.run_record(hardware={"boards": [{"clock_lock_losses": 0}, {"clock_lock_losses": 1}]})
        with self.assertRaisesRegex(chain.TimeBaseError, r"boards \[1\]"):
            chain.check_time_base_for_tof(r)
        with self.assertRaisesRegex(chain.TimeBaseError, "no time base verdict"):
            chain.check_time_base_for_tof({"run": {"corrections": {}}})

    def test_a_count_that_is_not_a_count_is_refused(self):
        # REQ: SRS-REC-008
        # A null lock-loss count once read as 0 and passed: unknown is not "held".
        for bad in [None, "0", -1, True, 0.5]:
            r = self.run_record(hardware={"boards": [{"clock_lock_losses": 0}, {"clock_lock_losses": bad}]})
            with self.assertRaisesRegex(chain.TimeBaseError, "clock_lock_losses"):
                chain.check_time_base_for_tof(r)
            r = self.run_record(timing={"alarm_intervals": bad, "blocks": []})
            with self.assertRaisesRegex(chain.TimeBaseError, "alarm_intervals"):
                chain.check_time_base_for_tof(r)

    def test_binning_a_run_with_tof_checks_its_record_first(self):
        # REQ: SRS-REC-008
        r = self.run_record(timing={"alarm_intervals": 1, "blocks": [{"alarm_intervals": 1}]})
        with mock.patch.object(chain, "run_record", return_value=(r, None)), \
                mock.patch.object(chain.sg, "bin_2d") as binned:
            with self.assertRaises(chain.TimeBaseError):
                chain.tof_sinograms("run", None, 21, 100.0)
            binned.assert_not_called()


class ImageQuality(unittest.TestCase):
    make = project.Projector

    def test_a_width_is_interpolated_from_a_parabolic_peak(self):
        # REQ: SRS-IQ-001
        # Straight sides and a symmetric top: exact at any level.
        p = np.array([0, 0, 1, 3, 4, 5, 4, 3, 1, 0, 0], dtype=float)
        self.assertAlmostEqual(quality.width(p, 2.0), 2.0 * (7.25 - 2.75), places=12)
        self.assertAlmostEqual(quality.width(p, 1.0, 0.1), 8.5 - 1.5, places=12)
        # A Gaussian of 3.5 samples FWHM, wherever it falls: within 3% (FWHM) and 4% (FWTM).
        for center in np.arange(20.0, 21.0, 0.125):
            g = np.exp(-0.5 * ((np.arange(41) - center) / 1.5) ** 2)
            self.assertAlmostEqual(quality.width(g, 1.0) / (1.5 * 2.3548), 1.0, delta=0.03)
            self.assertAlmostEqual(quality.width(g, 1.0, 0.1) / (1.5 * 4.2919), 1.0, delta=0.04)
            self.assertAlmostEqual(quality.parabolic_peak(g)[0], center, delta=0.05)

    def test_a_profile_that_does_not_fall_is_refused(self):
        # REQ: SRS-IQ-001
        with self.assertRaises(ValueError):
            quality.width(np.array([5.0, 4.0, 3.0, 1.0, 0.0]), 1.0)  # peak on the first sample
        with self.assertRaises(ValueError):
            quality.width(np.array([0.0, 1.0, 3.0, 4.0, 3.0]), 1.0, 0.5)

    def test_fbp_gives_a_disc_its_value_and_a_point_its_place(self):
        # REQ: SRS-IQ-002
        h = header()
        s, phi = project.bin_lines(h, 156.0)
        a = self.make(s, phi, n=128, pixel_mm=2.0)
        xs, ys = a.pixel_centers()
        disc = (np.hypot(xs - 20.0, ys + 10.0) <= 40.0).astype(float)
        img = fbp.fbp(a.forward(disc), h, 156.0, n=128, pixel_mm=2.0, projector=self.make)
        inner = np.hypot(xs - 20.0, ys + 10.0) <= 30.0
        self.assertAlmostEqual(img[inner].mean(), 1.0, delta=0.01)
        self.assertLess(img[inner].std(), 0.02)
        blob = np.exp(-0.5 * ((xs - 40.0) ** 2 + (ys + 26.0) ** 2) / 1.5 ** 2)
        img = fbp.fbp(a.forward(blob), h, 156.0, n=128, pixel_mm=2.0, projector=self.make)
        rows, cols = quality.point_profiles(img)
        x = (quality.parabolic_peak(rows)[0] - 63.5) * 2.0
        y = (quality.parabolic_peak(cols)[0] - 63.5) * 2.0
        self.assertAlmostEqual(x, 40.0, delta=0.5)
        self.assertAlmostEqual(y, -26.0, delta=0.5)

    def test_background_variability_is_the_spread_of_region_means(self):
        # REQ: SRS-IQ-003
        c = (np.arange(128) - 63.5) * 1.0
        xs, ys = np.meshgrid(c, c, indexing="xy")
        centers = [(40.0 * np.cos(t), 40.0 * np.sin(t)) for t in np.arange(12) * np.pi / 6]
        levels = 10.0 + np.array([1, -1, 2, -2, 0, 0, 1, -1, 3, -3, 0, 0], dtype=float)
        img = np.full((128, 128), 10.0)
        for (cx, cy), v in zip(centers, levels):
            img[quality.disc(xs, ys, cx, cy, 6.0)] = v
        m, var = quality.background_variability(img, xs, ys, centers, 6.0)
        self.assertAlmostEqual(m, 10.0, places=12)
        self.assertAlmostEqual(var, np.std(levels, ddof=1) / 10.0, places=12)
        self.assertAlmostEqual(quality.contrast_recovery(2.5, 1.0, 4.0), 0.5)
        self.assertAlmostEqual(quality.contrast_recovery(1.0, 1.0, 4.0), 0.0)

    def test_background_regions_are_placed_the_same_way_and_kept_out(self):
        # REQ: SRS-IQ-003
        keep = [(40.0, 0.0, 32.0), (-20.0, 35.0, 28.0), (-20.0, -35.0, 25.0)]
        a = quality.place_background_rois(12, keep, 70.0, 12.0, spacing_mm=22.0)
        self.assertEqual(a, quality.place_background_rois(12, keep, 70.0, 12.0, spacing_mm=22.0))
        for cx, cy in a:
            self.assertLessEqual(np.hypot(cx, cy) + 12.0, 70.0)
            for x, y, d in keep:
                self.assertGreaterEqual(np.hypot(cx - x, cy - y), d)
        pairs = [np.hypot(p[0] - q[0], p[1] - q[1]) for i, p in enumerate(a) for q in a[i + 1:]]
        self.assertGreaterEqual(min(pairs), 22.0)
        with self.assertRaises(ValueError):
            quality.place_background_rois(40, keep, 70.0, 12.0)


class ListMode(unittest.TestCase):
    def records(self, dtype=listmode.RECORD):
        r = np.zeros(3, dtype=dtype)
        r["time_offset"] = [0, 5, 9]
        r["crystal_a"] = [10, 0x7FFF, 20 | 0x8000]
        r["crystal_b"] = [200, 1, 300]
        r["dt_ps"] = [100, 0, 100_050]
        r["energy_a"] = [511 * 32, 0, 500 * 32]
        if "node_a" in dtype.names:
            r["node_a"] = [0, 1, 1]
            r["node_b"] = [1, 0xFF, 0]
        return r

    def test_reads_events_and_skips_tags(self):
        with tempfile.TemporaryDirectory() as d:
            p = pathlib.Path(d) / "a.mdql"
            write_listmode(p, self.records())
            meta, c = listmode.read_file(p)
            self.assertEqual(meta["records"]["delayed_window_ps"], 100000)
            self.assertEqual(c["crystal_a"].tolist(), [10, 20])
            self.assertEqual(c["crystal_b"].tolist(), [200, 300])
            self.assertEqual(c["delayed"].tolist(), [False, True])
            self.assertEqual(c["time_ps"].tolist(), [1000, 1009])
            self.assertEqual(c["energy_a_kev"].tolist(), [511.0, 500.0])
            self.assertEqual(c["node_a"].tolist(), [0, 1])
            self.assertEqual(c["node_b"].tolist(), [1, 0])

    def test_reads_an_mdq_l1_file_without_nodes(self):
        # REQ: SRS-LMF-009
        with tempfile.TemporaryDirectory() as d:
            p = pathlib.Path(d) / "a.mdql"
            write_listmode(p, self.records(listmode.RECORD_L1))
            _, c = listmode.read_file(p)
            self.assertEqual(c["crystal_a"].tolist(), [10, 20])
            self.assertEqual(c["time_ps"].tolist(), [1000, 1009])
            self.assertEqual(c["node_a"].tolist(), [listmode.NO_NODE] * 2)

    def test_refuses_a_record_size_that_is_not_its_versions(self):
        # REQ: SRS-LMF-009
        with tempfile.TemporaryDirectory() as d:
            p = pathlib.Path(d) / "a.mdql"
            for records, major, size in ((self.records(), 1, None),
                                         (self.records(listmode.RECORD_L1), 2, None),
                                         (self.records(), 2, 16), (self.records(), 3, None)):
                write_listmode(p, records, major=major, size=size)
                with self.assertRaises(listmode.FormatError, msg=f"{major} {size}"):
                    listmode.read_file(p)

    def test_refuses_a_damaged_file(self):
        with tempfile.TemporaryDirectory() as d:
            p = pathlib.Path(d) / "a.mdql"
            for at in (0, 20, -1, -20 * 3 - 5):  # magic, file header, a record, the block header
                write_listmode(p, self.records(), damage=at)
                with self.assertRaises(listmode.FormatError, msg=str(at)):
                    listmode.read_file(p)


class EndToEnd(unittest.TestCase):
    """One short simulated run: the Python reader and bins against minidaq_listmode sino."""

    def test_bins_agree_with_the_histogrammer(self):
        # REQ: SRS-COR-002
        if BIN_DIR is None:
            self.skipTest("no program directory given")
        with tempfile.TemporaryDirectory() as d:
            d = pathlib.Path(d)
            (d / "lm").mkdir()
            subprocess.run([str(BIN_DIR / "minidaq_sim"), "--activity", "5e6", "--seconds", "0.05",
                            "--efficiency-spread", "0.05", "--listmode", str(d / "lm"),
                            "--truth-sino", str(d / "lm" / "truth")],
                           check=True, capture_output=True)
            files = sorted((d / "lm").glob("*.mdql"))
            subprocess.run([str(BIN_DIR / "minidaq_listmode"), "sino", "--out", str(d / "s"),
                            *map(str, files)], check=True, capture_output=True)
            h = sg.read_header(d / "s.hdr")
            record, c = listmode.read_run(next((d / "lm").glob("*.run.json")))
            mine = {k: np.zeros(h.shape) for k in ("prompts", "delayeds")}
            # Each coincidence's bin, from the same pairing.
            ti, tj = sg.crystal_pairs(h)
            where = np.full((N, N, 2), -1, dtype=np.int64)
            v, col = np.nonzero(ti >= 0)
            where[ti[v, col], tj[v, col]] = np.stack([v, col], axis=1)
            where[tj[v, col], ti[v, col]] = np.stack([v, col], axis=1)
            ra, rb = sg.ring_of(c["crystal_a"]), sg.ring_of(c["crystal_b"])
            vc = where[sg.transaxial_of(c["crystal_a"]), sg.transaxial_of(c["crystal_b"])]
            ok = (vc[:, 0] >= 0) & (np.abs(ra - rb) <= h.max_ring_difference)
            for k, sel in (("prompts", ~c["delayed"]), ("delayeds", c["delayed"])):
                m = ok & sel
                np.add.at(mine[k], (ra[m] + rb[m], vc[m, 0], vc[m, 1]), 1.0)
                self.assertTrue(np.array_equal(mine[k], sg.read(h, k)), k)
            # The truth sinograms add up to the prompts.
            t = sg.read_header(d / "lm" / "truth.hdr")
            parts = sum(sg.read(t, k) for k in ("trues", "scatters", "randoms"))
            self.assertTrue(np.array_equal(parts, sg.read(t, "prompts")))
            self.assertTrue(np.array_equal(sg.read(t, "prompts"), mine["prompts"]))
            # The run record's corrections: every crystal's singles.
            k = record["run"]["corrections"]
            self.assertEqual(len(k["singles_per_crystal"]), sg.RINGS * N)
            self.assertEqual(sum(k["singles_per_crystal"]), k["singles_in_window"])
            self.assertEqual(k["prompts"], int((~c["delayed"]).sum()))

    def test_tof_bins_agree_with_the_histogrammer(self):
        # REQ: SRS-REC-007
        # A point source 60 mm off center, so that tau is far from 0 on most lines; the Python
        # binning, the histogrammer and the projector must agree on which end is which.
        if BIN_DIR is None:
            self.skipTest("no program directory given")
        with tempfile.TemporaryDirectory() as d:
            d = pathlib.Path(d)
            (d / "lm").mkdir()
            subprocess.run([str(BIN_DIR / "minidaq_sim"), "--activity", "2e6", "--seconds", "0.1",
                            "--source", "point", "--center", "60,-30,0", "--seed", "39",
                            "--listmode", str(d / "lm")], check=True, capture_output=True)
            files = sorted((d / "lm").glob("*.mdql"))
            subprocess.run([str(BIN_DIR / "minidaq_listmode"), "sino", "--out", str(d / "s"),
                            "--tof-bins", "5", "--tof-bin-ps", "250", *map(str, files)],
                           check=True, capture_output=True)
            h = sg.read_header(d / "s.hdr")
            _, c = listmode.read_run(next((d / "lm").glob("*.run.json")))
            mine = sg.bin_2d(c, h, tof_bins=5, tof_bin_ps=250)
            for k, got in zip(("prompts", "delayeds"), mine):
                theirs = sg.read(h, k).sum(axis=1)                 # (tof, views, radial)
                self.assertTrue(np.array_equal(got, np.moveaxis(theirs, 0, -1)), k)
            # Along the lines through the point, the mean TOF position is the point's.
            prompts = mine[0]
            _, phi = project.bin_lines(h)
            centers = project.tof_bins_mm(5, 250.0)
            through = prompts.sum(axis=2).argmax(axis=1)
            v = np.arange(h.views)
            profile = prompts[v, through]
            mean = (profile * centers).sum(axis=1) / profile.sum(axis=1)
            want = -60.0 * np.sin(phi[v, through]) - 30.0 * np.cos(phi[v, through])
            # Five bins of 37 mm cut the Gaussian's tails off, which pulls the mean towards the
            # middle a little: a slope just below 1. The wrong end would give a slope of -1.
            slope = (mean * want).sum() / (want * want).sum()
            self.assertAlmostEqual(slope, 0.95, delta=0.08)
            self.assertGreater(np.corrcoef(mean, want)[0, 1], 0.95)


if __name__ == "__main__":
    if len(sys.argv) > 1:
        BIN_DIR = pathlib.Path(sys.argv.pop(1))
    unittest.main()
