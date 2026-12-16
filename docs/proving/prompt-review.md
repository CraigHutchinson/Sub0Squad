# Prompt and kit text review (2026-12-16)

A full review of every model-facing text under `registry/prompts/` and `registry/kits/*/`, made before the first real-model smoke tests on a
Qwen 35B class engine. The prompts before this review are the git commit `c0d0f4f`: a smoke run can compare the two by rendering the same
prompt at both commits (`sub0squad prompts show <id>`) or by `git diff c0d0f4f -- registry/prompts registry/kits tests/data/prompts/census`.

## 1. What a good prompt is here

The criteria applied to every text:

1. One role and one goal, stated once.
2. The inputs and the output form stated once, with **one complete line or example per alternative**: no `x (or y)` parenthetical that a
   small model can copy literally.
3. An explicit priority order where goals pull apart (scope against slot and card limits; ambition against small workers).
4. Positive instructions with a reason; a shouted NEVER or ALWAYS only for a hard rule.
5. A short, complete worked example in a domain no fixture uses, where the output is structured (few-shot beats rules).
6. The edge cases and the valid "nothing to report" answer.
7. A closing self-check list for structured output.
8. No contradiction between the prompt, the schema, the validator and the examples inside the prompt. The parser and the validator are
   the truth; the prompt follows them.
9. No calculator or other fixture specifics in a kit-level text.
10. The words of [concepts.md](../architecture/concepts.md): node, pass, role, work kind; `standing` is the E1 setting. Two known warts stay
    on purpose (section 4): "item" while the plan field is still `items`, and the printed words tester and developer until C5.
11. As short as the content allows; the most important instruction first and again last.

## 2. Findings and fixes, per text

### Planner: `planner/system.md`

| Finding | Fix | Reason |
|---|---|---|
| The form showed `"minTests":5` while the rules say 3 up to the number of worked examples; the architect and triage copies said 3 and 6. | One shared pair of partials, `common/plan-item-form.md` and `common/plan-item-rules.md`, rendered by the planner, the architect's decompose prompt and the triage packet. The form shows `"minTests":3`; the rule text states the validator's rule (`checkPlan`: at least 3 on a tester, at most `max(3, examples)` on any item). | A copied template must write a plan the validator accepts; one source cannot drift. |
| The form showed a limitations entry with `"blocking":true`: a copied form holds the run for the owner. | The form shows `"limitations":[]`; HARNESS LIMITS gives one complete entry with `"blocking":false` and says when it is true. | The literal a model copies must be the common case. |
| `complexity` had no scale. | Defined: 1 to 5 (`Plan::fromJson` refuses others), the item's difficulty against the others, which sets its share of the budget (`budget.cpp`). | An undefined number is guessed. |
| Ambition, card budget and slot count pulled apart with no order. | A PRIORITIES list: whole request first, exact cards within budget second, depth third, parallel work last. | The model must know what gives way. |
| The rules were one wall of ten bullets. | Grouped as fields (the partial), items, cards and scaffold. | Easier to find and to keep consistent. |
| No worked example; the only illustrations named a word counter and "precedence" (calculator words). | One complete worked reply for a Roman numeral library (`web/library@1`), two items and a stub, copied by shape only. "A word counter" became "a unit converter"; "precedence" was dropped. | Few-shot beats rules; the example must not match any fixture. |
| No closing check. | CHECK BEFORE YOU REPLY, six lines, then the most important instruction again. | Structured output. |
| The `specialist` opening ("a dedicated, specialised assignment") | Unchanged. | It is the E1 experiment text. |

### Planner: `planner/prose.md`, `planner/kit-index.md`

| Finding | Fix | Reason |
|---|---|---|
| `ITEM <id> (tester or developer)` and `(tests/NAME... or src/NAME...)`: alternatives a model copies literally. | One line per kind: `ITEM test-<area>: ...` and `ITEM dev-<area>: ...`. | Criterion 2. |
| EXAMPLES asked for at least 4 lines; the system prompt and the validator say at least 3. | At least 3. | One rule. |
| The ambition sentence sat between "write these parts" and the first part. | Moved before the parts, with the priority sentence. | Reading order. |
| `kit-index.md` | Unchanged: its two READ lines are the two alternatives, one line each. | Already meets the criteria. |

### Architect: `architect/*.md`

| Finding | Fix | Reason |
|---|---|---|
| `decompose-system`: its own plan schema (`minTests` 3, no `examples`), "keep each card under 300 words" against the planner's token limit, `int-NAME` ids no division writes. | Renders the shared form and rules (with the card budget), keeps the four division rules as a list. | One schema; one card limit. |
| `answer-system`, `revise-system`: the two reply forms ran inline in one sentence. | One line per reply form. | Criterion 2. |
| `arbitrate-system`: "(findings only for conflict and dispute)". | Two complete reply lines: with findings for conflict and dispute, without for the rest. | Criterion 2. |
| `rearchitect-system`, `rejected-retry` | Unchanged. | Short, one form, no defect found. |

### Reviewer: `reviewer/system.md`

| Finding | Fix | Reason |
|---|---|---|
| `VERDICT: accept (or revise: ...)`, `met ... (or unmet ...)`, `same (or different ...)`: parentheticals on the very lines the model copies. | One complete line per alternative. | Criterion 2. |
| The value scale had no direction. | "3 is the most valuable" (`review.cpp` takes an `extra` finding now only at value 3). | Matches the code. |
| The SCOPE rule ("only when asked") was buried in a line. | Its own labelled section, answered only when the user turn asks for SCOPE lines (`reviewer.cpp` asks when `--scope reviewed`). | Criterion 6. |
| Nothing said that accept with no findings is normal, or that a finding needs a trace. | Both stated; one worked FINDING line in a domain no fixture uses; a closing check. | Criterion 6 and 7. |
| Line format | Byte-compatible with `readReply`: the same keywords, bars and eight parts; `test_reviewer` runs the parser. | The parser is the truth. |

### Triage: `triage/needs-plan.md`

| Finding | Fix | Reason |
|---|---|---|
| Its own schema copy (`minTests` 6) and "Be exact and brief" against the planner's "detail over brevity". | Shared form and rules; "divide an item rather than cut its detail". | One schema; no contradiction. |
| The packet never mentioned `scaffold`: a plan written from it gets the kit's default fixture stubs, which belong to the calculator. | The form shows `"scaffold"`, and a rule says what it holds and what happens without it. | A plan from the packet must be buildable. |

### Designer: `designer/system.md`

| Finding | Fix | Reason |
|---|---|---|
| `Split: write - ... | divide - ...` on one line: a model can copy both. | Two complete lines, one per choice. | Criterion 2. |
| No worked section. | One short section of a music player, copied by shape. | Criterion 5. |
| "and nothing else is needed" | "and nothing else". | Clearer. |

### Worker and standing texts: `worker/*`, `worker/canvas/*`, `stance/*`

| Finding | Fix | Reason |
|---|---|---|
| `stance/concern-syntax`: "recorded with your attempt" (retired word). | "recorded with your pass". | Concept terms. The `closed` standing does not render this file, so its bytes do not move. |
| `worker/canvas/system`: a tester is told to "inspect the relevant implementation" for behaviour the contract leaves open; in test-first work that is a stub, and the push-back text says never invent what is missing. | For `baseline` and `specialist`: raise a CONCERN (missing). The `closed` text is kept byte for byte. | No contradiction; `closed` is the wording of every run up to 2026-12-01. |
| `worker/edit-syntax`: the LINES, single-line and AFTER forms were one parenthetical. | One header line per form. | Criterion 2. |
| `worker/system`, `worker/file-syntax`, `worker/canvas/syntax`, the read and fold texts, `stance/*` piece and section texts | Unchanged. | The `closed` and `specialist` wordings are pinned by E1 and `test_stance`; the forms are parsed by Sub0Canvas; no other defect found. |

### Kit texts: `registry/kits/*/`

| Finding | Fix | Reason |
|---|---|---|
| `cpp/app@1` and `py/app@1` `brief.md` named calculator files the kits do not ship (`include/calc/calc.hpp`, `calc::evaluate`, `src/calc.cpp`, `calc/engine.py`, `calc/__main__.py`), so every C++ or Python plan was told they exist. | Each brief describes only what the kit ships and says the plan's scaffold supplies the headers and stubs (as `web/app@1` does). The calculator specifics move to the fixtures' own `brief.md` (`registry/fixtures/calculator-cpp`, `calculator-py`), which a worker is shown exactly when its plan takes that fixture's stubs (a plan with no scaffold of its own). | Kit texts are generic; calculator runs lose nothing. |
| `own-scaffold.md` of both kits said a tester's tests must fail on the stubs "at least 70 %": the retired share rule. The judge is the intent rule (`verdict.cpp`): every test fails on the stubs unless it says `intent: guard: <reason>`. No worker text said so. | One sentence in every kit brief, with the kit's comment syntax. `own-scaffold.md` is folded into `brief.md` for both kits (one text, no drift). | The text must state the rule the judge applies. |
| `py/app@1` had no plan brief: the planner was not told what a Python plan's scaffold must hold. | `plan.md` added. | Parity with the other kits. |
| `web/app@1` brief: "always `await page.close()` in a `finally`" against "open it once with `before` and close it with `after`". | One rule per case: `after` for the shared page, `finally` for a page one test opens. Its example module path became a placeholder. | No contradiction. |
| `web/app@1` facts: "attempt" three times. | "pass". | Concept terms. |

## 3. New checks

| Check | Where |
|---|---|
| Every file path a kit text names (brief, facts, plan, own-scaffold, discovery) is shipped by the kit's `files/`, is a placeholder, or is declared in the test as written by the plan; a fixture brief's paths are in the fixture's stubs or the kit's files. | `test_kit` |
| Every helper API a kit or fixture brief names (`CHECK_NEAR`, `app::run`, `run(`, `openPage`, `page.isBlank`, `createDom`, `lintKit`, ...) is defined in the kit's helper files (or the fixture's stubs). | `test_kit` |
| Each kit text stays within a token budget (bytes / 4), chosen from the sizes after this review plus a margin: description 80, brief 800, facts 450, plan 200, discovery 160, all of a kit's texts together 1500; a fixture brief 120. | `test_kit` |
| A worker is told of a default fixture's stubs exactly when it is given them (`workerBrief`: a plan with no scaffold of its own). | `test_kit` |
| The planner's worked example is a plan `checkPlan` accepts with nothing to mend; the planner and triage forms show `"minTests":3` and no other value, and no `"blocking":true`. | `test_planner` |
| A reply made of the reviewer prompt's own example lines, and the plain accept with no finding, are accepted by the parser at once. | `test_reviewer` |
| No kit text names a fixture's domain (`calc`). | `test_kit` |
| A wording lint over every embedded prompt and kit text: no retired term (`persona`, `process-1`, `share-70`, `testerRule`, `card-override`, `attempt`), no machine path, no e-mail address or repository URL, no fixture domain in a prompt. Private repository names stay the pre-push guard's job: a public test cannot list them. | `test_prompts` |

## 4. Not changed, and why

- **The `closed` standing texts** (worker system, stance, canvas tester note in `closed`): the wording of every run up to 2026-12-01 must not
  move by a byte (`test_stance`, [prompt-sources.md](../architecture/prompt-sources.md) P2).
- **The `specialist` wording** of the planner and the stance texts: the E1 experiment's treatment; only the switch's real defects would be
  fixed, and none was found.
- **"item" in the planner, architect and triage texts:** the model writes the plan-4 field `items`; the word follows the field until plan-5
  (C3). **tester, developer, integrator** stay printed words until the discipline texts (C5), as [concepts.md](../architecture/concepts.md)
  records.
- **Line formats** (`VERDICT`, `STATEMENT`, `FINDING`, `SCOPE`, `CONCERN`, `FILE`, `EDIT`, `READ`): the parsers in `src/` and Sub0Canvas are the
  truth; the prompts were made to match them, not the reverse.
- **Prose still in code** (`tests/data/prompts/p1-allowlist.txt`): turn closers and nudges in `canvas_agent`, `llm_agent` and `fork`, the
  architect user turns, the designer's sort and core clauses, `scopeSyntax` in `review.cpp` (its placeholders are parenthetical), the
  decider briefing, daemon guidance, the kit frames and the plan-check sentences (one still gives "2 + 3 * 4 = 14" as its example). Moving or
  rewording them is not cheap and safe in this pass: each is recorded in the [backlog](../core/backlog.md).
- **Tests changed with the texts:** the pins that named the retired `ownScaffoldBrief` of `cpp/app@1` now check `workerBrief` and the one brief
  (`test_planner`, `test_kit`); the small canvas windows of `test_canvas_agent` gained the room the longer no-scaffold brief takes (`kBriefRoom`,
  160 tokens), as they did before for the push-back text; the triage heading `## plan-4 syntax` that `test_project` pins was kept.
- **Found, not fixed** (recorded in the backlog): the planner never writes the plan-level `acceptance` and `constraints`, so a reviewer's
  `R1` trace has no source in a planned run; `completeDivision` gives a tester it adds `minTests` 4 with no worked examples, which
  `checkPlan` would refuse; `ownScaffoldBrief` is now used by no built-in kit.

## 5. Layout and edit checklist (from PR #29 and the per-role sweep, 2026-12-16)

Layout: system prompts use headed sections (ROLE / OUTPUT FORMAT / rules /
PRE-FLIGHT CHECKLIST); heading style follows the reply syntax the parser reads —
`##` only where the reply cannot contain `##` (designer child ids are `##`, so caps);
fragments and partials carry no headings, the including prompt supplies them;
example commands/output are complete lines, unwrapped where a parser or test extracts
them verbatim; placeholders that render blocks sit on their own line. No document
starts with its own filename or path: the renderer passes text verbatim, so the model
would be sent it, and no parser or census entry expects it.

Before restructuring or elaborating a prompt, first list the questions the document
should answer for the agent using it — task and success, inputs supplied and how more
context is gathered (or that none can be), exact output form, limits and checks,
missing/ambiguous handling, worked examples, failure/retry behaviour — derived from
the task and the runtime that consumes the reply, not from what the current text
covers. Then check the new document against that list (answered / partial /
unanswered, with evidence); gaps needing elaboration, judgement or testing are
flagged as pre-merge follow-ups on the PR, not silently filled or dropped. Runtime
context supplied in the user turn counts, but is named as such: a document that only
works because of unexplained runtime context is partial, not answered.

Before editing any prompt text, inventory: template values and partials (renderer
refuses supplied-but-unread values), test-asserted substrings and extracted example
lines, census/golden files embedding it, parser vocabulary and limits, pinned
standings (closed byte-for-byte; specialist is E1 treatment — rewording it is an
experiment change, say so). Terminology follows the enforcing check ("card limit",
not "context-window budget"). After editing: regenerate census/goldens deliberately
(prompt-sources §8), run the asserting tests, and paired model runs before claiming
improvement (experiments.md). One role per PR, so census diffs stay attributable.
