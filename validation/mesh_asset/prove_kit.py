"""Install the opt-in proving kit and drive its real gate and integrator."""
import argparse
from contextlib import contextmanager
import hashlib
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import shutil
import subprocess
from threading import Thread
from mesh_tools import KIT


HERE = Path(__file__).resolve().parent


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def invoke(binary, *args, expect=0):
    result = subprocess.run([str(binary), *map(str, args)], capture_output=True, text=True, timeout=160)
    print(result.stdout, end="")
    if result.returncode != expect:
        raise RuntimeError(f"{args[0]} exited {result.returncode}, expected {expect}\n{result.stderr}")
    return result.stdout


def record_plan(binary, output):
    """Make the staged plan the run's own: a gate reads the recorded plan, not the file."""
    invoke(binary, "mock-planner", "--plan", output / "plan.json", "--out", output / "plan.json")


def stage(output, item, title, contract, board):
    kit = output / "kits" / "3d" / "mesh@1"
    shutil.copytree(KIT, kit)
    test_path = f"tests/{item}.mesh-test.json"
    scaffold = []
    acceptance = ["Meet the given mesh contract."]
    if board:
        board_bytes = board.read_bytes()
        board_value = json.loads(board_bytes)
        board_path = "src/reference/mood-board.json"
        contract["provenance"]["visualBrief"] = {
            "path": board_path, "revision": board_value["revision"],
            "sha256": hashlib.sha256(board_bytes).hexdigest(),
        }
        scaffold.append({"path": board_path, "content": board_bytes.decode("utf-8")})
        reference = next(entry for entry in board_value["references"] if entry["id"] == "racket-at-a-glance")
        brief = contract["provenance"]["visualBrief"]
        acceptance.append(f"Follow {brief['revision']} ({brief['sha256']}). {reference['criterion']}")
    given = [{"path": test_path, "content": json.dumps(contract)}]
    write_json(output / "plan.json", {
        "schema": "plan-4", "task": f"Produce the {title.lower()} mesh",
        "kit": "3d/mesh@1", "project": title, "given": given, "scaffold": scaffold,
        "items": [{"id": item, "title": title, "goal": f"Make and revise the {title.lower()}",
                   "files": ["src/asset.mesh.json"], "deps": [], "complexity": 1,
                   "card": {"contract": f"Deliver the {title.lower()} in the reserved placement.",
                            "acceptance": acceptance},
                   "gate": {"tests": [test_path], "minTests": 1}}]
    })


@contextmanager
def scripted_completion(replies):
    """Run a local completion fixture and retain its prompt text for assertions."""
    conversations = []

    class Completion(BaseHTTPRequestHandler):
        def do_POST(self):
            if self.path != "/v1/chat/completions" or len(conversations) == len(replies):
                self.send_error(404)
                return
            request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            snippet = replies[len(conversations)]
            conversations.append(" ".join(message["content"] for message in request["messages"]))
            frames = [
                {"choices": [{"delta": {"content": snippet}, "finish_reason": None}]},
                {"choices": [{"delta": {}, "finish_reason": "stop"}],
                 "usage": {"prompt_tokens": 1200, "completion_tokens": len(snippet) // 4}},
            ]
            body = ("".join(f"data: {json.dumps(frame)}\n\n" for frame in frames) + "data: [DONE]\n\n").encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_args):
            pass

    with HTTPServer(("127.0.0.1", 0), Completion) as server:
        thread = Thread(target=server.serve_forever)
        thread.start()
        try:
            yield f"http://127.0.0.1:{server.server_port}/v1", conversations
        finally:
            server.shutdown()
            thread.join()


def scripted_author(binary, output, item, replies, *, brief, path="src/asset.mesh.json", label="scripted-owner"):
    """Use the real agent conversation and gate with scoped, local scripted replies."""
    snippets = [f"=== FILE: {path} ===\n{json.dumps(value)}\n=== END FILE ===\n" for value in replies]
    with scripted_completion(snippets) as (endpoint, conversations):
        transcript = invoke(binary, "llm-agent", "--workflow-dir", output, "--item", item, "--attempt", 1,
                            "--engine", f"{label}={endpoint}", "--repair-turns", len(replies) - 1,
                            "--timeout", 15, "--max-tokens", 3000)
    assert len(conversations) == len(replies) and "self-check passed" in transcript
    assert brief["sha256"] in conversations[0] and "open string bed" in conversations[0]
    if len(conversations) > 1:
        assert "checked by running the tests and failed" in conversations[1]
    invoke(binary, "kit-gate", "--workflow-dir", output, "--item", item, "--attempt", 1)
    verdict = json.loads((output / "nodes" / item / "pass-1" / "verdict.json").read_text(encoding="utf-8"))
    assert verdict["outcome"] == "pass", verdict


def prove(binary, output, racket=False):
    tennis = HERE.parent / "tennis"
    if racket:
        item, title = "racket", "Tennis racket"
        contract_path = tennis / "racket.mesh-test.json"
        recipe_path = tennis / "racket-recipe.json"
        board = tennis / "mood-board.json"
    else:
        item, title = "relay", "Signal relay"
        contract_path = HERE / "fixture.json"
        recipe_path = HERE / "recipe.json"
        board = None
    contract = json.loads(contract_path.read_text(encoding="utf-8"))
    stage(output, item, title, contract, board)
    record_plan(binary, output)
    recipe = json.loads(recipe_path.read_text(encoding="utf-8"))
    invalid = {**recipe, "command": "unexpected field"}
    if racket:
        scripted_author(binary, output, item, (invalid, recipe), brief=contract["provenance"]["visualBrief"])
    else:
        for number, value, status in ((1, invalid, 1), (2, recipe, 0)):
            attempt = output / "nodes" / item / f"pass-{number}"
            write_json(attempt / "out" / "src" / "asset.mesh.json", value)
            invoke(binary, "kit-gate", "--workflow-dir", output, "--item", item, "--attempt", number, expect=status)
            verdict = json.loads((attempt / "verdict.json").read_text(encoding="utf-8"))
            assert verdict["outcome"] == ("fail" if status else "pass"), verdict
    invoke(binary, "kit-integrate", "--workflow-dir", output)
    product = output / "product" / "mesh"
    manifest = json.loads((product / "artefacts.json").read_text(encoding="utf-8"))
    chrome = json.loads((product / "browser-report.json").read_text(encoding="utf-8"))
    digest = hashlib.sha256((product / "revised.glb").read_bytes()).hexdigest()
    assert digest == manifest["acceptedGlbSha256"] == chrome["glbSha256"]
    assert all(abs(a - b) < 1e-6 for a, b in zip(manifest["handoff"]["orientation"]["worldForward"],
                                                   contract["placement"]["worldForward"]))
    assert manifest["handoff"]["articulation"] == {"joints": [], "clips": []}
    assert manifest["handoff"]["socket"]["name"] == contract["socket"]["name"]
    if board:
        brief = manifest["provenance"]["visualBrief"]
        assert brief == contract["provenance"]["visualBrief"]
        assert hashlib.sha256((output / "product" / brief["path"]).read_bytes()).hexdigest() == brief["sha256"]
    segment = output / "store" / "segments" / "delivery-evidence.ndjson"
    assert "delivery-evidence" in segment.read_text(encoding="utf-8")
    stored = list((output / "store" / "artefacts").glob("*/revised.glb"))
    assert len(stored) == 1 and stored[0].read_bytes() == (product / "revised.glb").read_bytes()
    print(f"Verified the Kit gate, independent Chrome import and retained evidence at {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--racket", action="store_true", help="Prove the single-owner tennis racket fixture")
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    prove(args.exe.resolve(), output, args.racket)


if __name__ == "__main__":
    main()
