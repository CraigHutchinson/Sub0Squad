#!/usr/bin/env python3
"""Does the plan reviewer find the faults we know a plan has? Run before and after a change to its prompt or settings.

  review_bench.py run --url http://127.0.0.1:8095/v1 --model NAME --out DIR [--trials 4] [--system FILE] [--no-think] [--temperature 0.2]
      sends each review/<case>.input.txt with the reviewer prompt to the model (this spends tokens), keeps the replies in DIR, then scores them
      with --parts DIR a case is asked as the requests DIR/<case>.part*.input.txt, whose replies are joined and scored as one: the way a plan is reviewed in parts
  review_bench.py score DIR      scores kept replies; sends nothing

A fault counts as found when a FINDING line of a reply matches its pattern in review/<case>.faults.json. The patterns are a screen: read the replies before
drawing a conclusion. A case is taken from a real plan, so it shows what a prompt can find, not how it does on a plan it was never tuned on. Stdlib only.

An A/B of the price step (`step=` of an engine profile): are smaller parts as good a review? The kept case is about 80,000 tokens, so a lower step stands in:
  out/build/dev/review_parts validation/plan_bench/review/combat-1.input.txt "plan=http://127.0.0.1:1/v1,model=M,ctx=200000,step=60000,cpt=2.6" /tmp/parts
  review_bench.py run --url URL --model M --out /tmp/a                      (one request, as without a step)
  review_bench.py run --url URL --model M --out /tmp/b --parts /tmp/parts   (its parts)
and compare the means of the faults found, and the tokens each trial printed."""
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


def ask(a, system, content):
    body = {"model": a.model, "messages": [{"role": "system", "content": system}, {"role": "user", "content": content}], "max_tokens": 48000,
            "temperature": a.temperature, "chat_template_kwargs": {"enable_thinking": not a.no_think}}
    request = urllib.request.Request(a.url.rstrip("/") + "/chat/completions", json.dumps(body).encode(), {"Content-Type": "application/json"})
    with urllib.request.urlopen(request, timeout=1800) as reply:
        said = json.loads(reply.read())
    usage = said.get("usage") or {}
    return said["choices"][0]["message"].get("content") or "", (usage.get("prompt_tokens") or 0, usage.get("completion_tokens") or 0)


def requests_of(case, parts):
    if not parts:
        return [case]
    found = sorted(pathlib.Path(parts).glob(case.name.removesuffix(".input.txt") + ".part*.input.txt"))
    if not found:
        raise SystemExit(f"no parts of {case.name} in {parts}")
    return found


def run(a):
    out = pathlib.Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    system = pathlib.Path(a.system).read_text()
    for case in sorted(CASES.glob("*.input.txt")):
        for trial in range(1, a.trials + 1):
            replies = [ask(a, system, one.read_text()) for one in requests_of(case, a.parts)]
            name = f"{case.name.removesuffix('.input.txt')}-{trial}.txt"
            (out / name).write_text("\n".join(text for text, _ in replies))
            print(f"{name}: " + ", ".join(f"{given} in {made} out" for _, (given, made) in replies))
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
    r.add_argument("--parts", default="")
    s = sub.add_parser("score")
    s.add_argument("dir")
    a = p.parse_args()
    score(pathlib.Path(a.dir)) if a.verb == "score" else run(a)


if __name__ == "__main__":
    main()
