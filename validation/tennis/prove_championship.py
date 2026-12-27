"""Replay the reviewed championship deliverable through the real browser Kit gate."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import sys

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE.parent / "mesh_asset"))

from prove_kit import invoke, record_plan, write_json


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def prove(binary, output):
    fixture = HERE / "championship"
    kit = output / "kits" / "web" / "championship@1"
    shutil.copytree(REPO / "registry" / "kits" / "web" / "app@1", kit)
    manifest = json.loads((kit / "kit.json").read_bytes())
    manifest.update(id="web/championship@1", description="Reviewed tennis championship browser fixture.", requestWords=[])
    write_json(kit / "kit.json", manifest)
    sources = ("src/engine.js", "src/render.js", "src/game.js")
    for path in sources:
        target = kit / "files" / path
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(fixture / path, target)
    tests = [{"path": "tests/" + path.name, "content": path.read_text(encoding="utf-8")}
             for path in sorted((fixture / "tests").glob("*.test.mjs"))]
    write_json(output / "plan.json", {
        "schema": "plan-4", "task": "Tennis championship", "kit": manifest["id"],
        "project": "Tennis championship", "given": tests,
        "items": [{"id": "page", "title": "Reviewed championship page", "goal": "Integrate the pinned modules and page under the full browser suite.",
                   "files": ["index.html"], "complexity": 1, "deps": [],
                   "card": {"contract": "Keep the delivered engine, scoreboard and three-round tournament contracts.",
                            "acceptance": ["All reviewed Chrome and engine tests pass."]},
                   "gate": {"tests": [test["path"] for test in tests], "minTests": 26}}],
    })
    record_plan(binary, output)
    attempt = output / "nodes" / "page" / "pass-1" / "out"
    attempt.mkdir(parents=True)
    shutil.copyfile(fixture / "index.html", attempt / "index.html")
    invoke(binary, "kit-gate", "--workflow-dir", output, "--item", "page", "--attempt", 1)
    invoke(binary, "kit-integrate", "--workflow-dir", output)
    product = output / "product"
    for name in (*sources, "index.html"):
        assert sha256(product / name) == sha256(fixture / name), f"Changed accepted source: {name}"
    assert (product / "standalone.html").is_file()
    print(f"Championship replay passed. Open {product / 'standalone.html'}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    prove(args.exe.resolve(), output)


if __name__ == "__main__":
    main()
