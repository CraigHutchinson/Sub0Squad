"""Build an offline WebGL2 tennis game from the accepted fixture assets."""
import argparse
import base64
from html.parser import HTMLParser
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
MESH = HERE.parent / "mesh_asset"
GAME = HERE / "game"
sys.path.insert(0, str(MESH))

from mesh_tools import INSTRUMENTS
from consumer import digest
from part_reuse import reuse_part


class MeshProfile(HTMLParser):
    """Read the shared loader from the independent preview instrument."""

    def __init__(self):
        super().__init__()
        self.in_profile = False
        self.source = ""

    def handle_starttag(self, tag, attrs):
        if tag == "script":
            self.in_profile = dict(attrs).get("id") == "glb-profile"

    def handle_endtag(self, tag):
        if tag == "script":
            self.in_profile = False

    def handle_data(self, data):
        if self.in_profile:
            self.source += data


def pack(chrome_verification, player, racket, output):
    player_bytes = (player / "humanoid.glb").read_bytes()
    player_result = json.loads((player / "character-report.json").read_bytes())
    player_hash = player_result["handoff"]["glbSha256"]
    if player_hash != digest(player_bytes):
        raise ValueError("Player GLB differs from the verified character")
    mesh = racket / "product" / "mesh"
    accepted = json.loads((mesh / "artefacts.json").read_bytes())
    fixture = json.loads((mesh / "fixture.json").read_bytes())
    brief = accepted["provenance"]["visualBrief"]
    board_bytes = (racket / "product" / brief["path"]).read_bytes()
    if digest(board_bytes) != brief["sha256"]:
        raise ValueError("The court palette differs from the accepted visual brief")
    board = json.loads(board_bytes)
    references = {value["id"]: value for value in board["references"]}
    part = reuse_part(racket, asset_id=fixture["assetId"], glb_sha256=accepted["acceptedGlbSha256"],
                      slot=fixture["slotId"], placement=fixture["placement"], visual_brief=brief)
    attachment = {"assetId": part.asset_id, "glbSha256": part.glb_sha256, "slot": fixture["slotId"],
                  "joint": "left-hand", "handleRollDegrees": 75, "socket": accepted["handoff"]["socket"]}
    attachment_js = (HERE / "socket-attachment.js").read_text(encoding="utf-8").replace(
        "__ATTACHMENT_GLB__", base64.b64encode(part.glb).decode("ascii")).replace(
        "__ATTACHMENT_CONTRACT__", json.dumps(attachment).replace("<", "\\u003c"))
    inputs = {"playerSha256": player_hash, "playerGlb": base64.b64encode(player_bytes).decode("ascii"),
              "court": references["court-and-lines"]["colours"], "teams": references["player-matchup"]["colours"]}
    parser = MeshProfile()
    parser.feed((INSTRUMENTS / "preview.html").read_text(encoding="utf-8"))
    if not parser.source.strip():
        raise ValueError("The browser preview has no shared mesh profile")
    html = (GAME / "template.html").read_text(encoding="utf-8")
    scripts = {"PROFILE": parser.source, "SKIN": (INSTRUMENTS / "skin.js").read_text(encoding="utf-8"),
               "ATTACHMENT": attachment_js, "ASSET_DATA": json.dumps(inputs),
               "GAME": (GAME / "game.js").read_text(encoding="utf-8"),
               "RENDER": (GAME / "render.js").read_text(encoding="utf-8"),
               "VERIFY": (GAME / "check-game.js").read_text(encoding="utf-8") if chrome_verification else ""}
    for key, source in scripts.items():
        token = f"__{key}__" if key == "ASSET_DATA" else f"__{key}_JS__"
        html = html.replace(token, source)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(html, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--player", required=True, type=Path)
    parser.add_argument("--racket", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--verify", action="store_true", help="Embed deterministic keyboard verification")
    args = parser.parse_args()
    pack(args.verify, args.player.resolve(), args.racket.resolve(), args.output.resolve())


if __name__ == "__main__":
    main()
