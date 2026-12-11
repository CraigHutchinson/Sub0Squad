"""Deterministic 9-test verification suite shared identically by multi-file and single-file layouts."""

from __future__ import annotations

import unittest

import pipeline

SAMPLE_RAW = [
    {"name": "  Widget A ", "category": "Hardware", "amount": 10.5},
    {"name": "Bolt", "category": " hardware ", "amount": 2.0},
    {"name": "Broken", "category": "Hardware", "amount": -5.0},
    {"name": "  ", "category": "Software", "amount": 12.0},
    {"name": "IDE", "category": "SOFTWARE", "amount": 99.994},
    {"name": "NoAmount", "category": "Software", "amount": None},
    {"name": "Flag", "category": "Software", "amount": True},
    {"name": "Cable", "category": "Hardware", "amount": 0},
]


class TestPipeline(unittest.TestCase):
    def test_normalize_filters_and_sorts(self) -> None:
        got = pipeline.normalize_records(SAMPLE_RAW)
        self.assertEqual(
            got,
            [
                {"name": "Bolt", "category": "hardware", "amount": 2.0},
                {"name": "Cable", "category": "hardware", "amount": 0.0},
                {"name": "Widget A", "category": "hardware", "amount": 10.5},
                {"name": "IDE", "category": "software", "amount": 99.99},
            ],
        )

    def test_normalize_empty(self) -> None:
        self.assertEqual(pipeline.normalize_records([]), [])

    def test_compute_stats_groups_and_rounds(self) -> None:
        norm = [
            {"name": "A", "category": "beta", "amount": 1.0},
            {"name": "B", "category": "alpha", "amount": 1.0},
            {"name": "C", "category": "alpha", "amount": 2.0},
            {"name": "D", "category": "alpha", "amount": 0.0},
        ]
        got = pipeline.compute_stats(norm)
        self.assertEqual(list(got.keys()), ["alpha", "beta"])
        self.assertEqual(got["alpha"], {"count": 3, "total": 3.0, "avg": 1.0})
        self.assertEqual(got["beta"], {"count": 1, "total": 1.0, "avg": 1.0})

    def test_compute_stats_empty(self) -> None:
        self.assertEqual(pipeline.compute_stats([]), {})

    def test_render_report_formatting(self) -> None:
        stats = {
            "zeta": {"count": 1, "total": 5.0, "avg": 5.0},
            "alpha": {"count": 2, "total": 3.5, "avg": 1.75},
        }
        self.assertEqual(
            pipeline.render_report(stats),
            "alpha: count=2 total=3.50 avg=1.75\nzeta: count=1 total=5.00 avg=5.00",
        )

    def test_render_report_empty(self) -> None:
        self.assertEqual(pipeline.render_report({}), "EMPTY")

    def test_end_to_end_pipeline_sample(self) -> None:
        self.assertEqual(
            pipeline.run_pipeline(SAMPLE_RAW),
            "hardware: count=3 total=12.50 avg=4.17\nsoftware: count=1 total=99.99 avg=99.99",
        )

    def test_end_to_end_pipeline_all_filtered(self) -> None:
        self.assertEqual(
            pipeline.run_pipeline([{"name": "x", "category": "y", "amount": -1}]),
            "EMPTY",
        )

    def test_end_to_end_pipeline_empty(self) -> None:
        self.assertEqual(pipeline.run_pipeline([]), "EMPTY")


if __name__ == "__main__":
    unittest.main(verbosity=2)
