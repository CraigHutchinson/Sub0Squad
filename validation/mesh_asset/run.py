"""Build, revise and independently verify the local Blender mesh fixture."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys


HERE = Path(__file__).resolve().parent


def run_stage(command, log, timeout):
    print(f"Writing {log.name}", flush=True)
    with log.open("wb") as stream:
        environment = dict(os.environ, OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1", MKL_NUM_THREADS="1")
        subprocess.run(command, stdout=stream, stderr=subprocess.STDOUT, timeout=timeout, check=True, env=environment)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blender", type=Path, required=True, help="Explicit path to an existing Blender executable")
    parser.add_argument("--output", type=Path, required=True, help="A new or empty output directory")
    args = parser.parse_args()
    blender = args.blender.absolute()
    if not blender.is_file():
        parser.error("Blender executable does not exist")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    # Keep the exact recipe beside the durable sources and derivations.
    for filename in ("fixture.json", "author.py", "consumer.py", "run.py"):
        shutil.copyfile(HERE / filename, output / filename)

    profile = [str(blender), "--background", "--factory-startup", "--disable-autoexec", "--threads", "1"]
    author = ["--python-exit-code", "1", "--python", str(output / "author.py"), "--"]
    try:
        run_stage(profile + author + ["author", str(output / "fixture.json"), str(output)],
                  output / "author.log", 90)
        run_stage(profile + [str(output / "initial.blend")] + author + ["revise", str(output / "fixture.json"), str(output)],
                  output / "revise.log", 90)
        run_stage([sys.executable, str(output / "consumer.py"), "--output", str(output)],
                  output / "consumer.log", 90)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as exc:
        parser.exit(1, f"{exc}. Read the stage log in {output}.\n")

    stages = [json.loads((output / name).read_text(encoding="utf-8"))
              for name in ("author-native.json", "revise-native.json")]
    if stages[0]["retained"] != stages[1]["retained"]:
        parser.exit(1, "Reopened revision changed the native contract.\n")
    report = json.loads((output / "adapter-report.json").read_text(encoding="utf-8"))
    if report["status"] != "accepted":
        parser.exit(1, "Independent GLB consumer did not accept the artefact.\n")

    manifest = {
        "schema": "mesh-fixture-artefacts-1",
        "status": "accepted",
        "assetId": report["identity"]["assetId"],
        "acceptedGlbSha256": report["identity"]["acceptedGlbSha256"],
        "native": stages,
        "provenance": json.loads((output / "fixture.json").read_text(encoding="utf-8"))["provenance"],
        "files": [{"path": file.name, "bytes": file.stat().st_size,
                   "sha256": hashlib.sha256(file.read_bytes()).hexdigest()} for file in sorted(output.iterdir()) if file.is_file()],
    }
    (output / "artefacts.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Accepted {manifest['assetId']} at {manifest['acceptedGlbSha256']}\n{output / 'artefacts.json'}")


if __name__ == "__main__":
    main()
