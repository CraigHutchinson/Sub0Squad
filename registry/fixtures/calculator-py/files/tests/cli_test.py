import unittest

from helpers.cli import run


class CliTests(unittest.TestCase):
    def test_prints_the_result(self):
        self.assertEqual(run("2^3^2"), ("512\n", 0))

    def test_joins_arguments(self):
        self.assertEqual(run("1", "+", "2"), ("3\n", 0))

    def test_rounds_floating_noise(self):
        self.assertEqual(run("0.1+0.2"), ("0.3\n", 0))

    def test_degrees_flag(self):
        self.assertEqual(run("--degrees", "sin(90)"), ("1\n", 0))

    def test_error_message_and_status(self):
        out, code = run("1/0")
        self.assertTrue(out.startswith("Error:"))
        self.assertNotEqual(code, 0)

    def test_screen_frame(self):
        expected = ("+--------------------------------------+\n| 2+2                                  |\n"
                    "| = 4                                  |\n+--------------------------------------+\n")
        self.assertEqual(run("--screen", "2+2"), (expected, 0))
