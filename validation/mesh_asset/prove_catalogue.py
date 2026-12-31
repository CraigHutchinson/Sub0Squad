"""A disposable racket workflow, real mesh tools, and a surviving personal release."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from prove_kit import prove


def check(binary, home):
    os.environ["SUB0SQUAD_HOME"] = str(home)
    workflow = home / "producer"
    prove(binary, workflow, racket=True)

    def part(*args, reject=None):
        result = subprocess.run([binary, "part", *args, "--json"], capture_output=True, text=True, timeout=60)
        if reject:
            assert result.returncode == 1 and reject in result.stderr, result
            return None
        if result.returncode:
            raise RuntimeError(result.stderr)
        return json.loads(result.stdout)

    ref = "studio/racket@1"
    capture = ("capture", workflow, "racket", "--name", ref)
    glb, = (workflow / "store/artefacts").glob("*/revised.glb")
    export = glb.read_bytes()
    glb.write_bytes(export[:-1])
    part(*capture, reject="integrity")
    assert not part("list", "--project", "producer")
    glb.write_bytes(export)
    part(*capture, "--licence", "other", reject="licence")
    result = part(*capture)
    assert result == part(*capture)
    assert not part("list") and not part("list", "--project", "consumer")
    part("promote", ref, "--project", "producer", "--personal")
    product = workflow / "product"
    expected = {path: (product / path).read_bytes() for path in
                ("mesh/revised.blend", "mesh/revised.glb", "mesh/recipe.json", "mesh/fixture.json",
                 "mesh/adapter-report.json", "mesh/browser-preview.png", "src/reference/mood-board.json")}
    shutil.rmtree(workflow)
    consumer = home / "consumer"
    consumer.mkdir()
    os.chdir(consumer)
    saved = part("verify", ref)
    assert saved["manifest"] == result["manifest"] and saved["scope"] == "personal"
    assert saved["manifest"]["licence"] == "MIT"
    root = home / "state/parts/objects" / saved["sha256"]
    assert hashlib.sha256((root / "manifest.json").read_bytes()).hexdigest() == saved["sha256"]
    for path, content in expected.items():
        assert (root / "files" / path).read_bytes() == content, path
    assert "fold" in part("show", ref, "--fold")
    print(f"Verified {ref} {saved['sha256']} after producer removal")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        original = Path.cwd()
        try:
            check(args.exe.resolve(), Path(temp))
        finally:
            os.chdir(original)
