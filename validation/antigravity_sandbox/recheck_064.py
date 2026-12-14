"""Continue only the Qwen arms whose latest run stopped a worker at its turn limit, under the current limit.

A retained checkpoint of that run is replayed without new calls and continued; without one the arm starts again."""
import argparse
import json
import os
import shutil
from pathlib import Path

import collection_064 as plan
from collection_064 import base
import matrix_state as state
import matrix_tools as tools
import run_064 as runner


def selected(logs):
    """For each arm take its latest retained run. A completed wrong edit is never scheduled again."""
    for cfg in plan.configurations():
        base_name = "qwen4-35b-064-" + cfg.name
        original = json.loads((logs / base_name / "result.json").read_text())
        if original["host"] != "qwen" or original["canvas"]["revision"] != plan.REVISION[:7]:
            raise RuntimeError("wrong source collection")
        latest = {arm: (5, result) for arm, result in original["arms"].items()}
        for path in logs.glob(base_name + "-turn*/result.json"):
            data = json.loads(path.read_text())
            for arm, result in data["arms"].items():
                if data["turns"] > latest[arm][0]:
                    latest[arm] = (data["turns"], result)
        for arm, (cap, result) in latest.items():
            if cap < tools.TURN_CAP and any(not w["edited"] and len(w["usage"]) == cap for w in result["workers"]):
                yield cfg, arm, original["fixture"], cap, result


def resume(store, cfg, arm, cap, logged, dest):
    """Copy the checkpoint of exactly the recorded run, without its verdict. False if none is retained."""
    for source in store.glob(f"recheck*/{cfg.name}/{arm}"):
        result = source/"result.json"
        if result.is_file() and json.loads(result.read_text())["arms"][arm] == logged and (source/"events.sqlite3").is_file():
            shutil.copytree(source, dest, ignore=shutil.ignore_patterns("result.json", "arm.json"))
            base.write_json(dest/"resumed.json", dict(turns=cap, seconds=logged["seconds"]))
            return True
    return False


def run(directory, targets, ask, script, exe, identity):
    for cfg, arm, digest, cap, logged in targets:
        cfg.host = "qwen" if ask else "mock"
        cfg.turns = tools.TURN_CAP
        cfg.out = directory / cfg.name
        cfg.canvas_exe, cfg.mcp_script = exe, script
        dest = cfg.out/arm
        if (dest/"result.json").exists():
            continue
        if ask and not dest.exists():
            resume(directory.parent, cfg, arm, cap, logged, dest)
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
        earlier = json.loads((dest/"resumed.json").read_text()) if (dest/"resumed.json").exists() else None
        if earlier:
            result["seconds"] = round(result["seconds"] + earlier["seconds"], 3)
        data = dict(resumed_from=earlier and earlier["turns"], host=cfg.host, canvas=identity, fixture=digest, scenario=cfg.scenario, layout=cfg.layout,
                    profile=cfg.canvas_profile, date=state.utc_day(), runner=base.sha256(Path(__file__)),
                    adapter=base.sha256(Path(tools.__file__)), turns=tools.TURN_CAP, arms={arm: result})
        base.write_json(dest/"result.json", data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--live-day", help="Explicit owner-authorized UTC date for the 600-attempt budget")
    args = parser.parse_args()
    first = Path(__file__).resolve().parents[2]/"docs/proving/shootout/logs"
    targets = list(selected(first))
    if not targets:
        raise RuntimeError("no arm stopped at its turn limit")
    print("rerunning", [f"{cfg.name}:{arm}" for cfg, arm, *_ in targets], "at", tools.TURN_CAP, "turns", flush=True)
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
    with state.store("0.6.4") as store:
        run(store/f"{'recheck' if ask else 'rehearsal'}-{tools.TURN_CAP}", targets, ask, script, exe, identity)


if __name__ == "__main__":
    main()
