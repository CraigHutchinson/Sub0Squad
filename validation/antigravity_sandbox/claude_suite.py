#!/usr/bin/env python3
"""Run the Claude Code shootout matrix and record every finished pair in the results store.

Pairs run one after another so wall-clock numbers are not perturbed by a neighbour. A pair whose output directory
already exists is skipped, so an interrupted suite resumes where it stopped. Hosted-model runs: start only on an
explicit owner request for the run.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROFILES = ("neutral", "targeted-text")
# (scenario, layout, extra runner args, short label); one entry per fixture configuration.
MATRIX = (
    ("order-ledger", "multi-file", [], "order-ledger-multi-file"),
    ("report-pipeline", "multi-file", [], "report-pipeline-multi-file"),
    ("helper-composition", "spread", ["--scale", "1"], "helper-composition-spread-s1"),
    ("helper-composition", "spread", ["--scale", "4"], "helper-composition-spread-s4"),
    ("helper-composition", "spread", ["--scale", "16"], "helper-composition-spread-s16"),
    ("helper-composition", "shared", ["--scale", "4"], "helper-composition-shared-s4"),
)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out-root", type=Path, required=True, help="Directory holding the raw run directories (outside the repository)")
    parser.add_argument("--canvas-version", required=True)
    parser.add_argument("--canvas-root", type=Path, required=True, help="Sub0Canvas checkout with antigravity/bin/sub0canvas_mcp.py and a built executable")
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--runtime-dir", type=Path, default=None)
    parser.add_argument("--model", default="claude-haiku-5-5")
    parser.add_argument("--model-label", default="haiku55")
    parser.add_argument("--pairs", type=int, default=3, help="Pairs per scenario configuration and profile")
    parser.add_argument("--only", default="", help="Substring filter on the configuration label")
    parser.add_argument("--series", default="")
    args = parser.parse_args()
    failures = 0
    for n in range(1, args.pairs + 1):
        for scenario, layout, extra, label in MATRIX:
            if args.only not in label:
                continue
            for profile in PROFILES:
                name = f"{args.model_label}-{label}-{profile}-{n}"
                out = args.out_root / name
                if out.exists():
                    print(f"skip {name} (exists)", flush=True)
                    continue
                cmd = [sys.executable, str(HERE / "claude_shootout.py"), "run", "--scenario", scenario, "--layout", layout, *extra, "--out", str(out),
                       "--model", args.model, "--mcp-script", str(args.canvas_root / "antigravity" / "bin" / "sub0canvas_mcp.py"), "--canvas-exe", str(args.exe),
                       "--canvas-profile", profile]
                if args.runtime_dir:
                    cmd += ["--runtime-dir", str(args.runtime_dir)]
                print(f"run {name}", flush=True)
                subprocess.run(cmd, stdin=subprocess.DEVNULL, stdout=(args.out_root / f"{name}.log").open("w"), stderr=subprocess.STDOUT, check=False)
                if not (out / "canvas" / "result.json").exists():
                    print(f"  no result for {name}; see {name}.log", flush=True)
                    failures += 1
                    continue
                record = [sys.executable, str(HERE / "shootout_store.py"), "add", str(out), "--from", "claude-code", "--canvas-version", args.canvas_version]
                if args.series:
                    record += ["--series", args.series]
                done = subprocess.run(record, capture_output=True, text=True, check=False)
                print("  " + (done.stdout.strip() or done.stderr.strip()), flush=True)
                failures += done.returncode != 0
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
