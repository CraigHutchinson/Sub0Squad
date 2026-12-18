"""Build, revise and independently verify the local Blender mesh fixture."""
import argparse
import base64
from html.parser import HTMLParser
import hashlib
import json
import math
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


class BrowserProof(HTMLParser):
    def __init__(self):
        super().__init__()
        self.attributes = {}

    def handle_starttag(self, tag, attrs):
        values = dict(attrs)
        if tag == "output" and values.get("id") == "proof":
            self.attributes = values


def chrome_dom(chrome, output, html):
    """Read the completed DOM with an isolated, offline headless Chrome profile."""
    profile = output / ".chrome-profile"
    command = [str(chrome.absolute()), "--headless", "--no-first-run", "--disable-background-networking",
               "--disable-component-update", "--host-resolver-rules=MAP * ~NOTFOUND", "--disable-dev-shm-usage",
               "--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader",
               f"--user-data-dir={profile}", "--virtual-time-budget=10000", "--dump-dom", html.as_uri()]
    try:
        with (output / "chrome.log").open("wb") as errors:
            result = subprocess.run(command, stdout=subprocess.PIPE, stderr=errors, timeout=40, check=True)
    finally:
        if profile.is_dir():
            shutil.rmtree(profile)
    return result.stdout.decode("utf-8", errors="replace")


def capture_in_chrome(chrome, output, glb, pose="static", attachment_script=""):
    """Return the real browser measurements and PNG for a supplied GLB."""
    page = HERE / "preview.html"
    html = output / "browser-preview.html"
    source = page.read_text(encoding="utf-8").replace("__GLB_BASE64__", base64.b64encode(glb).decode("ascii"))
    if pose != "static":
        source = source.replace("__CHARACTER_POSE__", pose).replace(
            "/*__SKIN_FUNCTION__*/", (HERE / "skin.js").read_text(encoding="utf-8"))
    source = source.replace("/*__ATTACHMENT_FUNCTION__*/", attachment_script)
    html.write_text(source, encoding="utf-8")
    dom = chrome_dom(chrome, output, html)
    proof = BrowserProof()
    proof.feed(dom)
    if "data-result" not in proof.attributes:
        raise ValueError(proof.attributes.get("data-error", "Chrome did not finish the GLB preview"))
    facts = json.loads(proof.attributes["data-result"])
    png = base64.b64decode(proof.attributes["data-png"], validate=True)
    if not png.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("Chrome did not return a PNG preview")
    return facts, png


def preview_in_chrome(chrome, output, report):
    facts, png = capture_in_chrome(chrome, output, (output / "revised.glb").read_bytes())
    if (facts["glbSha256"] != report["identity"]["acceptedGlbSha256"] or
            facts["assetId"] != report["identity"]["assetId"] or
            facts["triangles"] != report["revisions"]["revised"]["triangles"]):
        raise ValueError("Chrome imported different geometry or bytes from the accepted GLB")
    (output / "browser-preview.png").write_bytes(png)
    facts["pngSha256"] = hashlib.sha256(png).hexdigest()
    (output / "browser-report.json").write_text(json.dumps(facts, indent=2) + "\n", encoding="utf-8")


def grip_fixture(contract, output):
    """Resolve a delegated paint recipe from the accepted workspace dependency."""
    texture = contract["texture"]
    source = texture.get("source")
    if source is None:
        return output / "fixture.json"
    path = Path("src/grip.texture.json")
    if source != path.as_posix() or texture.get("pattern") != "grip":
        raise ValueError("Only the reserved grip texture path is supported")
    if path.is_symlink() or not path.is_file() or path.stat().st_size > 1024:
        raise ValueError("Missing the accepted grip texture recipe (a regular JSON file up to 1 KiB)")
    payload = path.read_bytes()
    recipe = json.loads(payload)
    if (not isinstance(recipe, dict) or set(recipe) != {"schema", "seed", "base", "seam"}
            or recipe["schema"] != "grip-texture-1" or type(recipe["seed"]) is not int
            or not 0 <= recipe["seed"] <= 65535):
        raise ValueError("Expected grip-texture-1 with a bounded seed and base and seam colours")
    for field in ("base", "seam"):
        colour = recipe[field]
        if (not isinstance(colour, list) or len(colour) != 3
                or any(type(component) not in (int, float) or not math.isfinite(component)
                       or not 0 <= component <= 0.98 for component in colour)):
            raise ValueError(f"Expected three normalised grip colour channels for {field}")
    (output / path.name).write_bytes(payload)
    effective = output / "effective-fixture.json"
    effective.write_text(json.dumps(contract | {"texture": texture | {
        "seed": recipe["seed"], "palette": {field: recipe[field] for field in ("seam", "base")},
    }}), encoding="utf-8")
    return effective


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blender", type=Path, required=True, help="Explicit path to an existing Blender executable")
    parser.add_argument("--chrome", type=Path, help="Verify the accepted GLB in Chrome WebGL2")
    parser.add_argument("--recipe", type=Path, required=True)
    parser.add_argument("--contract", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True, help="A new or empty output directory")
    args = parser.parse_args()
    blender = args.blender.absolute()
    if not blender.is_file():
        parser.error("Blender executable does not exist")
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if args.contract.stat().st_size > 65_536:
        parser.error("The mesh contract exceeds 64 KiB")
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    contract = json.loads(args.contract.read_text(encoding="utf-8"))
    texture = contract.get("texture", {})
    dimensions = texture.get("dimensions", [])
    if (len(dimensions) != 2 or any(type(n) is not int or not 16 <= n <= 512 for n in dimensions)
            or type(texture.get("seed")) is not int or texture.get("pattern", "panel") not in ("panel", "grip")):
        parser.error("Expected a procedural texture up to 512 by 512 with an integer seed")
    # Keep the exact recipe beside the durable sources and derivations.
    shutil.copyfile(args.recipe, output / "recipe.json")
    shutil.copyfile(args.contract, output / "fixture.json")
    for filename in ("author.py", "consumer.py", "run.py", "preview.html"):
        shutil.copyfile(HERE / filename, output / filename)

    try:
        author_contract = grip_fixture(contract, output)
    except ValueError as exc:
        parser.exit(1, f"Grip texture: {exc}\n")

    profile = [str(blender), "--background", "--factory-startup", "--disable-autoexec", "--threads", "1"]
    author = ["--python-exit-code", "1", "--python", str(output / "author.py"), "--"]
    stage = "author"
    try:
        run_stage(profile + author + ["author", str(author_contract), str(output)],
                  output / "author.log", 90)
        stage = "revise"
        run_stage(profile + [str(output / "initial.blend")] + author + ["revise", str(author_contract), str(output)],
                  output / "revise.log", 90)
        stage = "consumer"
        run_stage([sys.executable, str(output / "consumer.py"), "--output", str(output)],
                  output / "consumer.log", 90)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as exc:
        details = (output / f"{stage}.log").read_text(encoding="utf-8", errors="replace")
        errors = [line.strip() for line in details.splitlines()
                  if ("Error:" in line or "Refusal:" in line) and not line.startswith("Error: script failed")]
        reason = errors[-1] if errors else f"{stage}: {type(exc).__name__}"
        parser.exit(1, f"{reason}\n")

    stages = [json.loads((output / name).read_text(encoding="utf-8"))
              for name in ("author-native.json", "revise-native.json")]
    if stages[0]["retained"] != stages[1]["retained"]:
        parser.exit(1, "Reopened revision changed the native contract.\n")
    report = json.loads((output / "adapter-report.json").read_text(encoding="utf-8"))
    if report["status"] != "accepted":
        parser.exit(1, "Independent GLB consumer did not accept the artefact.\n")

    if args.chrome:
        try:
            preview_in_chrome(args.chrome, output, report)
        except (ValueError, subprocess.CalledProcessError, subprocess.TimeoutExpired) as exc:
            parser.exit(1, f"Chrome preview failed: {exc}\n")

    manifest = {
        "schema": "mesh-fixture-artefacts-1",
        "status": "accepted",
        "assetId": report["identity"]["assetId"],
        "acceptedGlbSha256": report["identity"]["acceptedGlbSha256"],
        "handoff": {
            "basis": report["basis"], "pivot": report["pivot"],
            "orientation": report["orientation"], "placement": report["placement"],
            "localBounds": report["revisions"]["revised"]["bounds"], "socket": report["socket"],
            "articulation": report["articulation"],
        },
        "native": stages,
        "provenance": json.loads((output / "fixture.json").read_text(encoding="utf-8"))["provenance"],
        "files": [{"path": file.name, "bytes": file.stat().st_size,
                   "sha256": hashlib.sha256(file.read_bytes()).hexdigest()} for file in sorted(output.iterdir()) if file.is_file()],
    }
    (output / "artefacts.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Accepted {manifest['assetId']} at {manifest['acceptedGlbSha256']}\n{output / 'artefacts.json'}")


if __name__ == "__main__":
    main()
