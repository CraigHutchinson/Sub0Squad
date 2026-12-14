#!/usr/bin/env python3
"""Model-free checks of the shootout results store and its generated documents."""

from __future__ import annotations

import copy
import unittest

import fixture_identity
import shootout_store as store


def arm(**kw) -> dict:
    row = {c: None for c in store.COLUMNS}
    row.update(id="a", date="2026-12-14", role="control", paired=False, scenario="order-ledger", layout="single-file", fixture_provenance="inferred", runner="r", model="m",
              profile="p", profile_class="control", validity="valid", requests=1, input_total=100, input_uncached=50, tool_failures=0, tests_passed=True)
    row.update(kw)
    return row


def pair() -> list[dict]:
    return [arm(id="c"), arm(id="x", role="canvas", control_ref="c", canvas_version="1.0.0", profile="neutral", profile_class="neutral", input_total=150)]


class RealStore(unittest.TestCase):
    def test_validates(self) -> None:
        self.assertEqual(store.validate(store.load()), [])

    def test_generated_documents_are_current(self) -> None:
        stale = [p.name for p, text in store.generated(store.load()).items() if not p.exists() or p.read_text(encoding="utf-8") != text]
        self.assertEqual(stale, [], "run: python3 validation/antigravity_sandbox/shootout_store.py render")

    def test_registered_fixtures_match_the_current_sandboxes(self) -> None:
        reg = store.registry()["scenarios"]
        for slug in ("report-pipeline", "order-ledger"):
            for layout in ("multi-file", "single-file"):
                known = {v["sha256"] for v in reg[slug]["fixtures"][layout]}
                self.assertIn(fixture_identity.materialised_sha256(slug, layout), known, f"{slug}/{layout} changed: register the new hash with the reason")


class Rules(unittest.TestCase):
    def test_a_clean_pair_validates(self) -> None:
        self.assertEqual(store.validate(pair()), [])

    def test_void_needs_reason_and_evidence(self) -> None:
        rows = pair()
        rows[1]["validity"] = "void"
        self.assertTrue(any("void without" in e for e in store.validate(rows)))
        rows[1].update(void_reason="runtime_fault", evidence="exit 0xC0000139")
        self.assertEqual(store.validate(rows), [])
        rows[1]["void_reason"] = "unlucky"
        self.assertTrue(store.validate(rows))

    def test_canvas_needs_a_control_and_a_version(self) -> None:
        rows = pair()
        rows[1]["control_ref"] = None
        self.assertTrue(any("without control_ref" in e for e in store.validate(rows)))
        rows = pair()
        rows[1]["canvas_version"] = None
        self.assertTrue(any("without canvas_version" in e for e in store.validate(rows)))

    def test_an_unregistered_fixture_hash_is_refused(self) -> None:
        rows = pair()
        rows[0].update(fixture_provenance="hashed", fixture_sha256="0" * 64)
        self.assertTrue(any("not a registered version" in e for e in store.validate(rows)))

    def test_unavailable_is_not_zero(self) -> None:
        rows = pair()
        rows[0]["cost_usd"] = None
        self.assertIn("n/a", store.fmt_cost([r["cost_usd"] for r in rows]))


class Overview(unittest.TestCase):
    def test_one_version_only_and_no_iteration_or_void_arms(self) -> None:
        rows = pair()
        rows.append(arm(id="y", role="canvas", control_ref="c", canvas_version="2.0.0", profile="neutral", profile_class="neutral", input_total=90))
        rows.append(arm(id="z", role="canvas", control_ref="c", canvas_version="1.0.0", profile="round-3", profile_class="iteration", input_total=10))
        rows.append(arm(id="v", role="canvas", control_ref="c", canvas_version="1.0.0", profile="neutral", profile_class="neutral", input_total=999,
                        validity="void", void_reason="timeout", evidence="killed at 360 s"))
        text = store.render_overview(rows, "1.0.0")
        self.assertIn("+50.0%", text)
        self.assertNotIn("-10.0%", text)       # the 2.0.0 arm
        self.assertNotIn("round-3", text)      # iteration rounds stay in history
        self.assertNotIn("999", text)          # void arms never enter a delta
        self.assertIn("1/2", text)             # valid / attempted

    def test_trend_keeps_versions_in_separate_columns(self) -> None:
        rows = pair() + [arm(id="y", role="canvas", control_ref="c", canvas_version="2.0.0", profile="neutral", profile_class="neutral", input_total=90)]
        text = store.render_trend(rows)
        self.assertIn("+50.0% (1)", text)
        self.assertIn("-10.0% (1)", text)


if __name__ == "__main__":
    unittest.main()
