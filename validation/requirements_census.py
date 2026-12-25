#!/usr/bin/env python3
"""Census of a run's requirement lines: where each came from, and which binding lines go against what is fixed (the request, the kit).

  requirements_census.py RUN_DIR [RUN_DIR ...] [--json] [--lines]   RUN_DIR holds `home/state` (the journal) and `sandbox/design-brief.md`
  requirements_census.py selftest

Phase 0 of docs/sessions/requirements-layer-2026-12-24.md: no harness change, no model. It reads the request the run was given (the journal's
`workflowSubmitted`), the kit the brief names (`registry/kits/<kit>/kit.json`) and the design brief the run left, and sorts its lines.

Obligation lines (`R<n>` under `## Obligations`), by origin, judged mechanically:
  quoted       the line carries `[from: "..."]` and the quote occurs word for word in the request (the design's test; no run has it yet)
  request      no quote, but a run of 3 or more words shared with the request, and at least COVER of the line's content words are words of the
               request: a paraphrase of the request, which the quote rule would let the framer quote
  mixed        a shared run of 3 or more words, but under COVER: request words with an addition; the design says such a line is split
  paraphrase   no shared run of 3 words, but at least COVER of its content words are words of the request ("two number input fields")
  unanchored   no shared run of 3 words and under COVER: an inference, or a decomposition of a request clause in other words ("pressing minus
               shows the first input minus the second"); telling those apart is a judgement the session document records
  marked       the line says `(proposed` (also an unnumbered `- (proposed) ...` bullet); counted across the classes. The `guess` column is the
               unanchored lines that are not marked; unmarked `mixed` lines are reported beside it
  prose-ack    the line admits in prose that it goes beyond the request ("beyond the request", "not an extra feature"): a reader of text sees
               it, a reader of the marker does not
  serving      the line asserts how the page is opened (from disk, `file://`, no server): a claim the request never makes, contested in six runs

Binding lines: the `## Errata` (older runs), `## Overrides`, `## Decisions (binding ...)` and `## Design Polish` blocks the plan review and the design polish appended. Each
is checked against fixed items, on its prescribing part only (the text after `Fix:`, `correction:` or `amend`, else the whole line):
  kit-module   prescribes classic scripts, no export, CommonJS or `node:vm` globals where the kit's deliverable is plain ES modules
  kit-runner   prescribes a test runner other than the kit's `node --test`
  kit-deps     prescribes a third-party library, a CDN or npm where the kit has none (a negated mention, "no CDN", is not one)
  kit-server   prescribes a server-side component where the kit cannot run one
  req-literal  quotes a string close to one the request quotes but not the same (`Cannot divide by zero` for 'cannot divide by zero')
  req-drop     amends an `R<n>` that carries a run of request words, and the amended text has that run with one word replaced (full-1: "two
               number inputs" to "two text inputs"); a rewrite of the rest of the line is not one
  req-input    prescribes text inputs where the request says number inputs: a literal reading, and whether `type="text"` with a decimal
               keyboard still meets "number inputs" is a judgement; reported, never summed with the mechanical classes
The same kit and request checks run over the obligation lines too (an obligation is binding today: nothing reads `(proposed`).

What is judged and what is not: `quoted` is exact. `request`, `paraphrase`, `mixed` and `unanchored` rest on two parameters, the run length 3 and COVER, and
the script reports the counts at COVER 0.5, 0.6 and 0.7 so a reader sees how much rests on the threshold. The kit and request checks are
patterns over prescribing text: a hit is a line to read, and the session document records which hits a reader confirmed.

Reads files only. Standard library only."""
import collections
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent
RUN = 3
COVER = 0.6
COVERS = (0.5, 0.6, 0.7)

STOP = set("""a an the and or of to in on for with from by at as is are be been it its this that these those each every both either one's
which who whom what when where while than then so such into onto over under via per not no nor any all only also just there their they them
he she we you your our his her if else but do does did can could may might must shall should will would has have had was were being own""".split())

PROPOSED = re.compile(r"\(proposed", re.I)
PROSE_ACK = re.compile(r"beyond the request|not (?:an )?extra feature|not in the request|added beyond|outside the request|not asked", re.I)
SERVING = re.compile(r"opens? (?:directly )?from (?:the )?disk|file://|no server|without a server|offline from the filesystem|"
                     r"double-click|served (?:over|via)|must be served", re.I)
FROM_QUOTE = re.compile(r"\[from:\s*\"([^\"]+)\"\]")
OBLIGATION = re.compile(r"^\s*(?:(?:[-*]|\d+\.)\s*)?(?:\*\*)?(R\d+)\b\.?(?:\*\*)?(.*)$")
UNNUMBERED = re.compile(r"^\s*[-*]\s*(\(proposed.*)$", re.I)
PRESCRIBE = re.compile(r"(?:\bfix|\bcorrection)\s*:|\bamend\b", re.I)
AMEND_IDS = re.compile(r"\bamend\s+((?:R\d+(?:\s*(?:,|and|/)\s*)?)+)", re.I)
NEGATION = re.compile(r"\b(?:no|not|without|zero|never|nor|avoid|instead of)\b[^.;]{0,25}$", re.I)
QUOTED = re.compile(r"`([^`\n]{3,120})`|\"([^\"\n]{3,120})\"|(?<!\w)'([^'\n]{3,120})'(?!\w)")

KIT_MODULE = re.compile(r"classic script|no `?export`?\b|without `?export|module\.exports|commonjs|\brequire\(|runInNewContext|node:vm|"
                        r"reads? the globals|top-level function declarations", re.I)
KIT_MODULE_OK = re.compile(r"esm-only|es module only|only es module|drop(?:s|ping)? (?:the )?(?:commonjs|module\.exports|dual)", re.I)
KIT_RUNNER = re.compile(r"\bnode\s+(?!--test)[\w./-]*test[\w./-]*\.m?js\b|\bjest\b|\bmocha\b|\bvitest\b|\bjasmine\b", re.I)
KIT_DEPS = re.compile(r"\bcdn\b|\bnpm install\b|\bunpkg\b|\bjsdelivr\b|google fonts|\breact\b|\bvue\b|\bjquery\b|\blodash\b|\bbootstrap\b|"
                      r"\btailwind\b", re.I)
KIT_SERVER = re.compile(r"server-side|\bexpress\b|\bbackend\b|api endpoint", re.I)
REQ_INPUT = re.compile(r"type=[\"']?text[\"']?|\btype text\b|\btext inputs?\b", re.I)


def tokens(text):
    return re.findall(r"[a-z0-9]+(?:[-'][a-z0-9]+)*", text.lower())


def content(toks):
    return [t for t in toks if t not in STOP]


def shared_runs(line_toks, req_toks, n=RUN):
    """Spans of line_toks (as index sets) that occur in req_toks as runs of n or more consecutive tokens, and the runs themselves."""
    grams = {tuple(req_toks[i:i + n]) for i in range(len(req_toks) - n + 1)}
    covered, runs, i = set(), [], 0
    while i <= len(line_toks) - n:
        if tuple(line_toks[i:i + n]) in grams:
            j = i + n
            req_text = " " + " ".join(req_toks) + " "
            while j < len(line_toks) and (" " + " ".join(line_toks[i:j + 1]) + " ") in req_text:
                j += 1
            covered.update(range(i, j))
            runs.append(" ".join(line_toks[i:j]))
            i = j
        else:
            i += 1
    return covered, runs


def origin(text, request, cover=COVER):
    """The mechanical origin class of one obligation's text, with the shared runs and the coverage."""
    quote = FROM_QUOTE.search(text)
    if quote and quote.group(1) in request:
        return "quoted", [quote.group(1)], 1.0
    req_toks = tokens(request)
    line_toks = tokens(text)
    covered, runs = shared_runs(line_toks, req_toks)
    vocab = set(req_toks)
    words = content(line_toks)
    if not runs:
        share = (sum(1 for w in words if w in vocab) / len(words)) if words else 0.0
        return ("paraphrase" if share >= cover else "unanchored"), [], share
    share = sum(1 for k, t in enumerate(line_toks) if t not in STOP and (k in covered or t in vocab)) / max(1, len(words))
    return ("request" if share >= cover else "mixed"), runs, share


def prescribing(text, whole):
    """The part of a binding line that says what to do: after its last `Fix:`, `correction:` or `amend`, else all of it."""
    if whole:
        return text
    last = None
    for m in PRESCRIBE.finditer(text):
        last = m
    return text[last.start():] if last else text


def positive(pattern, text):
    """Matches of a pattern that are not negated by a word just before them."""
    hits = []
    for m in pattern.finditer(text):
        if not NEGATION.search(text[:m.start()]):
            hits.append(m.group(0))
    return hits


def request_literals(request):
    return [next(g for g in m.groups() if g) for m in QUOTED.finditer(request)]


def swapped(run, fix_toks):
    """Whether the amended text has the request run with exactly one of its words replaced ("two number inputs" to "two text inputs")."""
    want = run.split()
    if len(want) < RUN or (" " + run + " ") in (" " + " ".join(fix_toks) + " "):
        return False
    for i in range(len(fix_toks) - len(want) + 1):
        window = fix_toks[i:i + len(want)]
        same = [a == b for a, b in zip(window, want)]
        if same.count(False) == 1 and want[same.index(False)] not in STOP:
            return True
    return False


def literal_drift(text, literals):
    """Quoted strings in text near a request literal but not containing it exactly."""
    drift = []
    for m in QUOTED.finditer(text):
        s = next(g for g in m.groups() if g)
        if " " not in s.strip() or re.search(r"[={}()<>;]", s):
            continue  # an identifier such as `DIVIDE_BY_ZERO`, or code, not a sentence shown to the user
        for lit in literals:
            if lit in s:
                continue
            a, b = set(tokens(s)), set(tokens(lit))
            if b and len(a & b) / len(b) >= 0.6 and len(a) <= 2 * len(b) + 2:
                drift.append(s)
    return drift


def kit_rules(kit_id):
    """Which kit checks apply, from the kit's own fixed fields."""
    path = REPO / "registry" / "kits" / kit_id / "kit.json"
    try:
        kit = json.loads(path.read_text())
        for name in kit.get("parts", []):   # a part gives the fields its files need (the kit loader merges them the same way)
            fields = REPO / "registry" / "parts" / name / "part.json"
            kit.update(json.loads(fields.read_text()) if fields.is_file() else {})   # a part may only ship files
    except (OSError, ValueError):
        return {}
    style = (kit.get("deliverableStyle", "") + " " + kit.get("description", "")).lower()
    cannot = " ".join(kit.get("cannot", [])).lower()
    return {"kit-module": "es module" in style, "kit-runner": kit.get("runner") == "node-test",
            "kit-deps": "third-party" in cannot, "kit-server": "server-side" in cannot}


def conflicts(text, rules, literals, obligations, whole):
    part = prescribing(text, whole)
    out = []
    if rules.get("kit-module") and positive(KIT_MODULE, part) and not KIT_MODULE_OK.search(part):
        out.append("kit-module")
    if rules.get("kit-runner") and positive(KIT_RUNNER, part):
        out.append("kit-runner")
    if rules.get("kit-deps") and positive(KIT_DEPS, part):
        out.append("kit-deps")
    if rules.get("kit-server") and positive(KIT_SERVER, part):
        out.append("kit-server")
    if literal_drift(part, literals):
        out.append("req-literal")
    for group in AMEND_IDS.findall(text):
        for rid in re.findall(r"R\d+", group):
            ob = obligations.get(rid)
            if ob and any(swapped(r, tokens(text[text.lower().find("amend"):])) for r in ob["runs"]):
                out.append("req-drop")
    judged = ["req-input"] if positive(REQ_INPUT, part) else []
    return sorted(set(out)), judged


def sections(brief):
    """(heading, [lines]) in order; a heading that repeats is kept as many times as it appears."""
    out, head, body = [], "", []
    for line in brief.splitlines():
        if line.startswith("## "):
            out.append((head, body))
            head, body = line[3:].strip(), []
        else:
            body.append(line)
    out.append((head, body))
    return out


def request_of(run):
    for path in sorted(run.glob("home/state/journal/journal-*.ndjson")):
        for line in path.read_text(errors="replace").splitlines():
            try:
                event = json.loads(line)
            except ValueError:
                continue
            if event.get("type") == "workflowSubmitted":
                return event.get("d", {}).get("spec", {}).get("taskText", "")
    return ""


def scope_of(run):
    for path in sorted(run.glob("home/state/jobs/*/run-*/spec.json")):
        try:
            argv = json.loads(path.read_text()).get("argv", [])
        except (OSError, ValueError):
            continue
        if "--scope-level" in argv:
            return argv[argv.index("--scope-level") + 1]
    return "unrecorded"


def census_text(name, request, brief, scope="unrecorded"):
    kit = next((m.group(1) for m in re.finditer(r"^Kit:\s*(\S+)", brief, re.M)), "")
    rules = kit_rules(kit) if kit else {}
    literals = request_literals(request)
    obligations, binding = {}, []
    for head, body in sections(brief):
        if head == "Obligations":
            for line in body:
                m = OBLIGATION.match(line)
                u = None if m else UNNUMBERED.match(line)
                if not m and not u:
                    continue
                rid, text = (m.group(1), m.group(2)) if m else ("P%d" % (len(obligations) + 1), u.group(1))
                cls, runs, share = origin(text, request)
                obligations[rid] = {"id": rid, "text": text.strip(" —:-*").strip(), "origin": cls, "runs": runs, "share": round(share, 2),
                                    "byCover": {str(c): origin(text, request, c)[0] for c in COVERS},
                                    "marked": bool(PROPOSED.search(text[:40])), "proseAck": bool(PROSE_ACK.search(text)),
                                    "serving": bool(SERVING.search(text))}
        kind = ("errata" if head.startswith(("Errata", "Overrides")) else "decision" if head.startswith("Decisions") else
                "polish" if head.startswith("Design Polish") else "")
        if kind:
            for line in body:
                if re.match(r"^\s*(?:[-*]|\d+\.)\s+\S", line):
                    binding.append({"kind": kind, "text": line.strip()[2:].strip()})
    for ob in obligations.values():
        ob["against"], ob["judged"] = conflicts(ob["text"], rules, literals, {}, True)
    for b in binding:
        b["against"], b["judged"] = conflicts(b["text"], rules, literals, obligations, b["kind"] != "errata")
    return summarise(name, scope, kit, rules, obligations, binding)


def distinct(lines):
    return len({re.sub(r"^\[?(?:F\d+ repeat\]|prior F\d+ still open:)\s*", "", l["text"].lower()).strip() for l in lines})


def summarise(name, scope, kit, rules, obligations, binding):
    obs = list(obligations.values())
    count = lambda pred: sum(1 for o in obs if pred(o))
    against = [b for b in binding if b["against"]]
    return {
        "run": name, "scope": scope, "kit": kit, "kitChecks": sorted(k for k, v in rules.items() if v),
        "obligations": len(obs),
        "origin": {c: count(lambda o, c=c: o["origin"] == c) for c in ("quoted", "request", "paraphrase", "mixed", "unanchored")},
        "marked": count(lambda o: o["marked"]),
        "unmarkedUnanchored": count(lambda o: o["origin"] == "unanchored" and not o["marked"]),
        "unmarkedMixed": count(lambda o: o["origin"] == "mixed" and not o["marked"]),
        "unmarkedGuessByCover": {str(c): count(lambda o, c=c: o["byCover"][str(c)] == "unanchored" and not o["marked"])
                                 for c in COVERS},
        "proseAck": count(lambda o: o["proseAck"]),
        "serving": count(lambda o: o["serving"]),
        "obligationsAgainstFixed": count(lambda o: bool(o["against"])),
        "binding": {k: sum(1 for b in binding if b["kind"] == k) for k in ("errata", "decision", "polish")},
        "bindingDistinct": distinct(binding),
        "bindingAgainstFixed": len(against), "bindingAgainstFixedDistinct": distinct(against),
        "byRule": dict(sorted(collections.Counter(r for b in against for r in b["against"]).items())),
        "obligationRules": dict(sorted(collections.Counter(r for o in obs for r in o["against"]).items())),
        "judgedInput": {"obligations": count(lambda o: bool(o["judged"])), "binding": sum(1 for b in binding if b["judged"])},
        "lines": {"obligations": obs, "binding": binding},
    }


def census(run):
    run = pathlib.Path(run)
    brief = run / "sandbox" / "design-brief.md"
    text = brief.read_text(errors="replace") if brief.exists() else ""
    return census_text(run.name, request_of(run), text, scope_of(run))


def table(rows):
    head = ("run", "scope", "R", "quo", "req", "para", "mix", "una", "mark", "guess", "g@.5/.6/.7", "ack", "serve", "R-fix", "bind",
            "b-fix", "rules")
    out = [head]
    for r in rows:
        g = r["unmarkedGuessByCover"]
        rules = dict(r["byRule"])
        for k, v in r["obligationRules"].items():
            rules["R:" + k] = v
        out.append((r["run"], r["scope"], r["obligations"], r["origin"]["quoted"], r["origin"]["request"], r["origin"]["paraphrase"],
                    r["origin"]["mixed"], r["origin"]["unanchored"], r["marked"], r["unmarkedUnanchored"],
                    "/".join(str(g[str(c)]) for c in COVERS), r["proseAck"], r["serving"], r["obligationsAgainstFixed"],
                    "%d(%d)" % (sum(r["binding"].values()), r["bindingDistinct"]),
                    "%d(%d)" % (r["bindingAgainstFixed"], r["bindingAgainstFixedDistinct"]),
                    " ".join("%s=%d" % kv for kv in rules.items()) or "-"))
    widths = [max(len(str(row[i])) for row in out) for i in range(len(head))]
    return "\n".join("  ".join(str(c).ljust(w) for c, w in zip(row, widths)).rstrip() for row in out)


def lines_report(rows):
    out = []
    for r in rows:
        for o in r["lines"]["obligations"]:
            if o["origin"] in ("paraphrase", "mixed", "unanchored") and not o["marked"] or o["against"]:
                out.append("%s %s %s%s %s" % (r["run"], o["id"], o["origin"], (" " + ",".join(o["against"])) if o["against"] else "",
                                              o["text"][:140]))
        for b in r["lines"]["binding"]:
            if b["against"] or b["judged"]:
                out.append("%s %s %s %s" % (r["run"], b["kind"], ",".join(b["against"] + ["(" + j + ")" for j in b["judged"]]),
                                            b["text"][:160]))
    return "\n".join(out)


REQ = ("Write a tiny calculator as one static web page (HTML, CSS and plain browser JavaScript): two number inputs, buttons for plus, minus, "
       "times and divide, and a result line that says 'cannot divide by zero' when the divisor is zero. Keep the arithmetic in its own "
       "JavaScript module with node tests.")

BRIEF = """## Kit Selection
Kit: web/app@1

## Obligations
- R1: The page has exactly two number inputs for the operands.
- R2: The arithmetic lives in its own JavaScript module with no DOM access.
- R3: The page opens directly from disk with no server and no external assets.
- R4 (proposed): The last 20 calculations are kept in a history.
- R5: Pressing divide with a zero divisor shows `Cannot divide by zero`.
- R6: Buttons for plus, minus, times and divide. [from: "buttons for plus, minus, times and divide"]
- R7: Node tests run with `node test.js`, and no CDN or npm is used.
- R8: Empty input shows a message. This is the only guard added beyond the request.
- Deferred, not in this build: audio cues.

## Errata
- R3 says no server but modules need one. Fix: amend R3 to "the page is served by serve.mjs".
- R7 names `node test.js`; fix: amend R7 to name the runner the plan uses, `node --test`.

## Decisions (binding: they settle what cards disagreed on)
- Sibling files are classic scripts with no `export`, loaded with `node:vm` `runInNewContext`.
- R1 says number inputs, but the page uses `type="text"`. Fix: "amend R1 to 'exactly two text inputs with inputmode decimal'".
- The result line reads exactly 'cannot divide by zero'.
"""


def selftest():
    r = census_text("t", REQ, BRIEF, "asked")
    obs = {o["id"]: o for o in r["lines"]["obligations"]}
    assert r["obligations"] == 8, r["obligations"]
    assert obs["R6"]["origin"] == "quoted", obs["R6"]
    assert obs["R1"]["origin"] == "request", obs["R1"]
    assert obs["R2"]["origin"] == "mixed", obs["R2"]
    assert obs["R3"]["origin"] == "unanchored" and obs["R3"]["serving"], obs["R3"]
    assert obs["R4"]["marked"] and obs["R4"]["origin"] == "unanchored", obs["R4"]
    assert obs["R8"]["proseAck"], obs["R8"]
    assert obs["R5"]["against"] == ["req-literal"], obs["R5"]
    assert obs["R7"]["against"] == ["kit-runner"], obs["R7"]  # the CDN and npm are negated
    assert r["marked"] == 1 and r["proseAck"] == 1 and r["serving"] == 1
    bind = r["lines"]["binding"]
    assert [b["kind"] for b in bind] == ["errata", "errata", "decision", "decision", "decision"], bind
    assert bind[0]["against"] == [], bind[0]                       # amends an inferred line: no request words to drop
    assert bind[1]["against"] == [], bind[1]                       # the fix restores the kit's runner
    assert bind[2]["against"] == ["kit-module"], bind[2]
    assert bind[3]["against"] == ["req-drop"] and bind[3]["judged"] == ["req-input"], bind[3]
    assert bind[4]["against"] == [], bind[4]                       # the request's literal, exactly
    assert r["bindingAgainstFixed"] == 2 and r["byRule"] == {"kit-module": 1, "req-drop": 1}, r
    assert r["unmarkedUnanchored"] == r["unmarkedGuessByCover"]["0.6"] == 3, r  # R3, R7, R8; R4 is marked
    para = census_text("p", REQ, "## Obligations\n- R1: Two clearly labelled number inputs.\n- (proposed) A history list.\n")
    po = {o["id"]: o for o in para["lines"]["obligations"]}
    assert po["R1"]["origin"] == "paraphrase" and po["P2"]["marked"], po
    assert census_text("d", REQ, "## Obligations\nR1. Buttons for plus, minus, times and divide.\n")["origin"]["request"] == 1
    assert positive(KIT_DEPS, "zero external dependencies, no CDN") == [] and positive(KIT_DEPS, "load React from a CDN")
    assert prescribing("R7 says X; fix: amend R7 to Y", False).lower().startswith("amend r7")
    assert literal_drift("shows 'cannot divide 15 by 0'", ["cannot divide by zero"]) == ["cannot divide 15 by 0"]
    assert literal_drift("shows '⚠ cannot divide by zero'", ["cannot divide by zero"]) == []
    assert literal_drift("when `code === 'DIVIDE_BY_ZERO'`", ["cannot divide by zero"]) == []
    assert table([r]).count("\n") == 1 and lines_report([r])
    print("requirements_census selftest: ok")
    return 0


def main(argv):
    if argv[:1] == ["selftest"]:
        return selftest()
    flags = {a for a in argv if a.startswith("--")}
    runs = [a for a in argv if not a.startswith("--")]
    if not runs:
        print(__doc__)
        return 2
    rows = [census(r) for r in runs]
    if "--json" in flags:
        print(json.dumps(rows, indent=1))
        return 0
    print(table(rows))
    if "--lines" in flags:
        print()
        print(lines_report(rows))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
