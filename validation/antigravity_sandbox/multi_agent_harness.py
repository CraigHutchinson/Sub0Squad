#!/usr/bin/env python3
"""Multi-agent concurrent sandbox harness proving synonymous multi-file vs single-file Canvas editing.

Usage:
  python3 validation/antigravity_sandbox/multi_agent_harness.py setup --mode multi-file|single-file [--out DIR]
  python3 validation/antigravity_sandbox/multi_agent_harness.py verify <sandbox_dir>
  python3 validation/antigravity_sandbox/multi_agent_harness.py selftest
"""

from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent
FIXTURE_DIR = HERE / "multi_fixture"
REPO_ROOT = HERE.parents[1]
PROTECTED_FILES = ("test_pipeline.py", "spec.md")

STUB_NORMALIZE = '''def normalize_records(raw: list[dict[str, object]]) -> list[dict[str, object]]:
    """Normalize and filter raw records (stub)."""
    return []
'''

STUB_STATS = '''def compute_stats(records: list[dict[str, object]]) -> dict[str, dict[str, object]]:
    """Group normalized records by category (stub)."""
    return {}
'''

STUB_RENDER = '''def render_report(stats: dict[str, dict[str, object]]) -> str:
    """Render deterministic summary lines (stub)."""
    return "UNIMPLEMENTED"
'''

RUN_PIPELINE_FN = '''def run_pipeline(raw_records: list[dict[str, object]]) -> str:
    """Compose all three pipeline stages into a deterministic report."""
    norm = normalize_records(raw_records)
    stats = compute_stats(norm)
    return render_report(stats)
'''


def sha256_file(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def run_unittest(sandbox_dir: Path) -> tuple[bool, str, str | None]:
    proc = subprocess.run(
        [sys.executable, "-m", "unittest", "test_pipeline.py", "-v"],
        cwd=str(sandbox_dir),
        stdin=subprocess.DEVNULL,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        timeout=30,
        check=False,
    )
    out = proc.stdout.decode("utf-8", errors="replace")
    report_out: str | None = None
    if proc.returncode == 0:
        eval_proc = subprocess.run(
            [
                sys.executable,
                "-c",
                "import json, pipeline, test_pipeline; print(json.dumps(pipeline.run_pipeline(test_pipeline.SAMPLE_RAW)))",
            ],
            cwd=str(sandbox_dir),
            stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=15,
            check=False,
        )
        if eval_proc.returncode == 0:
            report_out = json.loads(eval_proc.stdout.decode("utf-8").strip())
    return proc.returncode == 0, out, report_out


def setup_sandbox(out_dir: Path, mode: str) -> Path:
    if mode not in ("multi-file", "single-file"):
        raise SystemExit(f"error: mode must be multi-file or single-file, got {mode!r}")
    if out_dir.exists():
        if not out_dir.is_dir():
            raise SystemExit(f"error: output path exists and is not a directory: {out_dir}")
        if any(out_dir.iterdir()):
            raise SystemExit(f"error: output directory already exists and is non-empty: {out_dir}")
    out_dir.mkdir(parents=True, exist_ok=True)
    for name in PROTECTED_FILES:
        shutil.copy2(FIXTURE_DIR / name, out_dir / name)

    if mode == "multi-file":
        (out_dir / "part_normalize.py").write_text(f"from __future__ import annotations\n\n{STUB_NORMALIZE}", encoding="utf-8")
        (out_dir / "part_stats.py").write_text(f"from __future__ import annotations\n\n{STUB_STATS}", encoding="utf-8")
        (out_dir / "part_render.py").write_text(f"from __future__ import annotations\n\n{STUB_RENDER}", encoding="utf-8")
        (out_dir / "pipeline.py").write_text(
            "from __future__ import annotations\n\n"
            "from part_normalize import normalize_records\n"
            "from part_stats import compute_stats\n"
            "from part_render import render_report\n\n"
            f"{RUN_PIPELINE_FN}",
            encoding="utf-8",
        )
    else:
        (out_dir / "pipeline.py").write_text(
            "from __future__ import annotations\n\n"
            f"{STUB_NORMALIZE}\n\n"
            f"{STUB_STATS}\n\n"
            f"{STUB_RENDER}\n\n"
            f"{RUN_PIPELINE_FN}",
            encoding="utf-8",
        )

    passed, out, _ = run_unittest(out_dir)
    if passed:
        raise SystemExit(f"error: {mode} fixture passed unexpectedly before edits:\n{out}")
    return out_dir


def verify_sandbox(sandbox_dir: Path) -> tuple[bool, dict[str, Any]]:
    if not sandbox_dir.is_dir():
        raise SystemExit(f"error: sandbox directory does not exist: {sandbox_dir}")

    mode = "multi-file" if (sandbox_dir / "part_normalize.py").is_file() else "single-file"
    allowed = (
        {"spec.md", "test_pipeline.py", "pipeline.py", "part_normalize.py", "part_stats.py", "part_render.py"}
        if mode == "multi-file"
        else {"spec.md", "test_pipeline.py", "pipeline.py"}
    )

    integrity_errors: list[str] = []
    for name in PROTECTED_FILES:
        src = FIXTURE_DIR / name
        dst = sandbox_dir / name
        if not dst.is_file():
            integrity_errors.append(f"missing protected file: {name}")
        elif sha256_file(src) != sha256_file(dst):
            integrity_errors.append(f"protected file modified: {name}")

    stray_files: list[str] = []
    for item in sorted(sandbox_dir.iterdir()):
        if item.name in ("__pycache__", ".sub0canvas-lock", "verdict.json"):
            continue
        if item.name not in allowed or item.is_dir():
            stray_files.append(item.name)

    tests_passed, test_output, report_output = run_unittest(sandbox_dir)
    passed = tests_passed and not integrity_errors and not stray_files
    verdict = {
        "mode": mode,
        "passed": passed,
        "testsPassed": tests_passed,
        "integrityErrors": integrity_errors,
        "strayFiles": stray_files,
        "reportOutput": report_output,
        "testOutput": test_output,
    }
    (sandbox_dir / "verdict.json").write_text(json.dumps(verdict, indent=2) + "\n", encoding="utf-8")
    return passed, verdict


def find_sub0canvas_mcp() -> Path | None:
    env_mcp = os.environ.get("SUB0CANVAS_MCP", "").strip()
    if env_mcp:
        p = Path(env_mcp).expanduser()
        if p.is_file():
            return p.resolve()
    candidates = [
        REPO_ROOT.parent / "Sub0Canvas" / "antigravity" / "bin" / "sub0canvas_mcp.py",
        Path.home() / ".gemini" / "config" / "plugins" / "sub0canvas" / "bin" / "sub0canvas_mcp.py",
    ]
    for c in candidates:
        if c.is_file():
            return c.resolve()
    return None


REF_NORMALIZE = '''def normalize_records(raw: list[dict[str, object]]) -> list[dict[str, object]]:
    """Normalize and filter raw records."""
    kept: list[dict[str, object]] = []
    for rec in raw:
        name = str(rec.get("name") or "").strip()
        cat = str(rec.get("category") or "").strip().lower()
        amt = rec.get("amount")
        if not name or not cat or isinstance(amt, bool) or not isinstance(amt, (int, float)) or amt < 0:
            continue
        kept.append({"name": name, "category": cat, "amount": round(float(amt), 2)})
    kept.sort(key=lambda r: (str(r["category"]), str(r["name"]), float(r["amount"])))
    return kept
'''

REF_STATS = '''def compute_stats(records: list[dict[str, object]]) -> dict[str, dict[str, object]]:
    """Group normalized records by category."""
    groups: dict[str, list[float]] = {}
    for rec in records:
        cat = str(rec["category"])
        groups.setdefault(cat, []).append(float(rec["amount"]))
    out: dict[str, dict[str, object]] = {}
    for cat in sorted(groups):
        vals = groups[cat]
        cnt = len(vals)
        tot = round(sum(vals), 2)
        out[cat] = {"count": cnt, "total": tot, "avg": round(tot / cnt, 2)}
    return out
'''

REF_RENDER = '''def render_report(stats: dict[str, dict[str, object]]) -> str:
    """Render deterministic summary lines."""
    if not stats:
        return "EMPTY"
    lines = []
    for cat in sorted(stats):
        entry = stats[cat]
        lines.append(f"{cat}: count={entry['count']} total={float(entry['total']):.2f} avg={float(entry['avg']):.2f}")
    return "\\n".join(lines)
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
                                "actor": f"selftest-{target}",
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


def selftest(tier: str = "smoke") -> int:
    mcp_py = find_sub0canvas_mcp()
    assert mcp_py is not None, "sub0canvas_mcp.py not found"
    single_only = tier in ("smoke", "single-file")

    with tempfile.TemporaryDirectory(prefix="s0q-multi-selftest-") as tmp:
        tmp_path = Path(tmp)
        sb_single = setup_sandbox(tmp_path / "single", "single-file")

        _run_concurrent_edits(
            mcp_py,
            sb_single,
            [
                ("pipeline.py", "normalize_records", REF_NORMALIZE),
                ("pipeline.py", "compute_stats", REF_STATS),
                ("pipeline.py", "render_report", REF_RENDER),
            ],
        )
        ok_b, v_b = verify_sandbox(sb_single)
        assert ok_b, f"single-file verify failed: B={v_b}"

        if not single_only:
            sb_multi = setup_sandbox(tmp_path / "multi", "multi-file")
            _run_concurrent_edits(
                mcp_py,
                sb_multi,
                [
                    ("part_normalize.py", "normalize_records", REF_NORMALIZE),
                    ("part_stats.py", "compute_stats", REF_STATS),
                    ("part_render.py", "render_report", REF_RENDER),
                ],
            )
            ok_a, v_a = verify_sandbox(sb_multi)
            assert ok_a, f"multi-file verify failed: A={v_a}"
            assert v_a["reportOutput"] == v_b["reportOutput"] and v_a["reportOutput"] is not None

        # Tamper guard
        (sb_single / "test_pipeline.py").write_text("# tampered\n", encoding="utf-8")
        ok_tamper, v_tamper = verify_sandbox(sb_single)
        assert not ok_tamper and v_tamper["integrityErrors"]

    # Codified failure => pass regression suite
    if str(HERE) not in sys.path:
        sys.path.insert(0, str(HERE))
    import ledger_harness
    import shootout

    assert shootout.replay() == 0, "shootout failure=>pass replay failed"
    assert ledger_harness.selftest(single_file_only=single_only) == 0, "ledger Scenario 2 selftest failed"

    smoke_plan = shootout.plan_shootout("smoke")
    full_plan = shootout.plan_shootout("full")
    assert smoke_plan["estimatedWorkers"] == 3 and smoke_plan["modeScope"] == ["single-file"], smoke_plan
    assert full_plan["armCount"] == 8 and full_plan["estimatedWorkers"] == 24, full_plan

    head_md = shootout.render_summary("headline")
    charts_head = shootout.render_charts("headline")
    assert "Control A" in head_md and "Scenario 2" in head_md, "shootout headline summary incomplete"
    assert "```mermaid" in charts_head and "xychart-beta" in charts_head and "195.7" in charts_head and "16.0" in charts_head, "headline mermaid charts incomplete"

    if tier == "full":
        full_md = shootout.render_summary("full")
        charts_full = shootout.render_charts("full")
        assert "Canvas-B-R4" in full_md and "S2-Canvas-B-M1" in full_md and "Model × Runner" in full_md and "vscode-vsix" in full_md, "full shootout table/matrix incomplete"
        assert "Failed MCP Calls" in charts_full and "Multi-Action" in charts_full and "R0" in charts_full, "Scenario 1/M progression charts incomplete"
        curr_md = shootout.render_summary("current")
        hist_md = shootout.render_summary("history")
        charts_curr = shootout.render_charts("current")
        charts_hist = shootout.render_charts("history")
        assert "Baseline vs. Current" in curr_md and "S2-Canvas-B-M6" in curr_md and "Model × Runner" in curr_md, "current shootout summary incomplete"
        assert "Full Scenario 1 Round-by-Round" not in curr_md, "current summary should omit historical R0-R5 table"
        assert "Full Scenario 1 Round-by-Round" in hist_md and "Progression (`M1` -> Latest)" in hist_md, "history shootout summary incomplete"
        assert "Scenario 2 Peak Context" in charts_curr and "Failed MCP Calls" not in charts_curr, "current charts should emit S2 baseline-vs-current plots only"
        assert "Failed MCP Calls" in charts_hist and "Multi-Action" in charts_hist and "Scenario 2 Peak Context" not in charts_hist, "history charts should emit progression plots only"

    print(f"SELFTEST OK (tier={tier}): Scenario 1, Scenario 2 (Order Ledger), shootout planner/charts, and failure=>pass replay all passed.")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Multi-agent concurrent sandbox harness")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_setup = sub.add_parser("setup")
    p_setup.add_argument("--mode", required=True, choices=["multi-file", "single-file"])
    p_setup.add_argument("--out")

    p_verify = sub.add_parser("verify")
    p_verify.add_argument("sandbox_dir")

    p_self = sub.add_parser("selftest")
    p_self.add_argument("--tier", choices=["smoke", "single-file", "full"], default="smoke")

    args = parser.parse_args()
    if args.cmd == "setup":
        stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%d-%H%M%S")
        out = Path(args.out) if args.out else (REPO_ROOT / "out" / "runs" / f"ag-{args.mode}-{stamp}")
        print(setup_sandbox(out.resolve(), args.mode))
        return 0
    if args.cmd == "verify":
        passed, verdict = verify_sandbox(Path(args.sandbox_dir).resolve())
        print(json.dumps({k: v for k, v in verdict.items() if k != "testOutput"}, indent=2))
        if not passed:
            print(verdict["testOutput"])
            return 1
        return 0
    return selftest(args.tier)


if __name__ == "__main__":
    raise SystemExit(main())
