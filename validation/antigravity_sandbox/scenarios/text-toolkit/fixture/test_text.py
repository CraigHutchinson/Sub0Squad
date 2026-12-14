import unittest

from collapse import collapse_whitespace
from slug import slugify
from titlecase import title_case
from wrap import wrap_words


class TextTests(unittest.TestCase):
    def test_collapse(self):
        self.assertEqual(collapse_whitespace("  a \t b\n\nc  "), "a b c")
        self.assertEqual(collapse_whitespace(" \n\t "), "")
        self.assertEqual(collapse_whitespace(""), "")
        self.assertEqual(collapse_whitespace("one"), "one")

    def test_wrap(self):
        self.assertEqual(wrap_words("the quick brown fox", 10), "the quick\nbrown fox")
        self.assertEqual(wrap_words("a verylongwordhere b", 5), "a\nverylongwordhere\nb")
        self.assertEqual(wrap_words("", 10), "")
        self.assertEqual(wrap_words("aa bb cc", 5), "aa bb\ncc")
        self.assertEqual(wrap_words("aa  bb\n cc", 8), "aa bb cc")

    def test_title_case(self):
        self.assertEqual(title_case("the lord of the rings"), "The Lord of the Rings")
        self.assertEqual(title_case("a well-known STORY to tell"), "A Well-Known Story to Tell")
        self.assertEqual(title_case("war and peace"), "War and Peace")
        self.assertEqual(title_case("what are you looking at"), "What Are You Looking At")
        self.assertEqual(title_case(""), "")

    def test_slugify(self):
        self.assertEqual(slugify("Hello, World! 2026"), "hello-world-2026")
        self.assertEqual(slugify("  --Already-Slug--  "), "already-slug")
        self.assertEqual(slugify("!!!"), "")
        self.assertEqual(slugify("Café au lait"), "caf-au-lait")


if __name__ == "__main__":
    unittest.main()
