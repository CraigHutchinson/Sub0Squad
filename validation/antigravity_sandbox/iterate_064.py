"""Rerun chosen Qwen Canvas arms under a named series to measure a fix. Offline, with reference workers, by default.

The rows are profile class ``iteration``: they stay in the history pages and out of the overview. Each is compared with
the first pass's valid Control of the same cell, so only the Canvas arm is paid for.
"""
import argparse
import json
import os
from pathlib import Path
import re

import collection_064 as plan
from collection_064 import base
import matrix_state as state
import matrix_tools as tools
import record_064
import run_064 as runner
import shootout_store as store


def control_of(rows, name):
    """The valid Control of a first-pass cell, which may be its turn-limit rerun."""
    found = [r["id"] for r in rows if r["role"] == "control" and r["validity"] == "valid"
             and re.fullmatch(re.escape(name) + r"(-turn\d+)?\.control", r["id"])]
    if len(found) != 1:
        raise RuntimeError("no single Control for " + name)
    return found[0]


def run(directory, cells, ask, exe, script, identity):
    """Run or continue each cell's Canvas arm, returning the data of the finished ones."""
    done = {}
    for cfg in plan.configurations():
        if cells and cfg.name not in cells:
            continue
        cfg.host = "qwen" if ask else "mock"
        cfg.out = directory / cfg.name
        cfg.canvas_exe, cfg.mcp_script = exe, script
        dest = cfg.out/"canvas"
        if not (dest/"result.json").exists():
            pristine = dest/"original"
            if not pristine.exists():
                plan.setup(cfg, pristine)
            elif cfg.scenario == "helper-composition":
                cfg.fixture = plan.scale_scenario.generate(cfg.scale, cfg.seed, cfg.layout)
            hashes = base.fixture_hashes(pristine)
            cfg.files = {f for f in hashes if not f.startswith("test")}
            digest = plan.fixture_identity.tree_sha256(pristine)
            if not (dest/"workspace").exists():
                plan.setup(cfg, dest/"workspace")
            result = runner.run_arm(cfg, dest/"workspace", "canvas", ask, hashes)
            if not ask and not result["passed"]:
                raise RuntimeError("reference failed")
            base.write_json(dest/"result.json", dict(
                host=cfg.host, canvas=identity, fixture=digest, scenario=cfg.scenario, layout=cfg.layout,
                profile=cfg.canvas_profile, date=state.utc_day(), runner=base.sha256(Path(__file__)),
                adapter=base.sha256(Path(tools.__file__)), turns=tools.TURN_CAP, arms={"canvas": result}))
        done[cfg.name] = (cfg, json.loads((dest/"result.json").read_text()))
    return done


def record(done, series):
    """Append the series' rows and compact logs, then render."""
    rows, logs = store.load(), {}
    for cell, (cfg, data) in done.items():
        first = "qwen4-35b-064-" + cell
        name = f"{first}-{series}"
        if any(r["id"] == name + ".canvas" for r in rows):
            continue
        for row in record_064.rows_for(cfg, data, name, None):
            row.update(series=series, profile_class="iteration", paired=False, pair=None,
                       control_ref=control_of(rows, first), harness="iterate_064.py@" + data["runner"][:8])
            rows.append(row)
        logs[name] = data
    errors = store.validate(rows)
    if errors:
        raise ValueError(errors[:3])
    for name, data in logs.items():
        dest = store.ROOT/"logs"/name
        dest.mkdir(exist_ok=False)
        (dest/"result.json").write_text(json.dumps(data, indent=2)+"\n")
    store.save(rows)
    for path, text in store.generated(rows).items():
        path.write_text(text, encoding="utf-8", newline="\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--series", required=True, help="name of this iteration, such as qwen-iter1")
    parser.add_argument("--cells", nargs="*", default=[], help="cell names; all when omitted")
    parser.add_argument("--live-day", help="explicit owner-authorized UTC date")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-z]+-iter[0-9]+", args.series):
        parser.error("series looks like qwen-iter1")
    unknown = set(args.cells) - {c.name for c in plan.configurations()}
    if unknown:
        parser.error(f"unknown cells {sorted(unknown)}")
    script = Path(os.environ["SUB0CANVAS_MCP"]).resolve()
    exe = Path(os.environ["SUB0CANVAS_EXE"]).resolve()
    identity = plan.cli_identity.check(exe, script, None)
    if base.git_metadata(script.parent) != {"revision": plan.REVISION, "dirty": False}:
        raise RuntimeError("wrong release")
    ask = None
    if args.live_day:
        if args.live_day != state.utc_day():
            raise RuntimeError("authorization expired")
        import qwen_keyring
        key = qwen_keyring.lookup()
        if not key:
            raise RuntimeError("missing dedicated key")
        def ask(body, trace):
            return tools.provider(key, args.live_day, body, trace)
    with state.store("0.6.4") as kept:
        done = run(kept/(args.series if ask else "rehearsal-" + args.series), set(args.cells), ask, exe, script, identity)
    if ask:
        record(done, args.series)
    print(f"{'recorded' if ask else 'rehearsed'} {len(done)} cells")


if __name__ == "__main__":
    main()
