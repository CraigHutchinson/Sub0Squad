#!/usr/bin/env python3
"""Verify CLI documentation parity against src/sub0squad.cpp and check internal Markdown links.

Runs as smoke-tier CTest `test_cli_docs`. Zero external dependencies (Python 3 stdlib only).
"""

from __future__ import annotations

import re
import sys
from pathlib import Path
from urllib.parse import unquote

REPO_ROOT = Path(__file__).resolve().parents[2]
SUB0SQUAD_CPP = REPO_ROOT / "src" / "sub0squad.cpp"
CLI_REFERENCE = REPO_ROOT / "docs" / "tooling" / "cli-reference.md"
CLI_CARD = REPO_ROOT / "docs" / "tooling" / "cli-card.md"

CARD_COMMANDS = (
    "up",
    "down",
    "doctor",
    "preflight",
    "block",
    "scenario",
    "guard",
    "fetch-model",
    "run coverage",
    "optimize-job",
)

LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")
STRCMP_CMD_RE = re.compile(r'std::strcmp\s*\(\s*argv\[1\]\s*,\s*"([^"]+)"\s*\)\s*==\s*0')
RUN_COVERAGE_RE = re.compile(r'std::strcmp\s*\(\s*argv\[2\]\s*,\s*"coverage"\s*\)\s*==\s*0')


def _extract_subcommands(cpp_text: str) -> list[str]:
    cmds: list[str] = []
    for match in STRCMP_CMD_RE.finditer(cpp_text):
        cmd = match.group(1)
        if cmd == "run" and RUN_COVERAGE_RE.search(cpp_text):
            cmd = "run coverage"
        if cmd not in cmds:
            cmds.append(cmd)
    return cmds


def _strip_code_blocks(md_text: str) -> str:
    lines: list[str] = []
    in_fence = False
    for line in md_text.splitlines():
        if line.lstrip().startswith("```"):
            in_fence = not in_fence
            continue
        if not in_fence:
            lines.append(line)
    return "\n".join(lines)


def _check_markdown_links() -> list[str]:
    broken: list[str] = []
    md_files = sorted((REPO_ROOT / "docs").rglob("*.md"))
    for top in ("README.md", "AGENTS.md"):
        p = REPO_ROOT / top
        if p.is_file():
            md_files.append(p)

    for md_path in md_files:
        text = _strip_code_blocks(md_path.read_text(encoding="utf-8"))
        for m in LINK_RE.finditer(text):
            target = m.group(1).strip().split()[0]
            if target.startswith(("http://", "https://", "mailto:", "#")):
                continue
            rel = unquote(target.split("#", 1)[0])
            if not rel:
                continue
            resolved = (md_path.parent / rel).resolve()
            if not resolved.exists():
                broken.append(f"{md_path.relative_to(REPO_ROOT)}: broken link -> {target}")
    return broken


def main() -> int:
    errors: list[str] = []

    cpp_text = SUB0SQUAD_CPP.read_text(encoding="utf-8")
    ref_text = CLI_REFERENCE.read_text(encoding="utf-8")
    card_text = CLI_CARD.read_text(encoding="utf-8")

    commands = _extract_subcommands(cpp_text)
    if len(commands) < 20:
        errors.append(f"Expected >= 20 CLI subcommands in {SUB0SQUAD_CPP.name}, found {len(commands)}")

    for cmd in commands:
        if f"`{cmd}" not in ref_text and cmd not in ref_text:
            errors.append(f"CLI command {cmd!r} from src/sub0squad.cpp missing from docs/tooling/cli-reference.md")

    for cmd in CARD_COMMANDS:
        if f"`{cmd}" not in card_text and cmd not in card_text:
            errors.append(f"Core CLI command {cmd!r} missing from docs/tooling/cli-card.md")

    broken_links = _check_markdown_links()
    errors.extend(broken_links)

    if errors:
        for err in errors:
            print(f"FAIL: {err}", file=sys.stderr)
        return 1

    print(f"CLI DOCS OK: {len(commands)} subcommands verified in docs/tooling/cli-reference.md, 0 broken markdown links.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
