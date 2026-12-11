"""Deterministic verification suite for the Antigravity sandbox fixture."""

from __future__ import annotations

import unittest

import calc


class TestSandboxCalc(unittest.TestCase):
    def test_evaluate_add_sub(self) -> None:
        self.assertEqual(calc.evaluate("10 + 5 - 3"), 12.0)
        self.assertEqual(calc.evaluate("10-5"), 5.0)
        self.assertEqual(calc.evaluate("2 + -3"), -1.0)

    def test_evaluate_precedence(self) -> None:
        self.assertEqual(calc.evaluate("2 + 3 * 4"), 14.0)
        self.assertEqual(calc.evaluate("10 - 6 / 2"), 7.0)
        self.assertEqual(calc.evaluate("-3 + 5 * 2"), 7.0)
        self.assertEqual(calc.evaluate("1.5 * 2 + 0.5"), 3.5)

    def test_evaluate_invalid_and_div_zero(self) -> None:
        with self.assertRaises(ZeroDivisionError) as ctx:
            calc.evaluate("8 / 0")
        self.assertEqual(str(ctx.exception), "division by zero")
        with self.assertRaises(ValueError):
            calc.evaluate("2 + 3a")

    def test_clamp_in_range(self) -> None:
        self.assertEqual(calc.clamp(5, 0, 10), 5)

    def test_clamp_bounds(self) -> None:
        self.assertEqual(calc.clamp(-2, 0, 10), 0)
        self.assertEqual(calc.clamp(15, 0, 10), 10)

    def test_clamp_invalid_bounds(self) -> None:
        with self.assertRaises(ValueError) as ctx:
            calc.clamp(5, 10, 0)
        self.assertEqual(str(ctx.exception), "lo must be <= hi")

    def test_format_summary_values(self) -> None:
        self.assertEqual(
            calc.format_summary("scores", [1, 2, 4]),
            "scores: count=3, min=1, max=4, mean=2.33",
        )

    def test_format_summary_empty(self) -> None:
        self.assertEqual(calc.format_summary("items", []), "items: empty")


if __name__ == "__main__":
    unittest.main(verbosity=2)
