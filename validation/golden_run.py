#!/usr/bin/env python3
"""A run written by the real C++ writer, for the Python tools and their tests to read (docs/sessions/harness-resilience-2026-12-24.md, step 3).

tests/data/golden-run/ holds what the README's mock run writes (test_readme), laid out as a recorded run is (`<run>/home` the squad's home,
`<run>/sandbox` the first workflow's directory), cut to the files a Python reader reads, with every absolute path replaced. The tools'
tests read it instead of folders they build by hand, so a reader and the writer cannot drift apart unseen (rows 197, 205, 206).

    golden_run.py check  HOME_FILE   compare the run whose home test_readme named in HOME_FILE with the golden, by structure: the same files,
                                     and in each JSON or NDJSON file the same fields (values, times and ids may differ); exit 1 on drift
    golden_run.py update HOME_FILE   write that run as the new golden (after a change to what the writer writes; review the diff)
"""
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
GOLDEN = ROOT / "tests" / "data" / "golden-run"
PRIVATE = re.compile(r"/home/|/mnt/|/Users/|/tmp/|[\w.+-]+@[\w-]+\.[A-Za-z]{2,}")
ID = re.compile(r"\b[0-9a-f]{40}\b")

# What a reader reads, relative to the home and to the workflow's directory. Nothing else is kept: a product build, the kits' copies and the
# gate's observation cache (named by a hash of the kits) would make the golden change with every kit edit.
HOME_FILES = ("state/journal/*.ndjson", "state/run-info.json", "state/jobs/*/run-*/model-calls.ndjson")
SANDBOX_FILES = ("plan.json", "report.md", "deliverables.json", "store/segments/*.ndjson", "nodes/*/accepted.json", "nodes/*/accepted.files",
                 "nodes/*/pass-*/*.json", "nodes/*/pass-*/*.txt", "nodes/*/pass-*/*.md", "nodes/*/pass-*/*.ndjson", "nodes/*/pass-*/out/**/*")


def selected(home):
    """(relative path in the golden, source file) for every file a reader reads."""
    sandbox = home / "state" / "workflows" / "w-000001"
    for root, patterns, prefix in ((home, HOME_FILES, "home"), (sandbox, SANDBOX_FILES, "sandbox")):
        for pattern in patterns:
            for path in sorted(root.glob(pattern)):
                if path.is_file():
                    yield f"{prefix}/{path.relative_to(root).as_posix()}", path
    for record in sorted(sandbox.glob("nodes/*/accepted.files")):   # the stored bodies the accepted files name
        for line in record.read_text().splitlines():
            identity = line.split("\t", 1)[0]
            body = sandbox / "store" / ".bodies" / identity
            if body.is_file():
                yield f"sandbox/store/.bodies/{identity}", body
    for segment in sorted(sandbox.glob("store/segments/record-*.ndjson")):   # and those the recorded artefacts name (run_artefacts.hpp)
        for identity in ID.findall(segment.read_text()):
            body = sandbox / "store" / ".bodies" / identity
            if body.is_file():
                yield f"sandbox/store/.bodies/{identity}", body


def export(home, out):
    """Copy the selected files of the run at `home` to `out`, every absolute path replaced; returns the files that still name a private path."""
    home = home.resolve()
    exe = None
    try:
        exe = pathlib.Path(json.loads((home / "state" / "run-info.json").read_text())["exe"]).parent
    except (OSError, ValueError, KeyError):
        pass
    places = [(str(home / "state" / "workflows" / "w-000001"), "<sandbox>"), (str(home), "<home>"), (str(ROOT), "<source>")]
    if exe:
        places.append((str(exe), "<build>"))
    places.sort(key=lambda place: -len(place[0]))   # the deepest first: a test's home is inside the build directory
    private = []
    for name, source in dict(selected(home)).items():
        target = out / name
        target.parent.mkdir(parents=True, exist_ok=True)
        text = source.read_text(errors="replace")
        for place, word in places:
            text = text.replace(place, word)
        if PRIVATE.search(text):
            private.append(name)
        target.write_text(text)
    return private


def shape(value, at=""):
    """The field paths of a JSON value: `a`, `a.b`, `a[].c`. Values are left out."""
    if isinstance(value, dict):
        out = set()
        for key, inner in value.items():
            out.add(at + key)
            out |= shape(inner, at + key + ".")
        return out
    if isinstance(value, list):
        out = set()
        for inner in value:
            out |= shape(inner, at.rstrip(".") + "[].")
        return out
    return set()


def structure(path):
    """What a file's structure is: for JSON its field paths; for NDJSON the field paths of each kind of record; otherwise nothing but that it is there."""
    if path.suffix == ".json":
        try:
            return shape(json.loads(path.read_text()))
        except ValueError:
            return {"<not json>"}
    if path.suffix == ".ndjson":
        out = set()
        for line in path.read_text().splitlines():
            try:
                record = json.loads(line)
            except ValueError:
                out.add("<not json>")
                continue
            kind = record.get("type") or record.get("kind") or record.get("schema") or "" if isinstance(record, dict) else ""
            out |= {f"{kind}: {field}" for field in shape(record)}
        return out
    return set()


def files(run):
    """Relative file names, content ids written as <id> (a body is named by its content) and numbered where that makes two alike, mapped to the file."""
    out = {}
    for p in sorted(run.rglob("*")):
        if p.is_file():
            name = ID.sub("<id>", p.relative_to(run).as_posix())
            n = sum(1 for k in out if k == name or k.startswith(name + "#"))
            out[name if n == 0 else f"{name}#{n + 1}"] = p
    return out


def drift(fresh, golden):
    """How `fresh` differs from `golden` in structure, one line each; empty when they agree."""
    mine, theirs = files(fresh), files(golden)
    out = [f"new file: {name}" for name in sorted(set(mine) - set(theirs))]
    out += [f"file gone: {name}" for name in sorted(set(theirs) - set(mine))]
    for name in sorted(set(mine) & set(theirs)):
        now, before = structure(mine[name]), structure(theirs[name])
        out += [f"{name}: new field {f}" for f in sorted(now - before)] + [f"{name}: field gone {f}" for f in sorted(before - now)]
    return out


def record_faults(home):
    """What `project check-record` says of the run just written, asked of the build that wrote it; "" when its files and its record agree."""
    exe = json.loads((home / "state" / "run-info.json").read_text())["exe"]
    done = subprocess.run([exe, "project", "check-record", str(home / "state" / "workflows" / "w-000001")], capture_output=True, text=True, timeout=30,
                          env=dict(os.environ, SUB0SQUAD_HOME=str(home)))
    return "" if done.returncode == 0 else done.stdout + done.stderr


def home_of(home_file):
    return pathlib.Path(pathlib.Path(home_file).read_text().strip())


def main(argv):
    if len(argv) != 2 or argv[0] not in ("check", "update"):
        print(__doc__, file=sys.stderr)
        return 2
    home = home_of(argv[1])
    if disagreement := record_faults(home):
        print("golden run: the run's files and its record disagree:\n" + disagreement, file=sys.stderr)
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        fresh = pathlib.Path(tmp) / "run"
        private = export(home, fresh)
        if private:
            print("golden run: these files name a private path or address:\n  " + "\n  ".join(private), file=sys.stderr)
            return 1
        if argv[0] == "update":
            shutil.rmtree(GOLDEN, ignore_errors=True)
            shutil.copytree(fresh, GOLDEN)
            print(f"golden run: {len(files(GOLDEN))} files written to {GOLDEN.relative_to(ROOT)}")
            return 0
        found = drift(fresh, GOLDEN)
    if found:
        print("golden run: what the writer writes no longer matches tests/data/golden-run (the Python readers are tested on it):\n  " + "\n  ".join(found) +
              "\nIf the change is meant, update every reader, then: python3 validation/golden_run.py update " + argv[1], file=sys.stderr)
        return 1
    print("golden run: the writer's run matches tests/data/golden-run")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
