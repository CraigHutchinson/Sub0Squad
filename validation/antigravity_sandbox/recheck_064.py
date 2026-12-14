"""Recover only Qwen arms that ended with five responses and no edit from at least one worker."""
import argparse
import json
import os
from pathlib import Path

import collection_064 as plan
from collection_064 import base
import matrix_state as state
import matrix_tools as tools
import run_064 as runner


def selected(first):
    """Read the retained, immutable first pass. Never schedule a completed wrong edit again on its own."""
    for cfg in plan.configurations():
        path = first / ("qwen4-35b-064-" + cfg.name) / "result.json"
        original = json.loads(path.read_text())
        if original["host"] != "qwen" or original["canvas"]["revision"] != plan.REVISION[:7]:
            raise RuntimeError("wrong source collection")
        for arm, result in original["arms"].items():
            if any(not w["edited"] and len(w["usage"]) == 5 for w in result["workers"]):
                yield cfg, arm, original["fixture"]


def run(directory, targets, ask, script, exe, identity):
    for cfg, arm, digest in targets:
        cfg.host = "qwen" if ask else "mock"
        cfg.turns = 12
        cfg.out = directory / cfg.name
        cfg.canvas_exe, cfg.mcp_script = exe, script
        dest = cfg.out/arm
        if (dest/"result.json").exists():
            continue
        pristine = dest/"original"
        if not pristine.exists():
            plan.setup(cfg, pristine)
        elif cfg.scenario == "helper-composition":
            cfg.fixture = plan.scale_scenario.generate(cfg.scale, cfg.seed, cfg.layout)
        hashes = base.fixture_hashes(pristine)
        if plan.fixture_identity.tree_sha256(pristine) != digest:
            raise RuntimeError("source fixture drift")
        cfg.files = {f for f in hashes if not f.startswith("test")}
        root = dest/"workspace"
        if not root.exists():
            plan.setup(cfg, root)
        elif not (dest/"events.sqlite3").is_file():
            raise RuntimeError("workspace without journal")
        result = runner.run_arm(cfg, root, arm, ask, hashes)
        if not ask and not result["passed"]:
            raise RuntimeError("reference failed")
        data = dict(host=cfg.host, canvas=identity, fixture=digest, scenario=cfg.scenario, layout=cfg.layout,
                    profile=cfg.canvas_profile, date=state.utc_day(), runner=base.sha256(Path(__file__)),
                    adapter=base.sha256(Path(tools.__file__)), turns=12, arms={arm: result})
        base.write_json(dest/"result.json", data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--live-day", help="Explicit owner-authorized UTC date for the 600-attempt budget")
    args = parser.parse_args()
    first = Path(__file__).resolve().parents[2]/"docs/proving/shootout/logs"
    targets = list(selected(first))
    if len(targets) != 11:
        raise RuntimeError("unexpected number of affected arms")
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
    with state.temporary_store("0.6.4") as store:
        run(store/("recheck" if ask else "rehearsal"), targets, ask, script, exe, identity)


if __name__ == "__main__":
    main()
