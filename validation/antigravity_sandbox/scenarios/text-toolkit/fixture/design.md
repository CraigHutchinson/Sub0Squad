# Text toolkit design

Four independent utilities, one module each. All are pure functions over `str`, deterministic, and import nothing outside the standard library.

## 1. Tidying whitespace

`collapse_whitespace(text)` (module `collapse`) returns `text` with every run of whitespace characters (space, tab, newline, carriage return) replaced by one space, and no leading or trailing space.

- `"  a \t b\n\nc  "` becomes `"a b c"`.
- An empty or all-whitespace input returns `""`.

## 2. Fitting text to a column

`wrap_words(text, width)` (module `wrap`) greedily packs the words of `text` (split on whitespace) into lines of at most `width` characters, joined with single spaces, and returns the lines joined with `"\n"`.

- A word longer than `width` sits alone on its own line, unbroken.
- No trailing spaces; no empty lines. Empty input returns `""`.
- `wrap_words("the quick brown fox", 10)` returns `"the quick\nbrown fox"`.

## 3. Headline capitalisation

`title_case(text)` (module `titlecase`) capitalises the first letter of each word and lowercases the rest, except the small words `a an and as at but by for in of on or the to` which stay lowercase unless they are the first or last word.

- Words are separated by single spaces in the input; keep the spacing.
- A hyphenated word is capitalised part by part: `"well-known"` becomes `"Well-Known"`.
- `"the lord of the rings"` becomes `"The Lord of the Rings"`.

## 4. URL slugs

`slugify(text)` (module `slug`) lowercases `text`, replaces every run of characters that are not ASCII letters or digits with one hyphen, and strips leading and trailing hyphens.

- `"Hello, World! 2026"` becomes `"hello-world-2026"`.
- Input with no letters or digits returns `""`.
