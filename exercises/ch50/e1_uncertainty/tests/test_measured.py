# SPDX-License-Identifier: MIT
"""Acceptance tests of Exercise 50.1."""
import unittest

from measured import compare, round_uncertainty, state


class RoundUncertainty(unittest.TestCase):
    def test_two_digits_when_the_leading_three_are_100_to_354(self):
        self.assertEqual(round_uncertainty(0.0123), ("0.012", 3))
        self.assertEqual(round_uncertainty(0.354), ("0.35", 2))
        self.assertEqual(round_uncertainty(2.6), ("2.6", 1))

    def test_one_digit_when_they_are_355_to_949(self):
        self.assertEqual(round_uncertainty(0.0355), ("0.04", 2))
        self.assertEqual(round_uncertainty(0.47), ("0.5", 1))
        self.assertEqual(round_uncertainty(8.2), ("8", 0))

    def test_950_to_999_go_up_to_the_next_power_with_two_digits(self):
        self.assertEqual(round_uncertainty(0.0961), ("0.10", 2))
        self.assertEqual(round_uncertainty(9.7), ("10", 0))

    def test_large_uncertainties_round_to_tens_or_hundreds(self):
        self.assertEqual(round_uncertainty(230), ("230", -1))
        self.assertEqual(round_uncertainty(4400), ("4000", -3))

    def test_a_measured_value_has_an_uncertainty(self):
        for bad in (0, -0.1, float("nan"), float("inf")):
            with self.assertRaises(ValueError):
                round_uncertainty(bad)


class State(unittest.TestCase):
    def test_the_value_keeps_the_decimals_of_its_uncertainty(self):
        self.assertEqual(state(2.3149, 0.0123, "%"), "2.315 ± 0.012 %")
        self.assertEqual(state(412.6, 8.2, "kcps"), "413 ± 8 kcps")
        self.assertEqual(state(0.81234, 0.047), "0.81 ± 0.05")

    def test_zeros_that_the_uncertainty_makes_significant_are_kept(self):
        self.assertEqual(state(1.5, 0.0123, "ns"), "1.500 ± 0.012 ns")
        self.assertEqual(state(3.0, 0.0961), "3.00 ± 0.10")

    def test_large_values_round_to_the_same_place_as_the_uncertainty(self):
        self.assertEqual(state(12345, 230, "counts"), "12350 ± 230 counts")
        self.assertEqual(state(-12345, 230), "-12350 ± 230")

    def test_halves_round_away_from_zero_not_to_even(self):
        self.assertEqual(state(0.125, 0.012), "0.125 ± 0.012")
        self.assertEqual(state(2.25, 0.4), "2.3 ± 0.4")
        self.assertEqual(state(-2.25, 0.4), "-2.3 ± 0.4")


class Compare(unittest.TestCase):
    def test_the_uncertainty_of_a_difference_adds_in_quadrature(self):
        diff, sigma, verdict = compare(10.0, 0.3, 10.5, 0.4)
        self.assertEqual((diff, sigma), ("+0.5", "0.5"))
        self.assertEqual(verdict, "not distinguishable")

    def test_a_difference_beyond_k_sigma_is_a_change(self):
        self.assertEqual(compare(100.0, 1.0, 96.0, 1.0), ("-4.0", "1.4", "lower"))
        self.assertEqual(compare(100.0, 1.0, 104.0, 1.0), ("+4.0", "1.4", "higher"))
        self.assertEqual(compare(100.0, 1.0, 104.0, 1.0, k=2.5), ("+4.0", "1.4", "higher"))
        self.assertEqual(compare(100.0, 1.0, 104.0, 1.0, k=3), ("+4.0", "1.4", "not distinguishable"))

    def test_exactly_k_sigma_is_not_yet_a_change(self):
        self.assertEqual(compare(0.0, 3.0, 10.0, 4.0)[2], "not distinguishable")


if __name__ == "__main__":
    unittest.main()
