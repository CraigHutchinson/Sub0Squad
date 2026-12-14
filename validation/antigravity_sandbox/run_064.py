"""Run one approved 0.6.4 matrix. Default to offline, deterministic reference workers."""
import argparse
import ast
import concurrent.futures
import datetime
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

import collection_064 as plan
from collection_064 import fixtures, base
import fixture_identity
import matrix_tools as tools
import matrix_state as state
import qwen_ledger


def oracle(root, cfg):
    """Run only fixture tests in a fresh networkless namespace without desktop or credentials."""
    cmd = ["/usr/bin/bwrap", "--unshare-all", "--die-with-parent", "--new-session", "--clearenv",
           "--ro-bind", "/usr", "/usr", "--symlink", "usr/lib", "/lib", "--symlink", "usr/lib64", "/lib64",
           "--proc", "/proc", "--dev", "/dev", "--ro-bind", str(root), "/task", "--chdir", "/task"]
    js = cfg.scenario == "cart-pricing-js"
    if js:
        cmd += ["--ro-bind", shutil.which("node"), "/node", "/node", "test.js"]
    else:
        module = {"order-ledger": "test_ledger", "report-pipeline": "test_pipeline",
                  "text-toolkit": "test_text", "helper-composition": "test_scale"}[cfg.scenario]
        cmd += ["/usr/bin/python3", "-I", "-B", "-c",
                f"import sys,unittest;sys.path.insert(0,'/task');import {module};unittest.main(module={module})"]
    proc = subprocess.run(cmd, stdin=subprocess.DEVNULL, capture_output=True, timeout=25, env={})
    report = proc.stderr.decode(errors="replace")
    if "bwrap:" in report:
        raise RuntimeError("isolation unavailable")
    return proc.returncode == 0 and (proc.stdout.strip() == b"ok" if js else
                                     "Ran " in report and report.rstrip().endswith("OK"))


def reference(cfg, actor, target, file, design):
    """Exercise real workspace tools with scripted provider answers."""
    if cfg.scenario in fixtures.SPECS:
        src = (fixtures.SPECS[cfg.scenario].fixture_dir.parent / "solution" / file).read_text()
        if file.endswith(".js"):
            code = src.split("module.exports")[0].strip()
            if file == "receipt.js":
                helper, receipt = code.split("\n\n")
                code = receipt.replace("{\n", "{\n" + helper + "\n", 1)
        else:
            code = ast.get_source_segment(src, next(n for n in ast.parse(src).body if isinstance(n, ast.FunctionDef)))
            if file == "slug.py":
                code = code.replace("\n", "\n    import re\n", 1)
    elif cfg.scenario == "helper-composition":
        code = cfg.fixture["solutions"][target]
    elif cfg.scenario == "report-pipeline":
        mod = fixtures.multi_agent_harness
        code = dict(normalize=mod.REF_NORMALIZE, stats=mod.REF_STATS, render=mod.REF_RENDER)[actor]
    else:
        code = qwen_ledger.REFS[[w for w, _ in base.TASKS].index(actor)]

    def ask(body, trace):
        functions = json.loads(body)["tools"]
        if not trace["calls"]:
            name, args = functions[0]["function"]["name"], dict(files=[file, design], open=["*#"+target])
        else:
            name, args = functions[2]["function"]["name"], dict(file=file, target=target, content=code)
        return {"tool_calls": [{"id": actor, "type": "function",
                                "function": {"name": name, "arguments": json.dumps(args)}}]}
    return ask


def run_worker(cfg, arm, root, actor, target, ask):
    prompt, file, design = plan.assignment(cfg, root, arm, actor, target, qwen=cfg.host != "codex")
    if cfg.host != "codex":
        request = ask or reference(cfg, actor, target, file, design)
        return tools.worker(cfg, root, arm, actor, target, file, prompt, request, journal=cfg.journal, turns=getattr(cfg, "turns", tools.TURN_CAP))
    worker = base.run_worker(cfg, arm, root, actor, target, prompt=prompt)
    events = state.codex_events(cfg.out/arm/actor/"stdout.jsonl")
    trace = worker["request_usage"]
    if not worker["totals"]["complete"]:
        raise RuntimeError("incomplete Codex turn")
    calls = [dict(name=c["type"], ok=c["status"] == "completed" and c["exit_code"] in (0, None))
             for c in worker["native_calls"]]
    calls += [dict(name=c["tool"], ok=not base.mcp_failed(c)) for c in worker["mcp_calls"]]
    violation = bool(worker["delegation_calls"])
    if arm == "canvas":
        audit = base.audit_canvas_worker(worker, root, server_workspace=cfg.canvas_profile == "targeted-text", filename=file)
        violation |= bool(worker["native_calls"] or audit["unattributed_write_lines"]
                          or any(c["server"] != "canvas" for c in worker["mcp_calls"]))
        edited = bool(audit["assigned_edit_lines"])
    else:
        violation |= bool(worker["mcp_calls"])
        edited = any(c["type"] == "file_change" for c in worker["native_calls"])
    return dict(worker=actor, target=target, calls=calls, edited=edited, violation=violation, events=events,
                totals=worker["totals"], requests=len(trace["requests"]) if trace["complete"] else None,
                peak=trace["peak_request_input_tokens"], mcp_count=len(worker["mcp_calls"]))


def run_arm(cfg, root, arm, ask, hashes):
    journal = root.parent/"events.sqlite3"
    if cfg.host != "codex":
        if journal.exists() and not (root.parent/"original").exists():
            raise RuntimeError("missing original fixture")
        if not journal.exists():
            if base.fixture_hashes(root) != hashes:
                raise RuntimeError("fixture changed")
            original = root.parent/"original"
            if not original.exists():
                shutil.copytree(root, original)
        if base.fixture_hashes(root.parent/"original") != hashes:
            raise RuntimeError("checkpoint fixture changed")
        cfg.journal = state.Journal(journal)
    elif base.fixture_hashes(root) != hashes:
        raise RuntimeError("fixture changed")
    tasks = fixtures.tasks(cfg)
    assigned = {fixtures.target_file(cfg, t) for _, t in tasks}
    started = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(len(tasks)) as pool:
        jobs = [pool.submit(run_worker, cfg, arm, root, w, t, ask) for w, t in tasks]
        workers = [j.result() for j in jobs]
    wall = round(time.monotonic() - started, 3)
    clean = all(not p.is_symlink() and (p.name in hashes or p.name in ("__pycache__", ".sub0canvas-lock"))
                for p in root.iterdir())
    clean &= all((root/name).is_file() and (name in assigned or base.sha256(root/name) == digest)
                 for name, digest in hashes.items())
    if clean and cfg.scenario == "helper-composition":
        for name in assigned:
            names = [t for _, t in tasks if fixtures.target_file(cfg, t) == name]
            erase = plan.scale_scenario.erase_targets
            try:
                clean &= erase((root/name).read_text(), names) == erase(cfg.fixture["files"][name], names)
            except (SyntaxError, ValueError):
                clean = False
    passed = clean and oracle(root, cfg)
    result = dict(workers=workers, seconds=wall, passed=passed, integrity=clean)
    base.write_json(root.parent / "arm.json", result)
    print(cfg.name, arm, passed, "edits", sum(w["edited"] for w in workers), "seconds", wall, flush=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, help="offline rehearsal directory only")
    parser.add_argument("--live", choices=["qwen", "codex"], default="mock")
    parser.add_argument("--matrix-day")
    parser.add_argument("--resume-control", help="reuse completed Control after a pre-launch Canvas failure")
    args = parser.parse_args()
    if args.live != "mock" and args.out:
        parser.error("live transcripts use the private dated cache")
    with state.temporary_store("0.6.4") as store:
        args.out = args.out or store/args.live
        collect(args)


def configure_codex(cfg):
    """Set every CLI option required for both profiles before starting workers."""
    cfg.model, cfg.reasoning_effort, cfg.timeout = plan.MODELS[0], "low", 360
    cfg.compact_mcp_responses = False


def collect(args):
    exe = Path(os.environ["SUB0CANVAS_EXE"]).resolve()
    script = Path(os.environ["SUB0CANVAS_MCP"]).resolve()
    identity = plan.cli_identity.check(exe, script, None)
    if base.git_metadata(script.parent) != {"revision": plan.REVISION, "dirty": False}:
        raise RuntimeError("wrong release")
    ask = None
    if args.live == "qwen":
        import qwen_keyring
        key = qwen_keyring.lookup()
        if not key or not Path.home().is_absolute():
            raise RuntimeError("no keyring entry")
        def ask(body, trace):
            return tools.provider(key, args.matrix_day, body, trace)
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True, mode=0o700)
    for cfg in plan.configurations():
        cfg.host = args.live
        cfg.out = args.out / cfg.name
        cfg.mcp_script, cfg.canvas_exe = script, exe
        if (cfg.out / "result.json").exists():
            old = json.loads((cfg.out / "result.json").read_text())
            if old["host"] != args.live or old["canvas"] != identity:
                raise RuntimeError("incompatible prior result")
            continue
        resume = args.resume_control == cfg.name and args.live == "codex"
        recovering = cfg.out.exists() and cfg.host == "qwen"
        cfg.out.mkdir(exist_ok=resume or recovering)
        if args.live == "codex":
            cfg.codex = Path(shutil.which("codex")).absolute()
            configure_codex(cfg)
            cfg.sessions = Path(os.environ.get("CODEX_HOME") or Path.home()/".codex")/"sessions"
        if recovering:
            roots = {a: cfg.out/a/"workspace" for a in base.ARMS}
            if cfg.scenario == "helper-composition":
                cfg.fixture = plan.scale_scenario.generate(cfg.scale, cfg.seed, cfg.layout)
        elif resume:
            roots = {a: cfg.out/a/"workspace" for a in base.ARMS}
            if any(p.is_file() for p in (cfg.out/"canvas").glob("*/*") if p.parent.name != "workspace"):
                raise RuntimeError("cannot resume a started Canvas arm")
            if cfg.scenario == "helper-composition":
                cfg.fixture = plan.scale_scenario.generate(cfg.scale, cfg.seed, cfg.layout)
        else:
            roots = {a: plan.setup(cfg, cfg.out/a/"workspace") for a in base.ARMS}
        pristine = cfg.out/"control"/"original" if recovering else roots["canvas"]
        hashes = base.fixture_hashes(pristine)
        cfg.files = {f for f in hashes if not f.startswith("test")}
        digest = fixture_identity.tree_sha256(pristine)
        params = dict(scale=cfg.scale, seed=cfg.seed) if cfg.scenario == "helper-composition" else {}
        if digest != fixture_identity.materialised_sha256(cfg.scenario, cfg.layout, params):
            raise RuntimeError("fixture mismatch")
        data = dict(host=args.live, canvas=identity, fixture=digest, layout=cfg.layout, scenario=cfg.scenario,
                    profile=cfg.canvas_profile, params=params, date=datetime.date.today().isoformat(),
                    runner=base.sha256(Path(__file__)), adapter=base.sha256(Path(tools.__file__)), turns=tools.TURN_CAP, arms={})
        for arm, root in roots.items():
            if (resume and arm == "control") or (recovering and (root.parent/"arm.json").exists()):
                result = json.loads((root.parent / "arm.json").read_text())
            else:
                result = run_arm(cfg, root, arm, ask, hashes)
            if args.live == "mock" and not result["passed"]:
                raise RuntimeError("reference failure")
            data["arms"][arm] = result
        base.write_json(cfg.out / "result.json", data)


if __name__ == "__main__":
    main()
