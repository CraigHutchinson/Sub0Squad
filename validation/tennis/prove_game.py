"""Play the packaged tennis fixture using its keyboard event handlers in headless Chrome."""
import argparse
import base64
import json
from pathlib import Path

from build_game import pack
from run import BrowserProof, chrome_dom


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--chrome", required=True, type=Path)
    parser.add_argument("--player", required=True, type=Path)
    parser.add_argument("--racket", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        parser.error("Output directory must be empty")
    page = output / "verify.html"
    pack(True, args.player.resolve(), args.racket.resolve(), page)
    proof = BrowserProof()
    proof.feed(chrome_dom(args.chrome, output, page))
    if "data-result" not in proof.attributes:
        raise ValueError(proof.attributes.get("data-error", "Chrome did not finish the game"))
    result = json.loads(proof.attributes["data-result"])
    png = base64.b64decode(proof.attributes["data-png"], validate=True)
    if not png.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("Chrome did not capture the court")
    (output / "court.png").write_bytes(png)
    (output / "game-report.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    pack(False, args.player.resolve(), args.racket.resolve(), output / "index.html")
    print(f"Verified browser controls, scoring and WebGL2 asset integration at {output}")


if __name__ == "__main__":
    main()
