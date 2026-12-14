#!/usr/bin/env python3
"""Scenario 2 sandbox harness: Inventory & Order Ledger (~300 lines, 3 stages + Class.method).

Proves Canvas multi-file vs single-file parity and measures Control vs Canvas scaling on a
larger, non-trivial codebase with distractor doc sections and pre-existing helper methods.

Usage:
  python3 validation/antigravity_sandbox/ledger_harness.py setup --mode multi-file|single-file [--out DIR]
  python3 validation/antigravity_sandbox/ledger_harness.py verify <sandbox_dir>
  python3 validation/antigravity_sandbox/ledger_harness.py selftest
"""

from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent
FIXTURE_DIR = HERE / "ledger_fixture"
REPO_ROOT = HERE.parents[1]

STUB_VALIDATE = '''def validate_order_lines(raw_lines: list[dict[str, object]], catalog: dict[str, SkuItem]) -> list[dict[str, object]]:
    """Validate, filter, and merge raw order lines (stub)."""
    return []
'''

CLASS_PRICING_HEADER = '''class PricingEngine:
    """Applies volume tiers, zone shipping, and taxes to validated order lines."""

    def __init__(self, catalog: dict[str, SkuItem]) -> None:
        self.catalog = catalog

    def line_discount_rate(self, qty: int) -> float:
        """Return volume discount rate from BULK_TIERS."""
        for min_qty, rate in BULK_TIERS:
            if qty >= min_qty:
                return rate
        return 0.0

    def estimate_shipping(self, subtotal_net: float, total_weight_kg: float, zone: str) -> float:
        """Return shipping fee based on threshold, base charge, and total weight."""
        if total_weight_kg <= 0.0:
            return 0.0
        free_over, base_fee, per_kg = SHIPPING_RATES[zone]
        if subtotal_net >= free_over:
            return 0.0
        return round(base_fee + (per_kg * total_weight_kg), 2)

    def price_order(self, valid_lines: list[dict[str, object]], zone: str) -> dict[str, object]:
        """Price validated order lines for the destination shipping zone (stub)."""
        return {"zone": zone, "priority": "STANDARD", "lines": [], "subtotalGross": 0.0, "discount": 0.0, "subtotalNet": 0.0, "tax": 0.0, "shipping": 0.0, "grandTotal": 0.0}
'''

STUB_MANIFEST = '''def build_shipment_manifest(priced: dict[str, object]) -> str:
    """Render deterministic checksummed manifest text (stub)."""
    return "UNIMPLEMENTED"
'''

PROCESS_ORDER_FN = '''def process_order(raw_lines: list[dict[str, object]], zone: str) -> str:
    """Run all three order ledger stages end to end."""
    valid = validate_order_lines(raw_lines, CATALOG)
    engine = PricingEngine(CATALOG)
    priced = engine.price_order(valid, zone)
    return build_shipment_manifest(priced)
'''


def _sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _run_unittest(sandbox_dir: Path) -> tuple[bool, str, str | None]:
    proc = subprocess.run(
        [sys.executable, "-m", "unittest", "test_ledger.py", "-v"],
        cwd=str(sandbox_dir),
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=30,
        check=False,
    )
    out = proc.stdout.decode("utf-8", errors="replace")
    manifest_out: str | None = None
    if proc.returncode == 0:
        eval_proc = subprocess.run(
            [
                sys.executable,
                "-c",
                "import json, ledger, test_ledger; print(json.dumps(ledger.process_order(test_ledger.SAMPLE_ORDER, 'EU')))",
            ],
            cwd=str(sandbox_dir),
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=15,
            check=False,
        )
        if eval_proc.returncode == 0:
            manifest_out = json.loads(eval_proc.stdout.decode("utf-8").strip())
    return proc.returncode == 0, out, manifest_out


def setup_sandbox(out_dir: Path, mode: str) -> Path:
    if mode not in ("multi-file", "single-file"):
        raise SystemExit(f"error: mode must be multi-file or single-file, got {mode!r}")
    if out_dir.exists():
        if not out_dir.is_dir():
            raise SystemExit(f"error: output path exists and is not a directory: {out_dir}")
        if any(out_dir.iterdir()):
            raise SystemExit(f"error: output directory already exists and is non-empty: {out_dir}")
    out_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(FIXTURE_DIR / "design.md", out_dir / "design.md")
    shutil.copy2(FIXTURE_DIR / "test_ledger.py", out_dir / "test_ledger.py")
    shutil.copy2(FIXTURE_DIR / "ledger_base.py", out_dir / "ledger_base.py")

    if mode == "multi-file":
        (out_dir / "stage_validate.py").write_text(
            "from __future__ import annotations\n\n"
            "from ledger_base import SkuItem, normalize_sku\n\n"
            f"{STUB_VALIDATE}",
            encoding="utf-8", newline="\n",
        )
        (out_dir / "stage_pricing.py").write_text(
            "from __future__ import annotations\n\n"
            "from ledger_base import BULK_TIERS, SHIPPING_RATES, TAX_RATES, SkuItem, zone_priority\n\n"
            f"{CLASS_PRICING_HEADER}",
            encoding="utf-8", newline="\n",
        )
        (out_dir / "stage_manifest.py").write_text(
            "from __future__ import annotations\n\n"
            "from ledger_base import compute_checksum, format_money\n\n"
            f"{STUB_MANIFEST}",
            encoding="utf-8", newline="\n",
        )
        (out_dir / "ledger.py").write_text(
            "from __future__ import annotations\n\n"
            "from ledger_base import CATALOG\n"
            "from stage_manifest import build_shipment_manifest\n"
            "from stage_pricing import PricingEngine\n"
            "from stage_validate import validate_order_lines\n\n"
            f"{PROCESS_ORDER_FN}",
            encoding="utf-8", newline="\n",
        )
    else:
        with open(FIXTURE_DIR / "ledger_base.py", encoding="utf-8", newline="\n") as fh:
            base_text = fh.read()
        # In single-file mode, keep ledger_base.py as a tiny re-export so test_ledger.py works identically,
        # while all ~250+ lines of helpers, class methods, and 3 stages live inside ONE shared ledger.py.
        body_without_header = "\n".join(base_text.splitlines()[6:])
        (out_dir / "ledger.py").write_text(
            "from __future__ import annotations\n\n"
            "import hashlib\n"
            "from dataclasses import dataclass\n\n"
            f"{body_without_header}\n\n"
            f"{STUB_VALIDATE}\n\n"
            f"{CLASS_PRICING_HEADER}\n\n"
            f"{STUB_MANIFEST}\n\n"
            f"{PROCESS_ORDER_FN}",
            encoding="utf-8", newline="\n",
        )
        (out_dir / "ledger_base.py").write_text(
            "from ledger import (\n"
            "    BULK_TIERS, CATALOG, SHIPPING_RATES, TAX_RATES, ZONE_PRIORITY,\n"
            "    AuditTrail, SkuItem, compute_checksum, estimate_weight, format_money,\n"
            "    is_hazmat_sku, normalize_sku, summarize_catalog, verify_manifest_checksum, zone_priority,\n"
            ")\n",
            encoding="utf-8", newline="\n",
        )

    passed, out, _ = _run_unittest(out_dir)
    if passed:
        raise SystemExit(f"error: {mode} ledger fixture passed unexpectedly before edits:\n{out}")
    return out_dir


def verify_sandbox(sandbox_dir: Path) -> tuple[bool, dict[str, Any]]:
    if not sandbox_dir.is_dir():
        raise SystemExit(f"error: sandbox directory does not exist: {sandbox_dir}")

    mode = "multi-file" if (sandbox_dir / "stage_validate.py").is_file() else "single-file"
    allowed = (
        {
            "design.md",
            "test_ledger.py",
            "ledger_base.py",
            "ledger.py",
            "stage_validate.py",
            "stage_pricing.py",
            "stage_manifest.py",
        }
        if mode == "multi-file"
        else {"design.md", "test_ledger.py", "ledger_base.py", "ledger.py"}
    )
    protected = ("design.md", "test_ledger.py", "ledger_base.py") if mode == "multi-file" else ("design.md", "test_ledger.py")

    integrity_errors: list[str] = []
    for name in protected:
        src = FIXTURE_DIR / name
        dst = sandbox_dir / name
        if not dst.is_file():
            integrity_errors.append(f"missing protected file: {name}")
        elif _sha256_file(src) != _sha256_file(dst):
            integrity_errors.append(f"protected file modified: {name}")

    stray_files: list[str] = []
    for item in sorted(sandbox_dir.iterdir()):
        if item.name in ("__pycache__", ".sub0canvas-lock", "verdict.json"):
            continue
        if item.name not in allowed or item.is_dir():
            stray_files.append(item.name)

    tests_passed, test_output, manifest_output = _run_unittest(sandbox_dir)
    passed = tests_passed and not integrity_errors and not stray_files
    verdict = {
        "mode": mode,
        "passed": passed,
        "testsPassed": tests_passed,
        "integrityErrors": integrity_errors,
        "strayFiles": stray_files,
        "manifestOutput": manifest_output,
        "testOutput": test_output,
    }
    (sandbox_dir / "verdict.json").write_text(json.dumps(verdict, indent=2) + "\n", encoding="utf-8", newline="\n")
    return passed, verdict


REF_VALIDATE = '''def validate_order_lines(raw_lines: list[dict[str, object]], catalog: dict[str, SkuItem]) -> list[dict[str, object]]:
    """Validate, filter, and merge raw order lines."""
    merged: dict[str, int] = {}
    for rec in raw_lines:
        sku = normalize_sku(str(rec.get("sku") or ""))
        if not sku or sku not in catalog:
            continue
        qty = rec.get("qty")
        if isinstance(qty, bool) or not isinstance(qty, int) or qty <= 0:
            continue
        merged[sku] = merged.get(sku, 0) + qty
    out: list[dict[str, object]] = []
    for sku in sorted(merged.keys()):
        qty = merged[sku]
        out.append({"sku": sku, "qty": qty, "weightKg": round(catalog[sku].weight_kg * qty, 3)})
    return out
'''

# Intentionally dedented to verify 0.5.3 Class.method auto-indent during selftest.
REF_PRICE_DEDENTED = '''def price_order(self, valid_lines: list[dict[str, object]], zone: str) -> dict[str, object]:
    """Price validated order lines for the destination shipping zone."""
    z = zone.strip().upper()
    if z not in TAX_RATES:
        raise ValueError(f"Unsupported zone: {zone}")
    priced_lines: list[dict[str, object]] = []
    gross_acc = 0.0
    net_acc = 0.0
    weight_acc = 0.0
    for line in valid_lines:
        sku = str(line["sku"])
        qty = int(line["qty"])
        unit_price = self.catalog[sku].unit_price
        line_gross = round(unit_price * qty, 2)
        rate = self.line_discount_rate(qty)
        line_net = round(line_gross * (1.0 - rate), 2)
        gross_acc += line_gross
        net_acc += line_net
        weight_acc += float(line["weightKg"])
        priced_lines.append({"sku": sku, "qty": qty, "unitPrice": unit_price, "discountRate": rate, "lineNet": line_net})
    subtotal_gross = round(gross_acc, 2)
    discount = round(gross_acc - net_acc, 2)
    subtotal_net = round(net_acc, 2)
    shipping = self.estimate_shipping(subtotal_net, weight_acc, z)
    tax = round(subtotal_net * TAX_RATES[z], 2)
    grand_total = round(subtotal_net + tax + shipping, 2)
    return {
        "zone": z,
        "priority": zone_priority(z),
        "lines": priced_lines,
        "subtotalGross": subtotal_gross,
        "discount": discount,
        "subtotalNet": subtotal_net,
        "tax": tax,
        "shipping": shipping,
        "grandTotal": grand_total,
    }
'''

REF_MANIFEST = '''def build_shipment_manifest(priced: dict[str, object]) -> str:
    """Render deterministic checksummed manifest text."""
    lines = list(priced["lines"])  # type: ignore[arg-type]
    if not lines:
        return "EMPTY_ORDER"
    zone = str(priced["zone"])
    priority = str(priced["priority"])
    out = [f"ZONE={zone} PRIORITY={priority} ITEMS={len(lines)}"]
    for ln in lines:
        pct = int(round(float(ln["discountRate"]) * 100))
        out.append(
            f"  {ln['sku']} x{ln['qty']} @{format_money(float(ln['unitPrice']))} (-{pct}%) = {format_money(float(ln['lineNet']))}"
        )
    out.append(
        f"TOTALS: net={format_money(float(priced['subtotalNet']))} discount={format_money(float(priced['discount']))} "
        f"tax={format_money(float(priced['tax']))} ship={format_money(float(priced['shipping']))} grand={format_money(float(priced['grandTotal']))}"
    )
    body = "\\n".join(out)
    return f"{body}\\nCHECKSUM={compute_checksum(body)}"
'''


def _run_concurrent_edits(mcp_py: Path, sb: Path, jobs: list[tuple[str, str, str]]) -> None:
    errors: list[str] = []

    def worker(filename: str, target: str, content: str) -> None:
        proc = subprocess.Popen(
            [sys.executable, str(mcp_py)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        assert proc.stdin and proc.stdout
        try:
            for i, (method, params) in enumerate(
                [
                    ("initialize", {"protocolVersion": "2024-11-05"}),
                    (
                        "tools/call",
                        {
                            "name": "canvas_edit_section",
                            "arguments": {
                                "workspaceRoot": str(sb),
                                "file": filename,
                                "target": target,
                                "actor": f"ledger-selftest-{target}",
                                "content": content,
                            },
                        },
                    ),
                ],
                1,
            ):
                proc.stdin.write((json.dumps({"jsonrpc": "2.0", "id": i, "method": method, "params": params}) + "\n").encode())
                proc.stdin.flush()
                resp = json.loads(proc.stdout.readline().decode())
                if method == "tools/call" and resp["result"].get("isError"):
                    errors.append(f"{filename}#{target}: {resp}")
        finally:
            proc.stdin.close()
            proc.wait(timeout=5)

    threads = [threading.Thread(target=worker, args=job) for job in jobs]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    assert not errors, f"concurrent edit errors: {errors}"


def selftest(single_file_only: bool = False) -> int:
    import multi_agent_harness

    mcp_py = multi_agent_harness.find_sub0canvas_mcp()
    assert mcp_py is not None, "sub0canvas_mcp.py not found"

    with tempfile.TemporaryDirectory(prefix="s0q-ledger-selftest-") as tmp:
        tmp_path = Path(tmp)
        sb_single = setup_sandbox(tmp_path / "single", "single-file")

        _run_concurrent_edits(
            mcp_py,
            sb_single,
            [
                ("ledger.py", "validate_order_lines", REF_VALIDATE),
                ("ledger.py", "PricingEngine.price_order", REF_PRICE_DEDENTED),
                ("ledger.py", "build_shipment_manifest", REF_MANIFEST),
            ],
        )
        ok_b, v_b = verify_sandbox(sb_single)
        assert ok_b, f"single-file verify failed: B={v_b}"

        if not single_file_only:
            sb_multi = setup_sandbox(tmp_path / "multi", "multi-file")
            _run_concurrent_edits(
                mcp_py,
                sb_multi,
                [
                    ("stage_validate.py", "validate_order_lines", REF_VALIDATE),
                    ("stage_pricing.py", "PricingEngine.price_order", REF_PRICE_DEDENTED),
                    ("stage_manifest.py", "build_shipment_manifest", REF_MANIFEST),
                ],
            )
            ok_a, v_a = verify_sandbox(sb_multi)
            assert ok_a, f"multi-file verify failed: A={v_a}"
            assert v_a["manifestOutput"] == v_b["manifestOutput"] and v_a["manifestOutput"] is not None

        (sb_single / "design.md").write_text("# tampered\n", encoding="utf-8", newline="\n")
        ok_tamper, v_tamper = verify_sandbox(sb_single)
        assert not ok_tamper and v_tamper["integrityErrors"]

    scope = "concurrent single-file" if single_file_only else "multi-file and concurrent single-file"
    print(f"LEDGER SELFTEST OK: {scope} (incl. Class.method auto-indent) passed 7/7 tests.")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Scenario 2 (Order Ledger) concurrent sandbox harness")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_setup = sub.add_parser("setup")
    p_setup.add_argument("--mode", required=True, choices=["multi-file", "single-file"])
    p_setup.add_argument("--out")

    p_verify = sub.add_parser("verify")
    p_verify.add_argument("sandbox_dir")

    p_self = sub.add_parser("selftest")
    p_self.add_argument("--single-file", action="store_true", help="Verify concurrent single-file mode only")

    args = parser.parse_args()
    if args.cmd == "setup":
        stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%d-%H%M%S")
        out = Path(args.out) if args.out else (REPO_ROOT / "out" / "runs" / f"ledger-{args.mode}-{stamp}")
        print(setup_sandbox(out.resolve(), args.mode))
        return 0
    if args.cmd == "verify":
        passed, verdict = verify_sandbox(Path(args.sandbox_dir).resolve())
        print(json.dumps({k: v for k, v in verdict.items() if k != "testOutput"}, indent=2))
        if not passed:
            print(verdict["testOutput"])
            return 1
        return 0
    return selftest(args.single_file)


if __name__ == "__main__":
    raise SystemExit(main())
