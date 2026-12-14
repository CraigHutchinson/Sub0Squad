"""Validate and transcribe one complete first pass without publishing prompts or generated source."""
import argparse
from collections import Counter
import json
from pathlib import Path

import collection_064 as plan
import shootout_store as store
import matrix_state as state


def metrics(workers, qwen):
    """Separate provider usage from runner attempts. Missing telemetry stays missing."""
    if qwen:
        usage = [u for w in workers for u in w["usage"]]
        inputs = [u["prompt_tokens"] for u in usage]
        cached = [u.get("prompt_tokens_details", {}).get("cached_tokens") for u in usage]
        return dict(input_total=sum(inputs), cache_read=sum(cached) if None not in cached else None,
                    output=sum(u["completion_tokens"] for u in usage), peak_request_input=max(inputs),
                    requests=len(usage), turn1_input=round(sum(w["usage"][0]["prompt_tokens"] for w in workers)/len(workers)))
    requests = [w["requests"] for w in workers]
    peaks = [w["peak"] for w in workers]
    return dict(input_total=sum(w["totals"]["input_tokens"] for w in workers),
                cache_read=sum(w["totals"]["cached_input_tokens"] for w in workers),
                output=sum(w["totals"]["output_tokens"] for w in workers),
                requests=sum(requests) if None not in requests else None,
                peak_request_input=max(peaks) if None not in peaks else None)


def supersede(rows, fresh):
    """Let each rerun stand in for the arm the turn limit stopped: that limit stopped the harness's worker, so the arm is void."""
    ids = {r["id"] for r in fresh}
    by_id = {r["id"]: r for r in rows}
    for new in fresh:
        pair, role = new["id"].rsplit(".", 1)
        arm, cap = pair.rsplit("-turn", 1)
        earlier = [r for r in rows if r["id"] not in ids and r["id"].rsplit(".", 1)[1] == role
                   and r["id"].rsplit(".", 1)[0].split("-turn")[0] == arm]
        old = max(earlier, key=lambda r: int((r["id"].rsplit(".", 1)[0] + "-turn5").split("-turn")[1]))
        limit = (old["id"].rsplit(".", 1)[0] + "-turn5").split("-turn")[1]
        old.update(validity="void", void_reason="harness_error",
                   evidence=f"A worker used all {limit} turns without an edit; rerun as " + new["id"])
        new.update(profile_class=old["profile_class"], series="Qwen turn-limit rerun",
                   notes=f"The {limit}-turn session continued from its journal under a {cap}-turn limit." if new.get("resumed_from")
                   else f"Rerun with {cap} turns in place of the {limit}-turn arm, which the limit stopped.")
        if role == "canvas":
            control = pair + ".control"
            paired = control in ids
            new.update(control_ref=control if paired else old["control_ref"], paired=paired, pair=pair if paired else None)
            by_id[new["control_ref"]]  # the Control must exist
        else:
            new.update(paired=pair + ".canvas" in ids, pair=pair if pair + ".canvas" in ids else None)
            for r in rows:
                if r["role"] == "canvas" and r["control_ref"] == old["id"] and r["id"] not in ids:
                    r.update(control_ref=new["id"], paired=False, pair=None)


def rows_for(cfg, data, name, version):
    """Record oracle failures as observations. Exclude tool isolation violations."""
    qwen = data["host"] == "qwen"
    cap = data.get("turns", 5)  # the first pass did not record its cap
    params = f"scale={cfg.scale};seed={cfg.seed}" if cfg.scenario == "helper-composition" else ""
    rows = []
    for role, result in data["arms"].items():
        workers = result["workers"]
        calls = [c for w in workers for c in w["calls"]]
        counts = Counter(c["name"] for c in calls)
        row = dict.fromkeys(store.COLUMNS)
        row.update(metrics(workers, qwen))
        if row["cache_read"] is not None:
            row["input_uncached"] = row["input_total"] - row["cache_read"]
        row["resumed_from"] = data.get("resumed_from")
        row.update(id=name+"."+role, date=data["date"], role=role, pair=name, paired=True,
                   scenario=cfg.scenario, layout=cfg.layout, params=params or None,
                   fixture_sha256=data["fixture"], fixture_provenance="hashed", fixture_eol="lf",
                   runner="qwencloud-api" if qwen else "codex-cli", runner_version=version,
                   model=plan.MODELS[1 if qwen else 0], model_class="cloud-qwen-35b" if qwen else "cloud-codex-luna",
                   effort="thinking-off" if qwen else "low", harness="run_064.py@"+data["runner"][:8],
                   workers=len(workers), tool_calls=len(calls), tool_failures=sum(not c["ok"] for c in calls),
                   calls_by_tool=";".join(f"{n}:{counts[n]}" for n in sorted(counts)) or None,
                   wall_s=result["seconds"], tests_passed=result["passed"], validity="valid",
                   raw="logs/"+name+"/")
        if qwen:
            row["mcp_calls"] = sum(c["name"].startswith("canvas_") for c in calls)
            row["notes"] = f"Bounded tool loop. {cap} turns per worker, stop at accepted edit. Counts include rejected tool proposals."
            unfinished = [w["worker"] for w in workers if not w["edited"] and len(w["usage"]) == cap]
            if unfinished:
                row["notes"] += f" {cap} turns without an edit: " + ", ".join(unfinished) + "."
        else:
            row["mcp_calls"] = sum(w["mcp_count"] for w in workers)
        if role == "control":
            row.update(profile="neutral-control", profile_class="control",
                       control_tools="read_files, search_files, replace_function" if qwen else "native (codex)")
        else:
            profile = cfg.canvas_profile
            row.update(profile=profile, profile_class="neutral" if profile == "neutral" else "tuned",
                       canvas_version="0.6.4", canvas_rev=plan.REVISION[:7], canvas_dirty=True,
                       server_options=store.SERVER_OPTIONS[profile], control_ref=name+".control")
        if any(w.get("violation") for w in workers):
            row.update(validity="void", void_reason="harness_error", evidence="Tool boundary violation in retained worker summary")
        rows.append(row)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--host", required=True, choices=("qwen", "codex"))
    parser.add_argument("--version")
    parser.add_argument("--recheck", action="store_true")
    args = parser.parse_args()
    rows = store.load()
    logs, reruns = {}, []
    for cfg in plan.configurations():
        if args.recheck:
            if args.host != "qwen":
                raise ValueError("rechecks apply to Qwen only")
            paths = list((args.root/cfg.name).glob("*/result.json"))
            if not paths:
                continue
            data = json.loads(paths[0].read_text())
            for path in paths[1:]:
                extra = json.loads(path.read_text())
                if extra["fixture"] != data["fixture"] or extra["turns"] != data["turns"] or extra["host"] != "qwen":
                    raise ValueError("inconsistent recovery")
                data["arms"].update(extra["arms"])
        else:
            data = json.loads((args.root/cfg.name/"result.json").read_text())
        if args.host == "codex":
            for role, arm in data["arms"].items():
                for w in arm["workers"]:
                    w["events"] = state.codex_events(args.root/cfg.name/role/w["worker"]/"stdout.jsonl")
                    if role == "control":
                        w["file_change_event"] = w.pop("edited")
        if (data["host"] != args.host or data["canvas"]["revision"] != plan.REVISION[:7]
                or data["scenario"] != cfg.scenario or data["profile"] != cfg.canvas_profile
                or data["layout"] != cfg.layout):
            raise ValueError(cfg.name)
        name = ("qwen4-35b" if args.host == "qwen" else "codex-luna") + "-064-" + cfg.name
        original = name
        if args.recheck:
            name += f"-turn{data['turns']}"
        fresh = rows_for(cfg, data, name, args.version)
        rows.extend(fresh)
        reruns.extend(fresh)
        logs[name] = data
    if args.recheck:
        supersede(rows, reruns)
    errors = store.validate(rows)
    if errors:
        raise ValueError(errors[:3])
    for name, data in logs.items():
        dest = store.ROOT / "logs" / name
        dest.mkdir(exist_ok=False)
        (dest/"result.json").write_text(json.dumps(data, indent=2)+"\n")
    store.save(rows)


if __name__ == "__main__":
    main()
