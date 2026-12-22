#!/usr/bin/env python3
"""Does the plan reviewer find the faults we know a plan has? Run before and after a change to its prompt or settings.

  review_bench.py run --url http://127.0.0.1:8095/v1 --model NAME --out DIR [--trials 4] [--system FILE] [--no-think] [--temperature 0.2]
      sends each review/<case>.input.txt with the reviewer prompt to the model (this spends tokens), keeps the replies in DIR, then scores them
  review_bench.py score DIR      scores kept replies; sends nothing

A fault counts as found when a FINDING line of a reply matches its pattern in review/<case>.faults.json. The patterns are a screen: read the replies before
drawing a conclusion. A case is taken from a real plan, so it shows what a prompt can find, not how it does on a plan it was never tuned on. Stdlib only."""
import argparse
import json
import pathlib
import re
import urllib.request

HERE = pathlib.Path(__file__).resolve().parent
CASES = HERE / "review"
PROMPT = HERE.parents[1] / "registry" / "prompts" / "reviewer" / "plan-review-system.md"


def score(out):
    for faults_file in sorted(CASES.glob("*.faults.json")):
        case = faults_file.name.removesuffix(".faults.json")
        faults = json.loads(faults_file.read_text())["faults"]
        seen, rows = set(), []
        for reply in sorted(out.glob(case + "-*.txt")):
            lines = [x for x in reply.read_text(errors="replace").splitlines() if x.lstrip().startswith("FINDING")]
            found = {name for name, pattern in faults.items() if any(re.search(pattern, x, re.I) for x in lines)}
            seen |= found
            rows.append(len(found))
            print(f"{reply.name}: {len(found)}/{len(faults)} of {len(lines)} findings  missed: {', '.join(sorted(set(faults) - found)) or '-'}")
        if rows:
            print(f"{case}: mean {sum(rows) / len(rows):.1f}/{len(faults)}, any trial {len(seen)}/{len(faults)}")


def run(a):
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    system = pathlib.Path(a.system).read_text()
    for case in sorted(CASES.glob("*.input.txt")):
        for trial in range(1, a.trials + 1):
            body = {"model": a.model, "messages": [{"role": "system", "content": system}, {"role": "user", "content": case.read_text()}], "max_tokens": 48000,
                    "temperature": a.temperature, "chat_template_kwargs": {"enable_thinking": not a.no_think}}
            request = urllib.request.Request(a.url.rstrip("/") + "/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json"})
            with urllib.request.urlopen(request, timeout=1800) as reply:
                text = json.loads(reply.read())["choices"][0]["message"].get("content") or ""
            (out / f"{case.name.removesuffix('.input.txt')}-{trial}.txt").write_text(text)
    score(out)


def main():
    p = argparse.ArgumentParser()
    sub = p.add_subparsers(dest="verb", required=True)
    r = sub.add_parser("run")
    r.add_argument("--url", required=True)
    r.add_argument("--model", required=True)
    r.add_argument("--out", required=True)
    r.add_argument("--trials", type=int, default=4)
    r.add_argument("--system", default=str(PROMPT))
    r.add_argument("--temperature", type=float, default=0.2)
    r.add_argument("--no-think", action="store_true")
    s = sub.add_parser("score")
    s.add_argument("dir")
    a = p.parse_args()
    score(pathlib.Path(a.dir)) if a.verb == "score" else run(a)


if __name__ == "__main__":
    main()
