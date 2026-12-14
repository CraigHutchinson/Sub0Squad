"""Content identity of a scenario fixture: the hash of its materialised, LF-normalised sandbox.

Fixtures are generated at setup (stubs, stage files), so hashing the fixture directory alone misses them. The hash is over sorted
(relative path, sha256 of LF-normalised bytes) pairs of the sandbox a worker is handed, minus run debris, so it is the same on every
host and changes exactly when a worker would see different bytes. ``eol`` is not part of identity but is recorded with a result,
because CRLF changes token counts.
"""

from __future__ import annotations

import hashlib
import tempfile
from pathlib import Path

import scenario_spec

DEBRIS = {"__pycache__", ".sub0canvas-lock", "verdict.json"}


def files_sha256(files: dict[str, bytes | str]) -> str:
    """Identity of a set of named files: sorted (name, sha256 of LF-normalised bytes) pairs."""
    digest = hashlib.sha256()
    for name in sorted(files):
        data = files[name].encode() if isinstance(files[name], str) else files[name]
        digest.update(f"{name}\0{hashlib.sha256(data.replace(b'\r\n', b'\n')).hexdigest()}\n".encode())
    return digest.hexdigest()


def tree_sha256(root: Path) -> str:
    return files_sha256({p.relative_to(root).as_posix(): p.read_bytes() for p in root.rglob("*")
                         if p.is_file() and not (set(p.relative_to(root).parts) & DEBRIS)})


def materialised_sha256(slug: str, layout: str, params: dict | None = None) -> str:
    """Identity of the sandbox for ``slug`` in ``layout`` (``multi-file``, ``single-file`` or the generated family's ``spread``/``shared``)."""
    params = params or {}
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp) / "sandbox"
        if slug == "report-pipeline":
            import multi_agent_harness
            multi_agent_harness.setup_sandbox(root, layout)
        elif slug == "order-ledger":
            import ledger_harness
            ledger_harness.setup_sandbox(root, layout)
        elif slug == "helper-composition":
            import scale_scenario
            scale_scenario.setup_sandbox(root, int(params["scale"]), int(params["seed"]), layout)
        elif slug in scenario_spec.discover():
            scenario_spec.setup_sandbox(scenario_spec.discover()[slug], root)
        else:
            raise ValueError(f"unknown scenario slug: {slug}")
        return tree_sha256(root)


def eol_of(root: Path) -> str:
    """``lf``, ``crlf`` or ``mixed`` for the text files of a sandbox as served."""
    crlf = lf = 0
    for path in root.iterdir():
        if path.is_file() and path.suffix in (".py", ".md"):
            data = path.read_bytes()
            both = data.count(b"\r\n")
            crlf += both
            lf += data.count(b"\n") - both
    return "mixed" if crlf and lf else "crlf" if crlf else "lf"
