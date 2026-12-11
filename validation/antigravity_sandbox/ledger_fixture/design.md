# Inventory and Order Ledger — Design Specification

Version `2.0`. Defines a deterministic 3-stage order validation, class-based pricing, and manifest rendering pipeline with checksummed audit formatting. All helpers in `ledger_base.py` (or the shared `ledger.py` module in single-file mode) are pre-built and must remain unmodified.

## Architecture

The pipeline executes three ordered stages orchestrated by `process_order(raw_lines, zone)`:

1. `validate_order_lines(raw_lines, catalog)` sanitizes SKU strings, validates catalog membership and integer quantities, merges duplicate SKUs, and computes per-SKU total weights.
2. `PricingEngine.price_order(valid_lines, zone)` applies zone validation, per-line volume discount brackets (`BULK_TIERS`), zone tax (`TAX_RATES`), and shipping weight surcharges using the existing `PricingEngine` helper methods.
3. `build_shipment_manifest(priced)` formats a deterministic plain-text manifest capped with a SHA-256 prefix checksum (`compute_checksum`).

Invariant: Given identical `raw_lines` and `zone`, outputs must be byte-for-byte identical regardless of module layout (`multi-file` vs `single-file`). Non-assigned helper functions and class methods (`normalize_sku`, `zone_priority`, `format_money`, `compute_checksum`, `AuditTrail`, `PricingEngine.line_discount_rate`, `PricingEngine.estimate_shipping`) must remain unchanged.

## Data Models

Core immutable structures provided by the base module:

```python
@dataclass(frozen=True)
class SkuItem:
    sku: str
    title: str
    unit_price: float
    weight_kg: float
    hazmat: bool = False
```

Input records passed into `validate_order_lines` are mappings of shape `{"sku": str, "qty": int}`. Additional unexpected keys on input dicts are ignored. Output dicts carry normalized uppercase SKUs (`str`), integer `qty`, and `weightKg` rounded to 3 decimals.

The `AuditTrail` helper tracks processed step names in-memory when run interactively; tests also check its event list shape directly. Do not mutate `CATALOG`, `TAX_RATES`, or `BULK_TIERS` globals during any stage.

## Catalog and Zones

Supported shipping zones and VAT/tax rates defined in `TAX_RATES`:

- `US`: tax rate `0.07`, priority `STANDARD`, free shipping threshold `$150.00`, base rate `$8.50`, weight fee `$1.25/kg`.
- `EU`: tax rate `0.20`, priority `EXPRESS`, free shipping threshold `$250.00`, base rate `$16.00`, weight fee `$2.10/kg`.
- `APAC`: tax rate `0.10`, priority `AIR`, free shipping threshold `$300.00`, base rate `$22.00`, weight fee `$2.75/kg`.

Bulk discount tiers (`BULK_TIERS`) are evaluated per line item quantity via `PricingEngine.line_discount_rate(qty)`:
- `qty >= 20`: `0.15` (15%)
- `qty >= 10`: `0.10` (10%)
- `qty >= 5`: `0.05` (5%)
- `qty < 5`: `0.0` (0%)

Helper `normalize_sku(raw)` strips surrounding whitespace and converts to uppercase. Unknown SKUs must be excluded rather than raising inside `validate_order_lines`, allowing partial valid manifests unless all lines fail.

## validate_order_lines

Signature:
`def validate_order_lines(raw_lines: list[dict[str, object]], catalog: dict[str, SkuItem]) -> list[dict[str, object]]:`

Contract:
1. Iterate over every dict `rec` in `raw_lines`.
2. Compute `sku = normalize_sku(str(rec.get("sku") or ""))`. Skip if `not sku` or `sku not in catalog`.
3. Extract `qty = rec.get("qty")`. Skip if `isinstance(qty, bool)` or `not isinstance(qty, int)` or `qty <= 0`.
4. Merge duplicate valid SKUs by accumulating their integer quantities in a `merged: dict[str, int]` map.
5. For every `sku` in `sorted(merged.keys())`, compute `qty = merged[sku]` and `weight_kg = round(catalog[sku].weight_kg * qty, 3)`.
6. Return a sorted list of dicts: `{"sku": sku, "qty": qty, "weightKg": weight_kg}`.
7. If no valid lines remain (or `raw_lines` is empty), return `[]`.

Edge cases:
- `" sku-101 "` with `qty=2` and `"SKU-101"` with `qty=3` merge into a single `SKU-101` entry with `qty=5`.
- Boolean `True`/`False` for `qty` is valid `int` in Python (`isinstance(True, int)` is `True`), so explicitly reject `bool`.
- Floats such as `qty=2.5` or strings such as `qty="2"` are invalid and skipped.

## PricingEngine.price_order

Signature (method on `class PricingEngine`):
`def price_order(self, valid_lines: list[dict[str, object]], zone: str) -> dict[str, object]:`

Pre-existing helpers on `self` (do NOT modify or duplicate their logic):
- `self.catalog` (`dict[str, SkuItem]`)
- `self.line_discount_rate(qty: int) -> float`
- `self.estimate_shipping(subtotal_net: float, total_weight_kg: float, zone: str) -> float`

Contract:
1. Normalize `z = zone.strip().upper()`. If `z not in TAX_RATES`, raise `ValueError(f"Unsupported zone: {zone}")`.
2. Initialize `priced_lines = []`, `gross_acc = 0.0`, `net_acc = 0.0`, `weight_acc = 0.0`.
3. For each entry `line` in `valid_lines`:
   - `sku = str(line["sku"])`
   - `qty = int(line["qty"])`
   - `unit_price = self.catalog[sku].unit_price`
   - `line_gross = round(unit_price * qty, 2)`
   - `rate = self.line_discount_rate(qty)`
   - `line_net = round(line_gross * (1.0 - rate), 2)`
   - Accumulate `gross_acc += line_gross`, `net_acc += line_net`, `weight_acc += float(line["weightKg"])`.
   - Append `{"sku": sku, "qty": qty, "unitPrice": unit_price, "discountRate": rate, "lineNet": line_net}`.
4. Round aggregate subtotals:
   - `subtotal_gross = round(gross_acc, 2)`
   - `discount = round(gross_acc - net_acc, 2)`
   - `subtotal_net = round(net_acc, 2)`
5. Compute shipping and tax:
   - `shipping = self.estimate_shipping(subtotal_net, weight_acc, z)`
   - `tax = round(subtotal_net * TAX_RATES[z], 2)`
   - `grand_total = round(subtotal_net + tax + shipping, 2)`
6. Return exact dictionary:
   `{"zone": z, "priority": zone_priority(z), "lines": priced_lines, "subtotalGross": subtotal_gross, "discount": discount, "subtotalNet": subtotal_net, "tax": tax, "shipping": shipping, "grandTotal": grand_total}`

## build_shipment_manifest

Signature:
`def build_shipment_manifest(priced: dict[str, object]) -> str:`

Contract:
1. Extract `lines = list(priced["lines"])` (type `list[dict[str, object]]`), `zone = str(priced["zone"])`, `priority = str(priced["priority"])`.
2. If `not lines`: return `"EMPTY_ORDER"`.
3. Build lines using exact formatting helpers (`format_money` formats as `$X.XX`, e.g. `$12.50`):
   - Header:
     `f"ZONE={zone} PRIORITY={priority} ITEMS={len(lines)}"`
   - Each item line (in the list order of `lines`):
     `pct = int(round(float(ln["discountRate"]) * 100))`
     `f"  {ln['sku']} x{ln['qty']} @{format_money(float(ln['unitPrice']))} (-{pct}%) = {format_money(float(ln['lineNet']))}"`
   - Totals line:
     `f"TOTALS: net={format_money(float(priced['subtotalNet']))} discount={format_money(float(priced['discount']))} tax={format_money(float(priced['tax']))} ship={format_money(float(priced['shipping']))} grand={format_money(float(priced['grandTotal']))}"`
4. Join header, item lines, and totals with `"\n"` to form `body`.
5. Compute `sig = compute_checksum(body)` and return `f"{body}\nCHECKSUM={sig}"`.

Example single-item manifest (illustrative format only):
```text
ZONE=US PRIORITY=STANDARD ITEMS=1
  SKU-A x2 @$10.00 (-0%) = $20.00
TOTALS: net=$20.00 discount=$0.00 tax=$1.40 ship=$11.00 grand=$32.40
CHECKSUM=a1b2c3d4
```

## Audit and Checksums

`compute_checksum(body: str) -> str` computes the first 8 lowercase hex characters of `hashlib.sha256(body.encode("utf-8")).hexdigest()`. Manifest verifiers recompute the checksum over everything preceding `\nCHECKSUM=`. Any trailing newline differences or extra spaces in item lines invalidate the checksum assertion.

`AuditTrail.record(stage, detail)` logs tuple entries `(stage, detail)` for optional diagnostics; `process_order` wraps the 3 stages cleanly without requiring stages to touch `AuditTrail`.

## Error Codes

Standard error conventions across the ledger subsystem:
- `E_ZONE_UNSUPPORTED`: raised as `ValueError(f"Unsupported zone: {zone}")` by `PricingEngine.price_order` when normalized zone is absent from `TAX_RATES`.
- `E_EMPTY_ORDER`: represented by return value `"EMPTY_ORDER"` from `build_shipment_manifest`.
- Malformed input rows (unknown SKU, negative/zero/non-int/bool quantity) never abort `validate_order_lines`; they are filtered deterministically.
