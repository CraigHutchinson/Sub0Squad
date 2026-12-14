import unittest

from calc.engine import evaluate


class EvalTests(unittest.TestCase):
    def near(self, expr, want, degrees=False):
        self.assertAlmostEqual(evaluate(expr, degrees), want, places=9)

    def test_addition_and_subtraction(self):
        self.near("1+2", 3)
        self.near("10-4-3", 3)

    def test_multiplication_and_division(self):
        self.near("6*7", 42)
        self.near("7/2", 3.5)

    def test_precedence(self):
        self.near("2+3*4", 14)
        self.near("(2+3)*4", 20)

    def test_power_is_right_associative(self):
        self.near("2^3^2", 512)

    def test_unary_minus_binds_looser_than_power(self):
        self.near("-2^2", -4)
        self.near("2^-1", 0.5)

    def test_modulo(self):
        self.near("10%3", 1)

    def test_factorial(self):
        self.near("5!", 120)
        self.near("0!", 1)

    def test_decimals(self):
        self.near("1.5+.5", 2)
        self.near("1.5e2", 150)

    def test_constants(self):
        self.near("pi", 3.14159265358979)
        self.near("e", 2.71828182845905)
        self.near("tau", 6.28318530717959)

    def test_radians(self):
        self.near("sin(0)", 0)
        self.near("cos(pi)", -1)

    def test_degrees(self):
        self.near("sin(90)", 1, True)
        self.near("asin(1)", 90, True)

    def test_logarithms(self):
        self.near("ln(e)", 1)
        self.near("log(1000)", 3)
        self.near("log2(8)", 3)

    def test_roots_and_rounding(self):
        self.near("sqrt(16)", 4)
        self.near("cbrt(27)", 3)
        self.near("floor(2.7)", 2)
        self.near("round(2.5)", 3)

    def test_two_argument_functions(self):
        self.near("pow(2,10)", 1024)
        self.near("min(3,4)", 3)
        self.near("max(3,4)", 4)

    def test_division_by_zero_raises(self):
        with self.assertRaises(ValueError):
            evaluate("1/0")
        with self.assertRaises(ValueError):
            evaluate("1%0")

    def test_invalid_input_raises(self):
        for bad in ["foo", "sqrt(-1)", "(1+2", "1+", "2 $ 3", "sin(1,2)"]:
            with self.assertRaises(ValueError, msg=bad):
                evaluate(bad)
