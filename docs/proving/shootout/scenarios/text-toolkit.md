# Scenario: text-toolkit

Four workers each implement one small text utility (`collapse_whitespace`, `wrap_words`, `title_case`, `slugify`) in its own module of a Python package, from `design.md`.
The design's headings are prose (`## 2. Fitting text to a column`) and do not carry the function names, so a worker cannot open its section by name. Four workers, not three.

- **Defined by data:** `validation/antigravity_sandbox/scenarios/text-toolkit/` (`scenario.json`, `fixture/`, `solution/`); no runner code. See [adding a scenario](../method.md#adding-a-scenario).
- **Oracle:** `python -m unittest test_text` in a copy of the finished sandbox; files that are not assigned must stay byte-identical.
- **Use:** a held-out scenario for prompt and server changes: it was written after the tuning iterations began and never used to tune. A change that only helps scenarios whose spec headings match code names does not help here.
