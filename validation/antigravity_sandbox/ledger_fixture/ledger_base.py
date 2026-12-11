"""Shared immutable catalog, pricing tables, and formatting helpers for the Order Ledger."""

from __future__ import annotations

import hashlib
from dataclasses import dataclass


@dataclass(frozen=True)
class SkuItem:
    """Catalog entry describing unit cost and physical weight."""

    sku: str
    title: str
    unit_price: float
    weight_kg: float
    hazmat: bool = False


CATALOG: dict[str, SkuItem] = {
    "BOLT-M6": SkuItem("BOLT-M6", "M6 Stainless Bolt Pack", 4.50, 0.25),
    "MOTOR-24V": SkuItem("MOTOR-24V", "24V Stepper Motor", 48.00, 1.40),
    "SENSOR-IR": SkuItem("SENSOR-IR", "Infrared Proximity Array", 19.75, 0.15),
    "RAIL-500": SkuItem("RAIL-500", "Linear Extrusion 500mm", 32.00, 2.20),
    "CONTROLLER-S2": SkuItem("CONTROLLER-S2", "Motion Controller v2", 85.00, 0.45),
}

TAX_RATES: dict[str, float] = {
    "US": 0.07,
    "EU": 0.20,
    "APAC": 0.10,
}

ZONE_PRIORITY: dict[str, str] = {
    "US": "STANDARD",
    "EU": "EXPRESS",
    "APAC": "AIR",
}

SHIPPING_RATES: dict[str, tuple[float, float, float]] = {
    "US": (150.0, 8.50, 1.25),
    "EU": (250.0, 16.00, 2.10),
    "APAC": (300.0, 22.00, 2.75),
}

BULK_TIERS: tuple[tuple[int, float], ...] = (
    (20, 0.15),
    (10, 0.10),
    (5, 0.05),
)


class AuditTrail:
    """Lightweight in-memory audit event recorder."""

    def __init__(self) -> None:
        self._events: list[tuple[str, str]] = []

    def record(self, stage: str, detail: str) -> None:
        self._events.append((stage, detail))

    def snapshot(self) -> list[tuple[str, str]]:
        return list(self._events)

    def count(self) -> int:
        return len(self._events)


def normalize_sku(raw: str) -> str:
    """Trim whitespace and normalize SKU identifiers to uppercase."""
    return raw.strip().upper()


def zone_priority(zone: str) -> str:
    """Return SLA priority label for a validated shipping zone."""
    z = zone.strip().upper()
    if z not in ZONE_PRIORITY:
        raise ValueError(f"Unsupported zone: {zone}")
    return ZONE_PRIORITY[z]


def format_money(amount: float) -> str:
    """Format a USD monetary amount to two decimal places."""
    return f"${amount:.2f}"


def compute_checksum(body: str) -> str:
    """Compute an 8-hex-character SHA-256 checksum over manifest body lines."""
    return hashlib.sha256(body.encode("utf-8")).hexdigest()[:8]


def summarize_catalog() -> list[str]:
    """Return sorted catalog SKUs for diagnostics."""
    return sorted(CATALOG.keys())


def is_hazmat_sku(sku: str, catalog: dict[str, SkuItem] | None = None) -> bool:
    """Return whether a normalized SKU carries a hazmat flag."""
    cat = catalog if catalog is not None else CATALOG
    item = cat.get(normalize_sku(sku))
    return bool(item and item.hazmat)


def estimate_weight(lines: list[dict[str, object]], catalog: dict[str, SkuItem] | None = None) -> float:
    """Compute aggregate line weight in kilograms."""
    cat = catalog if catalog is not None else CATALOG
    total = 0.0
    for ln in lines:
        sku = normalize_sku(str(ln.get("sku") or ""))
        qty = ln.get("qty")
        if sku in cat and not isinstance(qty, bool) and isinstance(qty, int) and qty > 0:
            total += cat[sku].weight_kg * qty
    return round(total, 3)


def verify_manifest_checksum(manifest: str) -> bool:
    """Validate that a rendered manifest matches its trailing CHECKSUM line."""
    marker = "\nCHECKSUM="
    if marker not in manifest:
        return False
    body, sig = manifest.rsplit(marker, 1)
    return compute_checksum(body) == sig.strip()
