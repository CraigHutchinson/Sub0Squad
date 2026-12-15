#!/usr/bin/env python3
"""Verify CLI documentation parity against src/sub0squad.cpp and check internal Markdown links.

Runs as smoke-tier CTest `test_cli_docs`. Zero external dependencies (Python 3 stdlib only).
"""

from __future__ import annotations

import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import unquote

REPO_ROOT = Path(__file__).resolve().parents[2]
SUB0SQUAD_CPP = REPO_ROOT / "src" / "sub0squad.cpp"
CLI_REFERENCE = REPO_ROOT / "docs" / "tooling" / "cli-reference.md"
CLI_CARD = REPO_ROOT / "docs" / "tooling" / "cli-card.md"
LAYERS_CMAKE = REPO_ROOT / "cmake" / "Layers.cmake"
COMPONENTS_DOC = REPO_ROOT / "docs" / "architecture" / "components.md"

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

DOCS_ROOT = REPO_ROOT / "docs"
LINK_RE = re.compile(r"!?\[[^\]]*\]\(([^)]+)\)")
HEADING_RE = re.compile(r"^#{1,6}\s+(.*)$")
STRCMP_CMD_RE = re.compile(r'std::strcmp\s*\(\s*argv\[1\]\s*,\s*"([^"]+)"\s*\)\s*==\s*0')
RUN_COVERAGE_RE = re.compile(r'std::strcmp\s*\(\s*argv\[2\]\s*,\s*"coverage"\s*\)\s*==\s*0')
SESSION_BRIEF_MAX_BYTES = 6500
# Pre-consolidation flat citations (docs/<UPPERCASE>.md) are stale in this repo:
# live docs live in docs/<folder>/<kebab-case>.md (rename map in docs/archive.md).
# A citation is still legitimate when the file exists here (docs/README.md),
# when it is a permalink to a retired version, or when it is explicitly
# qualified with the owning repository (e.g. "Sub0Canvas docs/CANVAS.md").
STALE_CITATION_RE = re.compile(r"docs/[A-Z][A-Z0-9_-]*\.md")
PERMALINK_RE = re.compile(r"github\.com/[\w.-]+/[\w.-]+/blob/[\w.-]+/$")
QUALIFIER_RE = re.compile(r"(?:Sub0Canvas|Sub0Platform|CraigHutchinson/\.github)[\s`]*$")
SKIP_DIRS = {".git", "__pycache__", "node_modules", ".cache"}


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


def _slugify(heading: str) -> str:
    s = heading.strip().lower()
    s = re.sub(r"`([^`]*)`", r"\1", s)
    s = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", s)
    s = re.sub(r"[^\w\s-]", "", s)
    return re.sub(r"\s+", "-", s.strip())


def _heading_anchors(md_path: Path, cache: dict[Path, set[str]]) -> set[str]:
    if md_path in cache:
        return cache[md_path]
    anchors: set[str] = set()
    counts: dict[str, int] = {}
    for line in _strip_code_blocks(md_path.read_text(encoding="utf-8")).splitlines():
        m = HEADING_RE.match(line)
        if not m:
            continue
        base = _slugify(m.group(1))
        n = counts.get(base, 0)
        counts[base] = n + 1
        anchors.add(base if n == 0 else f"{base}-{n}")
    cache[md_path] = anchors
    return anchors


def _check_markdown_links() -> list[str]:
    broken: list[str] = []
    anchor_cache: dict[Path, set[str]] = {}
    md_files = sorted(DOCS_ROOT.rglob("*.md"))
    for top in ("README.md", "AGENTS.md", "CLAUDE.md", "examples/calculator-web/README.md"):
        p = REPO_ROOT / top
        if p.is_file():
            md_files.append(p)

    for md_path in md_files:
        text = _strip_code_blocks(md_path.read_text(encoding="utf-8"))
        for m in LINK_RE.finditer(text):
            target = m.group(1).strip().split()[0]
            if target.startswith(("http://", "https://", "mailto:")):
                continue
            rel, _, anchor = target.partition("#")
            if rel:
                resolved = (md_path.parent / unquote(rel)).resolve()
                if not resolved.exists():
                    broken.append(f"{md_path.relative_to(REPO_ROOT)}: broken link -> {target}")
                    continue
            else:
                resolved = md_path.resolve()
            if anchor and resolved.is_file() and resolved.suffix == ".md":
                if anchor not in _heading_anchors(resolved, anchor_cache):
                    broken.append(f"{md_path.relative_to(REPO_ROOT)}: broken anchor -> {target}")
    return broken


def _check_layer_table() -> list[str]:
    """Every file stem of a layer in cmake/Layers.cmake is in that layer's row of the components.md table, and the table names no other unit."""
    issues: list[str] = []
    layers = {int(m.group(1)): m.group(2).split() for m in re.finditer(r"^set\(LAYER(\d+) ([^)]*)\)", LAYERS_CMAKE.read_text(encoding="utf-8"), re.M)}
    rows = {int(m.group(1)): m.group(2) for m in re.finditer(r"^\| (\d+) \|.*\| ([^|]*) \|$", COMPONENTS_DOC.read_text(encoding="utf-8"), re.M)}
    if not layers:
        return [f"no LAYERn list found in {LAYERS_CMAKE.relative_to(REPO_ROOT)}"]
    for number, stems in sorted(layers.items()):
        listed = re.findall(r"`([^`]+)`", rows.get(number, ""))
        for stem in stems:
            if stem not in listed:
                issues.append(f"layer {number} unit {stem!r} from cmake/Layers.cmake is missing from the layer table in docs/architecture/components.md")
        for unit in listed:
            if unit not in stems:
                issues.append(f"layer {number} table row names {unit!r}, which is not in LAYER{number} of cmake/Layers.cmake")
    return issues


def _check_doc_hygiene() -> list[str]:
    issues: list[str] = []
    index_blob = "\n".join(
        p.read_text(encoding="utf-8")
        for p in (DOCS_ROOT / "README.md", DOCS_ROOT / "sessions" / "README.md", DOCS_ROOT / "requests" / "README.md")
        if p.is_file()
    )

    for entry in sorted(DOCS_ROOT.iterdir()):
        if entry.is_file() and entry.suffix != ".md":
            issues.append(f"Loose non-markdown file in docs/ root (move under a subfolder): {entry.relative_to(REPO_ROOT)}")

    for md_path in sorted(DOCS_ROOT.rglob("*.md")):
        rel = md_path.relative_to(REPO_ROOT)
        if md_path.name != "README.md":
            if any(ch.isupper() for ch in md_path.name):
                issues.append(f"Non-kebab-case filename (uppercase chars): {rel}")
            if md_path.name not in index_blob:
                issues.append(f"Unindexed markdown doc (link from docs/, sessions/, or requests/ README): {rel}")

    sessions_dir = DOCS_ROOT / "sessions"
    if sessions_dir.is_dir():
        for brief in sorted(sessions_dir.glob("*.md")):
            if brief.name in ("README.md", "unified-workflow.md"):
                continue
            size = brief.stat().st_size
            if size > SESSION_BRIEF_MAX_BYTES:
                issues.append(f"Session brief exceeds {SESSION_BRIEF_MAX_BYTES} B cap ({size} B): {brief.relative_to(REPO_ROOT)}")
    return issues


def _citation_scan_files() -> list[Path]:
    """Tracked files when git is available (fast, and never walks build trees); else every file."""
    try:
        listed = subprocess.run(["git", "-C", str(REPO_ROOT), "ls-files", "-z"], capture_output=True, check=True, timeout=60).stdout
        return sorted(REPO_ROOT / name for name in listed.decode("utf-8", "replace").split("\0") if name)
    except (OSError, subprocess.SubprocessError):
        return sorted(REPO_ROOT.rglob("*"))


def _check_stale_citations() -> list[str]:
    stale: list[str] = []
    for path in _citation_scan_files():
        if not path.is_file() or SKIP_DIRS.intersection(path.parts):
            continue
        if any(part.startswith("build") for part in path.relative_to(REPO_ROOT).parts[:-1]):
            continue
        try:
            text = path.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        for lineno, line in enumerate(text.splitlines(), 1):
            for m in STALE_CITATION_RE.finditer(line):
                if (REPO_ROOT / m.group()).is_file():
                    continue
                before = line[: m.start()]
                if PERMALINK_RE.search(before) or QUALIFIER_RE.search(before):
                    continue
                stale.append(
                    f"{path.relative_to(REPO_ROOT)}:{lineno}: stale pre-consolidation "
                    f"citation {m.group()} (see rename map in docs/archive.md; "
                    "qualify with the owning repo if it is not this repo's doc)"
                )
    return stale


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
    errors.extend(_check_doc_hygiene())
    errors.extend(_check_layer_table())
    errors.extend(_check_stale_citations())

    if errors:
        for err in errors:
            print(f"FAIL: {err}", file=sys.stderr)
        return 1

    print(
        f"CLI DOCS OK: {len(commands)} subcommands verified in docs/tooling/cli-reference.md, "
        "0 broken links/anchors, all docs indexed & sized, 0 stale doc citations."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
