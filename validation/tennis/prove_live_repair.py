"""Authorised synthetic Qwen repair trial through do, with two seeded failed gates."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument("--live", action="store_true", help="affirm run-specific owner approval and a separately metered Qwen bridge")
    ap.add_argument("--output", type=Path, required=True)
    ap.add_argument("--exe", type=Path, required=True)
    a = ap.parse_args()
    if not a.live:
        ap.error("a live run requires explicit owner approval and --live")
    repo, root, exe = a.repo.resolve(), a.output.resolve(), a.exe.resolve()
    sys.path.insert(0, str(repo / "validation/mesh_asset"))
    from prove_kit import scripted_completion
    root.mkdir(exist_ok=True, parents=True)
    if any(root.iterdir()):
        ap.error("output directory must be empty")
    state, workflow = root / "state", root / "workflow"
    env = dict(os.environ, SUB0SQUAD_HOME=str(state))
    fixture = repo / "validation/tennis/championship"
    kit = state / "state/kits/web/championship-repair@1"
    shutil.copytree(repo / "registry/kits/web/app@1", kit)
    manifest = json.loads((kit / "kit.json").read_text())
    manifest.update(id="web/championship-repair@1", description="Synthetic scoped repair fixture for the accepted championship.", requestWords=[])
    (kit / "kit.json").write_text(json.dumps(manifest))
    for name in ("index.html", "src/engine.js", "src/render.js"):
        dest = kit / "files" / name
        dest.parent.mkdir(exist_ok=True, parents=True)
        shutil.copyfile(fixture / name, dest)
    baseline = (fixture / "src/game.js").read_text()
    bad = baseline.replace("'Skye Marlow'", "'You'", 1)
    assert bad != baseline
    (root / "seeded-game.js").write_text(bad)
    (kit / "files/src/game.js").write_text(bad)
    # The seed passes intentionally replay a known defect. Only pass 3 and later calls Qwen.
    shutil.copyfile(repo / "validation/antigravity_sandbox/squad_adapter.py", root / "squad_adapter.py")
    shutil.copyfile(repo / "validation/run_record.py", root / "run_record.py")
    wrapper = root / "cloud-worker"
    wrapper.write_text("""#!/usr/bin/env -S python3 -E -s -B
import json
from pathlib import Path
import sys
import squad_adapter
if sys.argv[1:2] == ["run"]:
    task = json.loads(Path(sys.argv[3]).read_text())
    attempt = Path(task["artifactsDir"])
    if attempt.name in ("pass-1", "pass-2"):
        target = Path(task["workspaceDir"]) / "src/game.js"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(Path(__file__).with_name("seeded-game.js").read_bytes())
        Path(sys.argv[5]).write_text(json.dumps(dict(schema="agent-outcome-1", status="ok", identity=dict(vendor="fixture", model="seeded-defect"), nativeArtifacts=["src/game.js"])))
        sys.exit(0)
sys.exit(squad_adapter.main(sys.argv[1:]))
""")
    wrapper.chmod(0o700)
    task = "Repair the existing tennis championship spectator identity in the browser game. Preserve gameplay, human mode, colour distinction, all tested behaviour and named history. The defect is independently checked against the accepted full suite."
    tests = [{"path": "tests/"+p.name, "content":p.read_text()} for p in sorted((fixture / "tests").glob("*.test.mjs"))]
    plan = {"schema":"plan-4", "kit":manifest["id"], "project":"Tennis championship repair", "task":task, "given": tests, "items":[
        {"id":"controller","title":"Repair championship identity","goal":task,"complexity":1,"files":["src/game.js"],"deps":[],
         "card":{"context":"The retained championship draft, acceptance suite and neighbouring modules are provided by the pinned Kit.",
                 "contract":"Preserve the public controller methods, actual game state, scoring, timing, UI, all existing interactions and module exports. Every spectator player has a distinct original fictional name and the human mode retains human identity. Preserve the championship ladder and exact match history. Correct only the reported defect in the retained source. The tests and neighbouring modules are owned inputs.",
                 "acceptance":["The complete reviewed 26-test suite passes.", "All accepted neighbouring artefacts are byte-identical."],
                 "include":["src/game.js","src/engine.js","src/render.js","tests/display-regression.test.mjs"]},
         "gate":{"tests":[t["path"] for t in tests],"minTests":26}}
    ]}
    (root / "plan.json").write_text(json.dumps(plan))
    def run(*args, expected=0, timeout=120):
        proc=subprocess.run([str(exe),*map(str,args)],env=env,text=True,capture_output=True,timeout=timeout)
        print(proc.stdout,end="",flush=True)
        if proc.stderr: print(proc.stderr,end="",flush=True)
        if expected is not None and proc.returncode != expected: raise RuntimeError(f"{args[0]} exited {proc.returncode}, expected {expected}")
        return proc
    proc=run("process","show","standard")
    config=json.loads(proc.stdout)
    config["name"]="adaptive-live"
    config["decide"]["moves"]=["pause-harness","failover-provider","budget-spent","adaptive-repair","retry","near-pass-retry","repair-near-pass"]
    config["decide"]["strategies"]=[]
    config["budget"]["passes"]["leaf"]=5
    (root/"process.json").write_text(json.dumps(config))
    run("process","add","adaptive-live","--file",root/"process.json")
    proposal=json.dumps(dict(item="controller",action="retry",evidence="The repeated browser gate says spectator players must have their own fictional names. Inspect the preserved game controller, keep its previously passing behaviour and fix only the roster causing this assertion. Preserve all tests and neighbouring accepted files."))
    with scripted_completion([proposal]) as (endpoint, conversations):
        run("up","--max-jobs",1,"--no-portal","--frontier","owner_approved_run","--approve-workflow","w-000001",
            "--approve-engine",f"cloud-worker={wrapper}","--approve-data","synthetic","--approve-calls",6)
        try:
            run("do",task,"--sandbox",workflow,"--process","adaptive-live","--agent","llm","--engine",
                f"cloud-worker={wrapper},kind=cli-adapter,model=qwen4-35b-a3b,ctx=65536,offmachine=1",
                "--engine",f"scripted-reviewer={endpoint},ctx=32768,slots=1",
                "--engine-for","author=cloud-worker","--engine-for","reviewer=scripted-reviewer",
                "--allow-off-machine","--data-class","synthetic","--max-local",4)
            run("project","plan","w-000001","--file",root/"plan.json")
            result=run("project","wait","w-000001","--timeout",240,expected=None,timeout=260)
            status=run("project","status","w-000001","--detail")
            (root/"workflow-status.txt").write_text(status.stdout)
            if result.returncode != 0: raise RuntimeError(f"workflow did not succeed: {result.returncode}")
            node=workflow/"nodes/controller"
            for n in (1,2):
                assert "GATE FAIL: 1 of 26 tests failed" in (node/f"pass-{n}"/"gate.txt").read_text()
            assert conversations and "spectator players have their own fictional names" in conversations[0]
            (root/"review-packet.txt").write_text(conversations[0])
            assert (node/"pass-2"/"repair-guidance.txt").is_file()
            packet=(node/"pass-3"/"prompt.txt").read_text()
            assert "Validated adaptive repair guidance" in packet and "Best judged draft" in packet and "spectator players have their own fictional names" in packet
            assert "GATE PASS" in (node/"pass-3"/"gate.txt").read_text()
            for name in ("src/engine.js","src/render.js","index.html"):
                assert (workflow/"product"/name).read_bytes()==(fixture/name).read_bytes()
            assert (workflow/"product/standalone.html").is_file()
            print("LIVE PROOF PASS: two seeded one-of-26 failures, scripted review, actual Qwen repair and 26-test integration; accepted sources retained.",flush=True)
        finally:
            run("down",expected=None,timeout=30)
if __name__=="__main__":
    main()
