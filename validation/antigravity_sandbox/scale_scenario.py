#!/usr/bin/env python3
"""helper-composition: a synthetic codebase whose size is one parameter, for runner- and model-agnostic folding benchmarks.

The fixed order-ledger fixture is about 160 lines, so a worker can read all of it and a folded view has little to save.
Here the assigned work is constant (three functions, each a composition of helpers) while the code the worker need not read
grows with ``scale``: ``4 * scale`` modules of ``FUNCTIONS_PER_MODULE`` helpers each, and a ``design.md`` that indexes them.
A worker must find the helpers by name across the tree, so the saving a fold can offer is measurable against the minimum read.

Everything is generated from ``(scale, seed, layout)`` with a local xorshift generator, so a sandbox, its verdict and the
reference solution are byte-identical on every machine and need no model, runner or host. ``setup`` writes a sandbox, ``verify``
judges one, ``describe`` prints the sizes, ``selftest`` proves the generator and verifier (unsolved fails, reference passes,
tampering and stray files fail).
"""

from __future__ import annotations

import argparse
import ast
import json
import subprocess
import sys
import tempfile
from pathlib import Path

SLUG = "helper-composition"
FUNCTIONS_PER_MODULE = 10
MODULES_PER_SCALE = 4
TARGET_COUNT = 3
GRID = range(-4, 5)

VERBS = ("scale", "shift", "blend", "fold", "wrap", "mix", "clip", "twist", "pack", "slide", "merge", "split",
         "lift", "drop", "swap", "bend", "stir", "press", "rotate", "trim", "weigh", "round", "carry", "sort")
NOUNS = ("ledger", "badge", "anchor", "ribbon", "socket", "lantern", "pillar", "kettle", "marker", "fabric", "garden", "harbor",
         "island", "jacket", "keypad", "ladder", "magnet", "needle", "orchard", "paddle", "quarry", "rocket", "saddle", "tunnel")
COLORS = ("amber", "birch", "cobalt", "dune", "ember", "fjord", "grove", "hazel")


class Rng:
    """xorshift64*: the only source of variation, so output never depends on the interpreter's random module."""

    def __init__(self, seed: int) -> None:
        self.state = (seed * 0x9E3779B97F4A7C15 + 0x1234567) & 0xFFFFFFFFFFFFFFFF or 1

    def next(self, bound: int) -> int:
        x = self.state
        x ^= x >> 12
        x ^= (x << 25) & 0xFFFFFFFFFFFFFFFF
        x ^= x >> 27
        self.state = x
        return ((x * 0x2545F4914F6CDD1D) & 0xFFFFFFFFFFFFFFFF) % bound


def module_count(scale: int) -> int:
    return MODULES_PER_SCALE * scale


def module_name(index: int) -> str:
    return f"m{index:03d}"


def layout_modules(scale: int, layout: str) -> list[int]:
    """Module index of each target: spread across the tree, or all in one module (the single-file concurrency shape)."""
    count = module_count(scale)
    if layout == "shared":
        return [count // 2] * TARGET_COUNT
    if layout == "spread":
        return [0, count // 2, count - 1] if count >= 3 else list(range(TARGET_COUNT))
    raise ValueError(f"layout must be 'spread' or 'shared', not {layout!r}")


def helper_source(name: str, rng: Rng) -> str:
    a, b, c, m, s = rng.next(97) + 3, rng.next(89) + 2, rng.next(61), rng.next(9000) + 1000, rng.next(5) + 1
    form = rng.next(3)
    verb, noun, color = name.split("_")
    head = f'def {name}(x: int, y: int) -> int:\n    """{verb.capitalize()} the {noun} of x and y ({color} variant)."""\n'
    notes = f"    # Step one combines the inputs; step two wraps the result into 0..{m - 1}.\n    # The constants below are fixed for the {color} variant and are not configurable.\n"
    if form == 0:
        body = f"    t = x * {a} + y * {b} + {c}\n    t = t % {m}\n    return t\n"
    elif form == 1:
        body = f"    t = x ^ (y << {s})\n    t = (t * {a} + {c}) % {m}\n    return t\n"
    else:
        body = f"    t = x - y if x > y else y - x\n    t = (t * {a} + {b}) % {m}\n    return t\n"
    return head + notes + body


def generate(scale: int, seed: int, layout: str = "spread") -> dict:
    """The whole fixture: ``files`` (name -> text, stubs in place), the ``targets`` and the reference ``solutions``."""
    if scale < 1:
        raise ValueError("scale must be at least 1")
    rng = Rng(seed)
    count = module_count(scale)
    needed = count * FUNCTIONS_PER_MODULE + TARGET_COUNT
    pool = [f"{v}_{n}_{c}" for v in VERBS for n in NOUNS for c in COLORS]
    if needed > len(pool):
        raise ValueError(f"scale {scale} needs {needed} names, at most {len(pool)} exist")
    for i in range(len(pool) - 1, 0, -1):  # Fisher-Yates
        j = rng.next(i + 1)
        pool[i], pool[j] = pool[j], pool[i]
    helper_names = [pool[i * FUNCTIONS_PER_MODULE:(i + 1) * FUNCTIONS_PER_MODULE] for i in range(count)]
    target_names = pool[count * FUNCTIONS_PER_MODULE:needed]
    target_modules = layout_modules(scale, layout)
    owner = {name: i for i, names in enumerate(helper_names) for name in names}

    targets = []
    for k, (name, home) in enumerate(zip(target_names, target_modules)):
        others = [i for i in range(count) if i != home]
        picks = []
        for _ in range(4):
            module = others[rng.next(len(others))]
            picks.append(helper_names[module][rng.next(FUNCTIONS_PER_MODULE)])
        a, b, c, d = picks
        const = rng.next(7) + 1
        expression = f"{a}({b}(x, y), y) + {c}(x, {const}) - {d}(y, x)"
        targets.append({"name": name, "module": module_name(home), "file": f"{module_name(home)}.py", "helpers": picks,
                        "expression": expression, "id": k})

    files: dict[str, str] = {}
    for i in range(count):
        parts = [f'"""Module {module_name(i)}: {FUNCTIONS_PER_MODULE} small arithmetic helpers."""\n\nfrom __future__ import annotations\n']
        for name in helper_names[i]:
            parts.append(helper_source(name, rng))
        for target in targets:
            if target["module"] == module_name(i):
                parts.append(f'def {target["name"]}(x: int, y: int) -> int:\n    """Specified in design.md, section Targets."""\n    raise NotImplementedError("{target["name"]}")\n')
        files[f"{module_name(i)}.py"] = "\n\n".join(parts)

    design = ["# Design", "", "Each module holds small arithmetic helpers `h(x, y) -> int`. Three workers each implement one target in the modules named below.", "",
              "## Targets", ""]
    for target in targets:
        design += [f"### `{target['name']}(x, y)` in `{target['file']}`", "",
                   f"Return `{target['expression']}`.", "",
                   "Import the helpers inside the function body: nothing outside the target's definition may change.", ""]
    design += ["## Modules", ""]
    for i in range(count):
        design += [f"### {module_name(i)}", "", f"Helpers: {', '.join(f'`{n}`' for n in helper_names[i])}.", ""]
    files["design.md"] = "\n".join(design)

    table = {name: module_name(i) for name, i in owner.items()}
    cases = ",\n    ".join(f'("{t["module"]}", "{t["name"]}", "{t["expression"]}")' for t in targets)
    files["test_scale.py"] = (
        "import importlib\nimport unittest\n\n"
        f"HELPERS = {json.dumps(table, sort_keys=True)}\n"
        f"CASES = [\n    {cases},\n]\n"
        f"GRID = range({GRID.start}, {GRID.stop})\n\n\n"
        "def helper(name):\n    return getattr(importlib.import_module(HELPERS[name]), name)\n\n\n"
        "class TestTargets(unittest.TestCase):\n"
        "    def test_targets(self):\n"
        "        for module, name, expression in CASES:\n"
        "            target = getattr(importlib.import_module(module), name)\n"
        "            scope = {n: helper(n) for n in HELPERS}\n"
        "            for x in GRID:\n"
        "                for y in GRID:\n"
        "                    self.assertEqual(target(x, y), eval(expression, scope, {'x': x, 'y': y}), (name, x, y))\n\n\n"
        "if __name__ == '__main__':\n    unittest.main()\n")

    solutions = {}
    for target in targets:
        used = sorted(set(target["helpers"]))
        imports = "".join(f"    from {table[n]} import {n}\n" for n in used)
        solutions[target["name"]] = (
            f'def {target["name"]}(x: int, y: int) -> int:\n    """Specified in design.md, section Targets."""\n{imports}'
            f'    return {target["expression"]}\n')
    return {"files": files, "targets": targets, "solutions": solutions}


def instance_name(scale: int, seed: int, layout: str) -> str:
    return f"{SLUG}+scale{scale}-{layout}-seed{seed}"


def fixture_sha256(scale: int, seed: int, layout: str = "spread") -> str:
    """Content identity of the generated sandbox, by the same rule as every other scenario (fixture_identity)."""
    import fixture_identity
    return fixture_identity.files_sha256(generate(scale, seed, layout)["files"])


def scenario_id(scale: int, seed: int, layout: str = "spread") -> str:
    """Unique provenance id: the meaningful instance name plus the first 12 hex digits of the content hash."""
    return f"{instance_name(scale, seed, layout)}@{fixture_sha256(scale, seed, layout)[:12]}"


def definition_span(source: str, name: str) -> tuple[int, int]:
    for node in ast.parse(source).body:
        if isinstance(node, ast.FunctionDef) and node.name == name:
            return node.lineno - 1, node.end_lineno
    raise ValueError(f"missing definition: {name}")


def erase_targets(source: str, names: list[str]) -> list[str]:
    """The text outside the assigned definitions, with each one replaced by its name."""
    lines = source.splitlines(keepends=True)
    for start, end, name in sorted((*definition_span(source, n), n) for n in names)[::-1]:
        lines[start:end] = [name]
    return lines


def setup_sandbox(out_dir: Path, scale: int, seed: int, layout: str = "spread") -> Path:
    out_dir.mkdir(parents=True, exist_ok=False)
    for name, text in generate(scale, seed, layout)["files"].items():
        (out_dir / name).write_text(text, encoding="utf-8", newline="\n")
    return out_dir


def verify_sandbox(root: Path, scale: int, seed: int, layout: str = "spread") -> tuple[bool, dict]:
    fixture = generate(scale, seed, layout)
    errors, stray = [], []
    per_file: dict[str, list[str]] = {}
    for target in fixture["targets"]:
        per_file.setdefault(target["file"], []).append(target["name"])
    for name, original in fixture["files"].items():
        path = root / name
        if not path.is_file():
            errors.append(f"missing: {name}")
            continue
        text = path.read_text(encoding="utf-8")
        if name in per_file:
            try:
                same = erase_targets(text, per_file[name]) == erase_targets(original, per_file[name])
            except (SyntaxError, ValueError) as exc:
                same, _ = False, errors.append(f"{name}: {exc}")
            if not same:
                errors.append(f"changed outside the assigned definitions: {name}")
        elif text != original:
            errors.append(f"changed: {name}")
    stray = sorted(p.name for p in root.iterdir() if p.name not in fixture["files"] and p.name not in ("__pycache__", ".sub0canvas-lock", "verdict.json"))
    run = subprocess.run([sys.executable, "-B", "-m", "unittest", "-v", "test_scale"], cwd=root, capture_output=True, text=True, timeout=120, check=False)
    tests_passed = run.returncode == 0
    verdict = {"scenario": scenario_id(scale, seed, layout), "scale": scale, "seed": seed, "layout": layout, "passed": tests_passed and not errors and not stray,
               "testsPassed": tests_passed, "integrityErrors": errors, "strayFiles": stray, "testOutput": (run.stdout + run.stderr)[-1500:]}
    return verdict["passed"], verdict


def describe(scale: int, seed: int, layout: str = "spread") -> dict:
    """Sizes, and the least a worker must read: its target stub, its design entry, and the signatures of the helpers it calls."""
    fixture = generate(scale, seed, layout)
    files = fixture["files"]
    total = sum(len(t.encode()) for t in files.values())
    code = sum(len(t.encode()) for n, t in files.items() if n.endswith(".py") and n != "test_scale.py")
    design = len(files["design.md"].encode())
    minimal = []
    for target in fixture["targets"]:
        stub = fixture["solutions"][target["name"]]
        signatures = sum(len(f"def {h}(x: int, y: int) -> int:\n".encode()) for h in set(target["helpers"]))
        minimal.append(len(stub.encode()) + len(target["expression"]) + 200 + signatures)
    return {"scale": scale, "modules": module_count(scale), "files": len(files), "code_lines": sum(t.count("\n") for n, t in files.items() if n.endswith(".py") and n != "test_scale.py"),
            "code_bytes": code, "design_bytes": design, "total_bytes": total, "approx_tokens": total // 4,
            "min_read_bytes_per_worker": max(minimal), "headroom_x": round(total / max(minimal), 1)}


def render_assignment(root: Path, target: dict, *, include_workspace: bool = True) -> str:
    where = f"In workspace {root}, implement" if include_workspace else "Implement"
    return (
        f"You are one of {TARGET_COUNT} concurrent workers on a small arithmetic library. {where} only `{target['name']}` in {target['file']} "
        "according to the Targets section of design.md, preserving all other code. Other workers are editing their own targets. "
        "Import helpers inside your function body, because nothing outside your definition may change. "
        "Do not modify other targets, test_scale.py or design.md. Do not run tests while other workers are active. Work yourself without delegation. "
        "Do not inspect the reference harness or the other arm. ")


def selftest() -> int:
    failures = []

    def check(ok: bool, what: str) -> None:
        if not ok:
            failures.append(what)

    check(generate(2, 7) == generate(2, 7), "generation is not deterministic")
    check(scenario_id(2, 7) == scenario_id(2, 7) and scenario_id(2, 7) != scenario_id(2, 8) and scenario_id(2, 7) != scenario_id(3, 7), "scenario ids do not identify fixtures")
    check(generate(2, 7)["files"] != generate(2, 8)["files"], "the seed does not change the fixture")
    sizes = [describe(s, 1)["total_bytes"] for s in (1, 2, 4, 8)]
    check(all(a < b for a, b in zip(sizes, sizes[1:])) and sizes[-1] > 6 * sizes[0], f"size does not scale: {sizes}")
    check(len({t["name"] for t in generate(4, 1)["targets"]}) == TARGET_COUNT, "target names collide")
    for layout in ("spread", "shared"):
        for scale in (1, 3):
            with tempfile.TemporaryDirectory() as tmp:
                root = setup_sandbox(Path(tmp) / "s", scale, 11, layout)
                ok, verdict = verify_sandbox(root, scale, 11, layout)
                check(not ok and not verdict["testsPassed"], f"{layout} {scale}: an unsolved sandbox passed")
                fixture = generate(scale, 11, layout)
                for target in fixture["targets"]:
                    path = root / target["file"]
                    text = path.read_text(encoding="utf-8")
                    start, end = definition_span(text, target["name"])
                    lines = text.splitlines(keepends=True)
                    lines[start:end] = [fixture["solutions"][target["name"]]]
                    path.write_text("".join(lines), encoding="utf-8", newline="\n")
                ok, verdict = verify_sandbox(root, scale, 11, layout)
                check(ok, f"{layout} {scale}: the reference solution failed: {verdict['integrityErrors']} {verdict['testOutput'][-300:]}")
                (root / "stray.txt").write_text("x")
                check(not verify_sandbox(root, scale, 11, layout)[0], f"{layout} {scale}: a stray file passed")
                (root / "stray.txt").unlink()
                other = next(n for n in fixture["files"] if n.endswith(".py") and n != "test_scale.py" and n not in {t["file"] for t in fixture["targets"]})
                (root / other).write_text((root / other).read_text(encoding="utf-8") + "\n# edit\n", encoding="utf-8")
                check(not verify_sandbox(root, scale, 11, layout)[0], f"{layout} {scale}: an edit to an unassigned module passed")
    for f in failures:
        print("FAIL", f)
    print("helper-composition SELFTEST " + ("FAILED" if failures else "OK: deterministic, scales, unsolved fails, reference passes, tampering and strays fail"))
    return 1 if failures else 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    for name in ("setup", "verify", "describe", "id"):
        sub = commands.add_parser(name)
        sub.add_argument("--scale", type=int, required=True)
        sub.add_argument("--seed", type=int, default=1)
        sub.add_argument("--layout", choices=("spread", "shared"), default="spread")
        if name not in ("describe", "id"):
            sub.add_argument("--dir", type=Path, required=True)
    commands.add_parser("selftest")
    args = parser.parse_args()
    if args.command == "selftest":
        return selftest()
    if args.command == "id":
        print(scenario_id(args.scale, args.seed, args.layout))
        return 0
    if args.command == "describe":
        print(json.dumps(describe(args.scale, args.seed, args.layout), indent=2))
        return 0
    if args.command == "setup":
        print(setup_sandbox(args.dir, args.scale, args.seed, args.layout))
        return 0
    ok, verdict = verify_sandbox(args.dir, args.scale, args.seed, args.layout)
    print(json.dumps(verdict, indent=2))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
