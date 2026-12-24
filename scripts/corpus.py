#!/usr/bin/env python3
"""Gather the work recorded runs accepted into tests/data/corpus/, the corpus every refusing rule of the gate and the plan checks must accept.

    python3 scripts/corpus.py out/proving/e2e/calc-haiku-5 [more run dirs ...]
    python3 scripts/corpus.py out/proving/e2e/calc-haiku-4 --also test-app-page/pass-9

`--also NODE/pass-N` adds a pass a rule refused and the interventions catalogue judged correct (calc-haiku-4's test-app-page, row 213): a rule that
refused correct work once must not refuse it again.

For each run: its `plan.json` and every file each node accepted (`nodes/<id>/accepted.json`, read from the accepted pass), under
tests/data/corpus/<run name>/. The corpus is public: a file that names a home or mount path or an e-mail address is not copied, and the script says so.
Accepted work that a rule rightly refuses (the run accepted it in error) is listed in tests/data/corpus/refused.tsv with the interventions row that
says why; `test_kit` checks it is refused, and everything else is accepted.
"""
import argparse
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
CORPUS = ROOT / "tests" / "data" / "corpus"
PRIVATE = re.compile(r"/home/|/mnt/|/Users/|[A-Za-z]:\\\\Users|[\w.+-]+@[\w-]+\.[A-Za-z]{2,}")


def gather(run: pathlib.Path, also: list[str]) -> int:
    sandbox = run / "sandbox"
    plan = sandbox / "plan.json"
    if not plan.is_file():
        print(f"corpus: {run} has no sandbox/plan.json", file=sys.stderr)
        return 1
    out = CORPUS / run.name
    texts = {"plan.json": plan.read_text(encoding="utf-8")}
    for node in sorted((sandbox / "nodes").iterdir()):
        accepted = node / "accepted.json"
        if not accepted.is_file():
            continue
        record = json.loads(accepted.read_text(encoding="utf-8"))
        for entry in record["files"]:
            texts[entry["path"]] = (node / f"pass-{record['attempt']}" / "out" / entry["path"]).read_text(encoding="utf-8")
    for extra in also:
        files = sandbox / "nodes" / extra / "out"
        for path in sorted(p for p in files.rglob("*") if p.is_file()):
            texts[path.relative_to(files).as_posix()] = path.read_text(encoding="utf-8")
    failed = 0
    for path, text in texts.items():
        if PRIVATE.search(text):
            print(f"corpus: {run.name}/{path} names a private path or address: left out", file=sys.stderr)
            failed = 1
            continue
        target = out / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")
    print(f"corpus: {run.name}: {len(texts)} files")
    return failed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("runs", nargs="+", type=pathlib.Path, help="recorded run directories (each holds sandbox/)")
    parser.add_argument("--also", action="append", default=[], metavar="NODE/pass-N", help="a refused pass judged correct (one run only)")
    args = parser.parse_args()
    if args.also and len(args.runs) != 1:
        parser.error("--also names a pass of one run")
    return max(gather(run, args.also) for run in args.runs)


if __name__ == "__main__":
    sys.exit(main())
