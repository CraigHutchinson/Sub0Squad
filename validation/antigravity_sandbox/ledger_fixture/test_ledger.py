"""Protected deterministic verification suite for Scenario 2 (Order Ledger)."""

from __future__ import annotations

import unittest

import ledger
import ledger_base

SAMPLE_ORDER = [
    {"sku": " motor-24v ", "qty": 2},
    {"sku": "BOLT-M6", "qty": 12},
    {"sku": "bolt-m6", "qty": 8},
    {"sku": "BAD-SKU", "qty": 4},
    {"sku": "SENSOR-IR", "qty": True},
    {"sku": "RAIL-500", "qty": -1},
    {"sku": "SENSOR-IR", "qty": 5},
]


class TestOrderLedger(unittest.TestCase):
    def test_validate_filters_merges_and_sorts(self) -> None:
        valid = ledger.validate_order_lines(SAMPLE_ORDER, ledger_base.CATALOG)
        self.assertEqual(
            valid,
            [
                {"sku": "BOLT-M6", "qty": 20, "weightKg": 5.0},
                {"sku": "MOTOR-24V", "qty": 2, "weightKg": 2.8},
                {"sku": "SENSOR-IR", "qty": 5, "weightKg": 0.75},
            ],
        )

    def test_validate_empty_or_all_invalid(self) -> None:
        self.assertEqual(ledger.validate_order_lines([], ledger_base.CATALOG), [])
        self.assertEqual(
            ledger.validate_order_lines(
                [{"sku": "NONE", "qty": 3}, {"sku": "BOLT-M6", "qty": 2.5}, {"sku": "BOLT-M6", "qty": "3"}],
                ledger_base.CATALOG,
            ),
            [],
        )

    def test_pricing_discounts_tax_and_shipping(self) -> None:
        valid = ledger.validate_order_lines(SAMPLE_ORDER, ledger_base.CATALOG)
        engine = ledger.PricingEngine(ledger_base.CATALOG)
        priced = engine.price_order(valid, " eu ")
        self.assertEqual(priced["zone"], "EU")
        self.assertEqual(priced["priority"], "EXPRESS")
        # BOLT-M6: 20 * 4.50 = 90.00 (-15%) = 76.50
        # MOTOR-24V: 2 * 48.00 = 96.00 (-0%) = 96.00
        # SENSOR-IR: 5 * 19.75 = 98.75 (-5%) = 93.8125 -> 93.81
        self.assertEqual(priced["subtotalGross"], 284.75)
        self.assertEqual(priced["discount"], 18.44)
        self.assertEqual(priced["subtotalNet"], 266.31)
        # subtotalNet >= 250 free-shipping threshold for EU => shipping 0.0
        self.assertEqual(priced["shipping"], 0.0)
        self.assertEqual(priced["tax"], 53.26)
        self.assertEqual(priced["grandTotal"], 319.57)

    def test_pricing_subthreshold_adds_shipping_and_zone_error(self) -> None:
        engine = ledger.PricingEngine(ledger_base.CATALOG)
        valid = ledger.validate_order_lines([{"sku": "BOLT-M6", "qty": 10}], ledger_base.CATALOG)
        priced = engine.price_order(valid, "US")
        # 10 * 4.50 = 45.00 (-10%) = 40.50; weight = 2.5kg; ship = 8.50 + 2.5*1.25 = 11.625 -> 11.62/11.63
        self.assertEqual(priced["subtotalNet"], 40.50)
        self.assertEqual(priced["tax"], 2.84)
        self.assertAlmostEqual(float(priced["shipping"]), engine.estimate_shipping(40.50, 2.5, "US"))
        with self.assertRaises(ValueError):
            engine.price_order(valid, "MARS")

    def test_pricing_empty_order(self) -> None:
        engine = ledger.PricingEngine(ledger_base.CATALOG)
        priced = engine.price_order([], "APAC")
        self.assertEqual(priced["lines"], [])
        self.assertEqual(priced["subtotalNet"], 0.0)
        self.assertEqual(priced["shipping"], 0.0)
        self.assertEqual(priced["grandTotal"], 0.0)

    def test_manifest_empty_and_checksum(self) -> None:
        engine = ledger.PricingEngine(ledger_base.CATALOG)
        self.assertEqual(ledger.build_shipment_manifest(engine.price_order([], "US")), "EMPTY_ORDER")
        out = ledger.process_order(SAMPLE_ORDER, "EU")
        self.assertTrue(ledger_base.verify_manifest_checksum(out))
        lines = out.splitlines()
        self.assertEqual(lines[0], "ZONE=EU PRIORITY=EXPRESS ITEMS=3")
        self.assertEqual(lines[1], "  BOLT-M6 x20 @$4.50 (-15%) = $76.50")
        self.assertEqual(lines[2], "  MOTOR-24V x2 @$48.00 (-0%) = $96.00")
        self.assertEqual(lines[3], "  SENSOR-IR x5 @$19.75 (-5%) = $93.81")
        self.assertEqual(lines[4], "TOTALS: net=$266.31 discount=$18.44 tax=$53.26 ship=$0.00 grand=$319.57")
        self.assertTrue(lines[5].startswith("CHECKSUM="))

    def test_helpers_and_audit_trail_untouched(self) -> None:
        trail = ledger_base.AuditTrail()
        trail.record("validate", "ok")
        self.assertEqual(trail.count(), 1)
        self.assertEqual(ledger_base.normalize_sku(" motor-24v "), "MOTOR-24V")
        self.assertFalse(ledger_base.is_hazmat_sku("BOLT-M6"))
        engine = ledger.PricingEngine(ledger_base.CATALOG)
        self.assertEqual(engine.line_discount_rate(20), 0.15)
        self.assertEqual(engine.line_discount_rate(10), 0.10)
        self.assertEqual(engine.line_discount_rate(5), 0.05)
        self.assertEqual(engine.line_discount_rate(2), 0.0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
