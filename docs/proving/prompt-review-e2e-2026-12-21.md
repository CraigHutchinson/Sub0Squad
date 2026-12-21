# Prompt review against the end-to-end failures (2026-12-21)

> **Status:** rank A P1 to P8 and P11 to P13 are applied, plus the small-file rule of P14 (the validator repair parser accepts only SEARCH/REPLACE and FILE, so the canvas SYMBOL form is not taught there). P2 is the prompt-only interim: the loop still holds a plan only on `blocking`. P12 asserts input effects in the sys test file (whether a journey `eval` step can fail a journey is unverified). P15 is applied for the SEARCH/REPLACE, SYMBOL and FILE blocks (Sub0Canvas `reply_forms.hpp`); LINES, AFTER, READ and CONCERN are still hand-written. Review round 1 (15 findings) led to a language-neutral stub rule in every place a stub is described, parent-module routing for plan findings (`leavesForFinding`, tested) and narrower composition wording. Open: the whole-plan path still accepts a plan with blocking findings once review rounds run out. None of it has been judged on a live model run.

Independent, read-only review of `registry/prompts/` at `17a8de05` (own-line partials keep their line break; `markerGlued` guards marker lines,
[prompt-sources §9](../../docs/architecture/prompt-sources.md)). Evidence: the run-2 milestone audit (rows "A1"..."A16" below are its defect catalogue
rows), the G1–G5 brief, interventions rows 107–145, the two earlier prompt reviews (their settled points are not repeated), the backlog.
The census is treated as a change ledger, not a gold reference: run-2 did not succeed end to end, so the prompts it ran are evidence, not a baseline.

Ranking: **A** addresses a recorded failure with low risk; **B** plausible; **C** speculative. "Check" names how a change can be judged
without a live run: a census case (`test_prompts_census`), a mechanical gate or lint (`test_prompts`, `test_kit`, `plan_checks`), or a plan-bench
fingerprint (`validation/plan_bench/bench.py`).

## Headline

The prompts that run-2 used push hard towards **dividing** (planner, designer, module card) and say almost nothing about **assembling**. The one
place that speaks of composition (module card, line 25; designer, line 32) asks for one cohesive entry module that wires "all imported
subsystems", and the code then gives that entry module every other leaf as a dependency (`src/planner.cpp` ~560: `isEntry` adds `dev-<every leaf>`).
Prompt and code together produce the flat star (fan-in 1.0) the audit found. Second, web and 3D specifics (`page.audible()`, `elementFromPoint`, DPR,
`globalThis.THREE`, vertex strides, HUD, "a driving game") have leaked into common and role prompts that every Kit renders. Third, the plan-review prompt
promises a `major` blocks, which the loop does not do, and invites findings addressed to `plan`, which the loop cannot route (A10).

## 1. Proposals

### P1 (A). Plan review: a finding must name the module that should own the fix
- **Files:** `reviewer/plan-review-system.md` lines 20, 27.
- **Failure:** A10, run-2 round 1: two majors addressed to `plan` (no parent orchestrators, no audio bus) matched no leaf slug in `notesByMod`, the
  loop exited, the plan was accepted with both open.
- **Change:** line 20 `<item id or plan>` → `<item id>`; add under Rules: "Name the item that must change. When nothing owns the missing work, name
  the item whose module should take it (the nearest parent's composing item, or the item that would call it) and begin the text with `unowned:`.
  Use `plan` only for `brief-errata`'s sibling case `brief`."
- **Effect:** every finding routes to a leaf under today's slug matching; `unowned:` marks it for G4's add-owner conversion later.
- **Risk:** small (two lines). A reviewer may pick a wrong owner; that is still better than silence. Generic.
- **Check:** `test_planner` scripted reviewer reply with `unowned:` on a leaf id → revision batch non-empty; plan-bench invariant "open majors at
  acceptance" (needs marked review rounds, backlog line 267).

### P2 (A). Plan review: stop promising that `major` blocks, or make it true
- **Files:** `reviewer/plan-review-system.md` line 25.
- **Failure:** A10; the prompt says `revise` iff blocking or major, the loop holds only on `blocking` (`unresolvedBlocking`, `src/planner.cpp` ~918).
  The model's severity choice therefore decides acceptance in a way the prompt misdescribes.
- **Change:** prompt-only interim: "A `major` finding is revised if its item can be named; if it cannot be resolved it is recorded on the plan. A
  missing owner of core behaviour, or a module nothing calls, is `blocking`." Preferred: change the code (G4 "no acceptance over open gaps") and
  keep the prompt line.
- **Effect:** composition gaps are graded so that they hold the plan today.
- **Risk:** more held plans on small requests; measure. Contradiction removed rather than added.
- **Check:** plan-bench invariant (open majors), `test_planner` cap cases.

### P3 (A). Plan review: add a `composition` category
- **Files:** `reviewer/plan-review-system.md` lines 4–10, 23.
- **Failure:** A1, A2, A7, A8, A12 (registered 4 of 22 steps; imported, unused; producer without consumer; feature with no entry path); audit
  "Composition and orchestration owned" 2/10.
- **Change:** new item 7: "`composition` — every module is called by an item that states the call (which function, with which object, when) and an
  acceptance check that the call happens; every feature has a route from the entry; a module only imported is not composed." Add `composition` to the
  category list on line 23.
- **Effect:** the reviewer looks for wiring, not only for coverage by name.
- **Risk:** ~60 words. The category is a free string to the parser (only `brief-errata` is special), so no code change. Generic.
- **Check:** census diff; `test_reviewer`-style parse of a `composition` line; plan-bench "flat star" invariant once G4 lands.

### P4 (A). Module card: state the composition contract on the entry and on every parent
- **Files:** `planner/module-card-system.md` line 25 (second sentence).
- **Failure:** A1, A2, A7, A12; the entry card asked for "end-to-end runtime wiring across all imported subsystems" and got 85 imports, about 30 used.
- **Change:** replace the sentence with: "For a module that assembles others (the entry, or any module whose `Needs` lists several), `card.contract`
  lists each module it registers or calls, the exact call and the object it passes, and in which step (start, each frame, on input, on stop);
  `card.acceptance` checks that each listed call happens at run time, not that the module is imported."
- **Effect:** a declared registration table exists for the test and for G3's declared-versus-registered observer.
- **Risk:** entry cards grow; on a 117-leaf plan the table may exceed the card limit, which is itself the signal to add composing parents (P9).
  Contradiction to resolve: the designer's "keep the orchestrator cohesive (1–2 modules)" (P9).
- **Check:** census; a `plan_checks` lint that an item with ≥ 3 dev deps names each in `card.contract` (cheap, mechanical); plan-bench fan-in.

### P5 (A). Module card: tester `deps` contradicts the shared form
- **Files:** `planner/module-card-system.md` line 21 against `common/plan-item-form.md` line 2 (`"deps":[]` on the tester) and
  `common/plan-item-rules.md`, planner `system.md` line 61 ("tester item ... `deps: []`").
- **Failure:** A4 (producer and consumer disagree on a handle: unit tests used mocks); 61 of 117 test nodes depended on a real upstream, the rest did
  not. The rendered form the model copies shows `"deps":[]` while the rule says list the upstream.
- **Change:** in module-card, after the form: "When `Test deps` is not `(none)`, the tester's `deps` is exactly that list (the form's `[]` is the
  no-upstream case)." Remove the named mocks (`makeMockState()`, `createAllStubs()`, `globalThis.THREE`) and say "rather than an invented stand-in".
- **Effect:** the copied literal and the rule agree; no framework names in a planner prompt.
- **Risk:** low. Generic once the names go.
- **Check:** `checkPlan` already sees deps: add a mechanical check that a tester's deps equal the `Test deps` the harness supplied (the harness has
  them); census.

### P6 (A). Module card: example count and stub rule disagree with the validator and the planner
- **Files:** `planner/module-card-system.md` lines 18, 23; `planner/system.md` line 19; `architect/decompose-system.md` line 8.
- **Failure:** contradiction (list 1). `checkPlan` asks ≥ 3 examples (`kMinWorkedExamples`), the module card asks ≥ 4; the planner says a stub
  "returns a neutral value", the module card and decompose say every export is `undefined`.
- **Change:** module-card line 18 "at least 3"; one stub sentence in a new partial `common/stub-rule.md` rendered by all three ("exports every name
  the tests import; functions return `undefined` with no logic, so tests of new behaviour fail on the stub; never throws").
- **Effect:** one rule; the "neutral value" ambiguity (a neutral value can pass a test) goes.
- **Risk:** low; the stub rule is what `intent: new` judges.
- **Check:** census; `test_planner` worked-example check.

### P7 (A). Move Kit instruments out of the common quality framework
- **Files:** `common/gap-polish-framework.md` lines 2–3 (rendered by `stance/specialist-piece.md` line 7, i.e. every specialist worker of every Kit,
  `reviewer/system.md` line 38, `reviewer/plan-polish-system.md` line 5); `reviewer/system.md` line 36; `planner/module-card-system.md` line 25 first
  sentence; `validator/repair-system.md` line 6 (vertex strides, shader locations).
- **Failure:** generalisation rule; a C++ or Python worker is told about `page.audible()` and `elementFromPoint`. The web Kit brief already teaches
  the same helpers (`registry/kits/web/app@1/brief.md` item 1), so the common copy is a duplicate that can drift.
- **Change:** framework becomes Kit-neutral: "1. Contract blind spots: exact shapes across boundaries, no silent error swallowing, every hook
  registered, state reset between runs. 2. Observable verification: test against the real upstream; assert what a user sees, hears or does with the
  Kit's own instruments (see the Kit brief); no uncaught errors. 3. Polish within scope; anything beyond scope is a CONCERN or a `register`
  finding." Delete the WebGL sentence from repair-system (it belongs to `web/3d@1` facts if anywhere).
- **Effect:** smaller prompts for non-web Kits; one source per instrument.
- **Risk:** web workers lose a reminder they also get in the Kit brief; measure on a web run. Note `specialist` is the E1 treatment: this changes
  it, say so in the PR.
- **Check:** `test_prompts` lint: no `page.` / `elementFromPoint` / `THREE` / `WebGL` in `common/`, `stance/`, `planner/`, `reviewer/`,
  `architect/` (Kit names allowed only in `registry/kits/`); census of a `cpp/app@1` specialist render.

### P8 (A). Design framing: orientation and handle conventions, generically
- **Files:** `designer/frame-system.md` line 17; `designer/polish-system.md` line 6.
- **Failure:** A6 (model faces +Z, flight and camera −Z), A4 (skybox looked for `renderer.scene`), A5 (chunk generators with different schemas).
- **Change:** frame line 17 adds: "the direction conventions (which axis is forward and up, and that every visible model faces the way it moves),
  the handles one module gives another (which object, created by whom, when), and one data shape for each kind of record several modules produce."
  Polish line 6 adds "handles" and "facing" to its list.
- **Effect:** the conventions the audit lists as unowned are asked for by name, without naming a domain.
- **Risk:** ~40 words; "facing" is meaningless for a CLI and the model can say "none". Generic.
- **Check:** census; G4 `contract` items later consume the section. Live run needed to see whether workers honour it.

### P9 (B). Designer: dividing creates wiring work; say so, and drop the anti-composition rule
- **Files:** `designer/system.md` lines 28, 31, 32; `planner/system.md` lines 57, 62.
- **Failure:** plan shape drift 22 → 117 modules for one request; A9, A10 (two phase owners, parent orchestrators unowned). Line 32 forbids
  `wiring`/`loop` modules, which is the composition G4 needs; line 31 names "a driving game" (domain in a prompt); planner line 62 "more small items
  ... are wanted".
- **Change:** line 31: replace the game list with "a responsibility a person could test on its own" (no domain); line 32 → "A module that divides
  also states how its children are assembled: which child, or the module itself, calls each of them and in what order. Do not add modules that only
  pass calls through; do give assembly an owner." Planner line 62: "more small items with full detail are wanted over a few thin ones, and every
  division adds a boundary that someone must wire and test."
- **Effect:** balances the division pressure; gives parents an owned assembly step; removes the domain example.
- **Risk:** changes plan shape on purpose; small requests could gain needless parents. Contradiction with P4 removed.
- **Check:** plan-bench fingerprints (modules ÷ O, max fan-in ÷ modules, flat-star invariant) on the small request across seeds before and after.

### P10 (B). Designer: responsibility ownership, not exported names
- **Files:** `designer/system.md` lines 20, 52.
- **Failure:** A9 (two phase authorities: `statemachine`, `phasemanager`), five overlapping pairs; "duplicates judged by exported name".
- **Change:** after line 20: "Each kind of state (the phase of the app, a score, a selection) has one owner; another child that needs it calls the
  owner, it never keeps its own copy." Checklist line 52 adds "and no two children own the same state".
- **Effect:** the commonest duplicate (two authorities) is named generically.
- **Risk:** low; a prerequisite for G4's `Owns:` lines rather than a replacement.
- **Check:** census; G4 orphan/duplicate detector once `Owns:` exists.

### P11 (A). Test audit: teach the journey grammar the runner actually has
- **Files:** `validator/test-audit-system.md` lines 17, 27, 30, 31.
- **Failure:** A13 (no viewport or touch), rule (2)/(3) mismatch: the runner supports `clickAt`, `move`, `drag` (`src/runner_node.cpp` ~392–399)
  but the prompt lists none; the prompt asks to "exercise desktop and mobile viewport sizes and input methods" (line 17), which no journey field
  can do; the runner keeps the first 8 journeys and 25 steps per journey, which the prompt never says (journeys past 8 are dropped silently).
- **Change:** line 30 adds `clickAt` (`x`,`y`), `move` (`x`,`y`), `drag` (`from`,`to`); add "At most 8 journeys of at most 25 steps are run: put
  one journey per user-visible obligation, most important first." Line 17: move viewport/touch to the `tests/sys-*` file ("in a sys test, open the page
  at each viewport the Kit names") until G3 adds contexts.
- **Effect:** the auditor writes journeys the runner runs; no promise the drive cannot keep.
- **Risk:** low. G2 replaces the slicing; update the number then.
- **Check:** census; a `test_kit_gate` case that a project-checks file with 9 journeys reports the 9th as `not-exercised` (fail closed) rather than
  dropping it.

### P12 (A). Test audit: one check per obligation, and assert state change under input
- **Files:** `validator/test-audit-system.md` lines 2, 16, 19, 22, 27.
- **Failure:** A12, A14, audit "36 observables, 3 covered"; "Held keys move the ship: fail" while the drive's `canvasMustAnimate` passed (pixels move
  in idle play too). The example journey (line 27) teaches exactly that weak check: `hold ArrowRight` then `canvasMustAnimate`.
- **Change:** line 2 adds "Every obligation and `Observable:` line of the vision gets a journey or a sys test that names it in its id"; the example
  journey's expect gains a state read: keep the example but add a second step `{"action":"eval","js":"..."}` only if `eval` can fail the journey
  (verify: the runner ignores its result today, a throw's effect is unconfirmed). Otherwise say plainly: "input effects are asserted in the sys test
  file, by reading state before and after the input and comparing it with an idle control of the same length."
- **Effect:** coverage grows towards the matrix; the copied example no longer models a check that idle animation passes.
- **Risk:** reply grows on big visions (36 lines); CONVERGED appears later. Generic.
- **Check:** zoo fixture `unreachable-feature` (G2); census.

### P13 (A). Repair: forbid import-only and guessed-signature wiring; change approach when nothing moved
- **Files:** `validator/repair-system.md` lines 5–8.
- **Failure:** A2/A3 (reachability met by importing `app-audiospatial.js` and calling it with the wrong object: throws every frame where audio
  exists), A15 (repair rounds 9 → 9, 8 → 8).
- **Change:** add to METHOD: "Before you call a module from the entry, READ its exported signature; never call a function with a guessed object,
  and never add an import only to make a module reachable. A subsystem that throws stops the frame for everyone: fix the cause, do not wrap it in an
  empty catch. If the same tests failed after the previous round, say what the previous edit assumed and change that assumption, not the same lines."
  The validator must supply the previous round's failing list for the last sentence to bite (check `src/validator.cpp` repair user turn).
- **Effect:** removes the specific shortcut the audit caught; gives stagnation a method.
- **Risk:** ~70 words; read turns cost time. Generic.
- **Check:** zoo row 15 (self-repeating scripted repairer, G5); `test_heal`.

### P14 (A). Repair and edit forms: one preference order across contexts
- **Files:** `validator/repair-system.md` lines 16, 19 ("prefer SEARCH/REPLACE"; "files < 80 lines use FILE"); `worker/edit-syntax.md` line 14
  ("prefer LINES"); `worker/canvas/syntax.md` lines 5–8 (FILE only for new or stub, then SYMBOL, then SEARCH).
- **Failure:** contradiction; the < 80-line FILE rule invites whole-file rewrites of wired entry files, which is how working registrations get
  lost between rounds (A1 suspected, unproved).
- **Change:** repair-system renders `worker/canvas/syntax` (the transaction rule) instead of its own preference list; delete the 80-line rule.
- **Effect:** one rule taught to every editing role; ties into the single edit-syntax source (prompt-sources §9).
- **Risk:** validator repair currently parses EDIT and FILE; confirm it accepts SYMBOL (Sub0Canvas `replaceSymbol`) before switching.
- **Check:** census; a validator fixture reply in each form through the repair parser.

### P15 (A). Edit syntax: generate the forms from the parser's own description
- **Files:** `worker/edit-syntax.md` 8–10, 15–27, 34–44; `worker/canvas/*-syntax.md`; `worker/file-syntax.md`; `stance/concern-syntax.md`;
  `planner/system.md` 20–22; `planner/module-card-system.md` 10–13; `validator/*` file blocks; plus a third copy in
  `validation/antigravity_sandbox/squad_adapter.py` (~line 180, inline SEARCH/REPLACE text) and the tool clauses in `canvas_prompts.py`.
- **Failure:** backlog line 268; the grammar is already tabulated in Sub0Canvas `docs/CANVAS.md` (lines 46–53), which also lists forms no prompt
  teaches (`LINE a`, `FILE ... BYTES n`) and is not tested against the prompts. Intervention 114 (a cloud worker's file reply refused for a missing
  footer) is the class of failure a shared description prevents.
- **Change:** no wording change; move each form to one partial per form owned next to the parser (Sub0Canvas `docs/forms/*.md` or similar),
  rendered by Squad's partials and by the adapter (Python reads the same files), each example fed through `applyEdits`/`parseReadRequests` in a
  Sub0Canvas test, and a `test_prompts` check that no other prompt or adapter source spells `=== EDIT`, `<<<<<<< SEARCH` or `=== READ:` literally.
- **Effect:** a syntax change is one edit; the antigravity adapter stops drifting.
- **Risk:** cross-repo; census churn once. Do it as its own change (one role per PR).
- **Check:** the Sub0Canvas example test; the literal-marker lint; `markerGlued` stays.

### P16 (B). Design vision: a fixed `Observable:` line per selected expansion
- **Files:** `designer/ideate-converge-system.md` lines 8, 11.
- **Failure:** vision format drift (0 → 36 `Observable:` lines between runs, plan-bench "vision format"); G2 derives obligations from these lines.
- **Change:** "Under Core Obligations, one line per requirement: `Observable: <what a person sees, hears or does>`. Under each selected expansion,
  the same: one `Observable:` line per thing it adds." Drop the parenthetical theme list (it names atmosphere, audio, camera/replay: game-flavoured).
- **Effect:** stable, parseable obligations; less domain steering.
- **Risk:** low; may raise the obligation count, which G2's matrix then has to prove (that is the point).
- **Check:** plan-bench fingerprint "vision format" across seeds.

### P17 (B). Design polish: each bullet names its owner
- **Files:** `designer/polish-system.md` line 10.
- **Failure:** A10 and the "Design polish" row of the audit: found unowned enemy meshes, attack dispatch, collision; appended prose; module tree not
  revised.
- **Change:** "Start every bullet with the module id it changes (`app.x.y:`), or `unowned:` and the parent that should own it."
- **Effect:** routable now by slug, and the input shape G4's `add-owner | amend-owner` edits need.
- **Risk:** low.
- **Check:** census; G4 fixture.

### P18 (B). Plan polish: stop inviting new modules to be refused
- **Files:** `reviewer/plan-polish-system.md` lines 6, 19.
- **Failure:** "never add new modules" (line 19) means a missing owner found at polish can only be dropped (polish `polMap` routes by slug).
  Line 6's examples (start menu, HUD, win screens) are game-flavoured.
- **Change:** line 19: "If the fix needs a module no item owns, report it as a `major` with `unowned:` (P1) instead of a polish finding." Line 6:
  "user-facing clarity and feedback states (first screen, status, end of a task, restart)".
- **Risk:** low. **Check:** census.

### P19 (B). Plan-review examples name one project's domain
- **Files:** `reviewer/plan-review-system.md` lines 5, 6, 9 ("physics/simulation, renderer, input, AI mode, bracket/history"; "best-of-3 requiring
  2 wins"; "WebGL context `gl`").
- **Failure:** over-fitting (interventions 107, 110 came from the championship fixture; the wording carried over).
- **Change:** generic forms: "a missing subsystem the request implies"; "domain rules such as a count that must be reached to win"; "a module that
  needs a platform resource explains how it is tested".
- **Risk:** the concrete examples may have helped the 35B model; measure.
- **Check:** census; `test_prompts` fixture-domain lint extended to `bracket`, `best-of`, `WebGL`.

### P20 (B). Visual review: name the cause only from evidence
- **Files:** `validator/visual-review-system.md` line 19.
- **Failure:** A15: repairs fed on "likely cause" prose stalled.
- **Change:** "<the defect; then `cause:` only if the telemetry or a file shows it, else `cause: unknown`>".
- **Effect:** the repairer stops chasing guesses presented as findings.
- **Risk:** low. **Check:** census; G5 evidence packet replaces this later.

### P21 (C). Worker stance: the composing worker owes a call for each dependency
- **Files:** `stance/role-sentence.md` lines 4–5 (specialist developer).
- **Failure:** A7/A8 seen from the worker: a developer with many deps may import and not call.
- **Change:** "If your card lists modules you assemble, each must be called as the contract states; a module you import and never call is a defect
  in your piece."
- **Risk:** applies to every developer; mostly redundant once P4 puts the table on the card. **Check:** live run only.

### P22 (C). Planner single-reply path: the same composition sentence
- **Files:** `planner/system.md` lines 59–64; `planner/prose.md` 21–24.
- **Failure:** run-1 used this path (22 modules) and also had a single sink; seven manual fixes before it played.
- **Change:** one rule: "The item that assembles the deliverables (an entry, a page, a CLI) lists in its contract every module it calls and how;
  its acceptance checks the calls happen."
- **Risk:** the `--min-speedup` repair text ("more INDEPENDENT deliverables") pulls the other way (brief §C); benchmark separately.
- **Check:** plan-bench on the single-reply path.

## 2. Contradictions and duplicates

| # | Rule | Where it differs |
|---|---|---|
| 1 | Worked examples per card | `common/plan-item-rules.md` 6 and `checkPlan`: ≥ 3; `module-card-system.md` 18: ≥ 4 (P6) |
| 2 | Stub content | `planner/system.md` 19 "neutral value"; `module-card-system.md` 23 and `decompose-system.md` 8 "`undefined`"; `triage/needs-plan.md` 36 "neutral value" (P6) |
| 3 | Tester deps | `common/plan-item-form.md` 2 and `planner/system.md` 61 `deps: []`; `module-card-system.md` 21 upstream `dev-*` (P5) |
| 4 | Plan accepted with majors | `plan-review-system.md` 25 vs `src/planner.cpp` `unresolvedBlocking` (P2) |
| 5 | Edit preference | LINES (`edit-syntax` 14), SYMBOL first (`canvas/syntax` 5–8), SEARCH and < 80-line FILE (`repair-system` 16, 19) (P14) |
| 6 | Failed edit | `edit-syntax` 47 "one that cannot apply refuses them all"; `canvas/syntax` 10 "the others are kept". True for two runtimes, but the same words "EDIT" mean two transaction rules; the single source must carry both, labelled |
| 7 | Orchestration | `designer/system.md` 32 "cohesive 1–2 modules, no wiring modules" vs `polish-system.md` 7 and module card 25 "wire every subsystem" vs G4 compose items (P4, P9) |
| 8 | Quality framework | `common/gap-polish-framework.md` and `validator/test-audit-system.md` 6–19 and `reviewer/system.md` 36 and `designer/polish-system.md` 7 each restate "hollow render, DPR, elementFromPoint, reset leaks" in different words (P7) |
| 9 | Role name | `architect/answer-system.md` 2 "You are the planner"; the other architect prompts "architect"/"parent"; harmless for the model, confusing in logs |
| 10 | Read allowance | `edit-syntax` 11 "two read-only replies ... without costing a turn" vs `canvas/read-instruction` "at most two replies may be reads"; earlier review left this open (one wording, parameterised) |
| 11 | Severity words | plan review: `blocking/major/minor`; plan polish: `major/minor`; reviewer: `value 1–3` and `proposed`; visual: `blocking/major/minor`. Not wrong, but G4/G5 will need one mapping to obligation status |

## 3. Rules the prompts state that nothing enforces

- `plan-review-system.md` 25: `revise` iff a `major` exists; majors do not hold the plan (P2).
- `plan-review-system.md` 12: "re-emit every unresolved prior finding"; the stagnation signature ends the loop when the re-emitted set is unchanged,
  so dutiful re-emission ends review (`prevFindingSig`). The prompt and the stop rule pull apart; G4's conversion replaces both.
- `test-audit-system.md` 17: viewport sizes and input methods: no journey field supports a viewport (P11).
- `test-audit-system.md` 41: "under 15 s per file", "deterministic": no gate reads it (the runner's timeout does, without saying so).
- `module-card-system.md` 21, 22, 25: real-upstream testing, acceptance naming the test file, per-node observable verification: no check reads
  `card.acceptance` text (statement floor off in `full-polish@2`, brief §A1).
- `designer/frame-system.md` 11: numbered `R1…` obligations: nothing parses them (G2 will); `reviewer/system.md` `R` clauses have no source in a
  planned run (backlog, earlier review).
- `stance/push-back.md` 2: "the tester owes each fact a test or a CONCERN": no check counts facts against tests.
- `repair-system.md` 7: "NEVER modify L1 tests": enforced? Not found in the repair path during this review; verify before relying on it.

## 4. Rules a gate enforces that no prompt tells the model

- Journeys beyond 8 and steps beyond 25 are dropped (`runner_node.cpp` 343, 353) (P11).
- `clickAt`, `move`, `drag` journey actions exist (P11).
- `click`/`clickText` hit-test and skip hidden, disabled or covered targets (the corrected drive, audit "Final drive"): the auditor is not told
  that a covered button fails the journey, which is now the commonest reason a journey fails (A "AI pilot ... button covered").
- The entry module's tester and developer receive every leaf as a dependency (`planner.cpp` ~560); the module-card prompt does not say why
  `Test deps` is long, so the model cannot decide what the entry must actually call (P4).
- `VISUAL_FINDING` severity is read by substring (`validator.cpp` 580: any line containing "major" scores as major), so a `minor` finding whose text
  says "major" fails the verdict. A parser defect, not a prompt one: tighten the parser to the second field.
- Designer `Size:` over 3500 forces division: stated (line 34). Kept.
- `rejected-retry` and correction-turn limits: stated in the architect prompts; not stated in `planner/module-card-system.md`, whose loop retries
  up to 6 times with `Fix error:` and stops on a repeated error (`planner.cpp` ~592). One sentence would let the model know a repeat ends the item.

## 5. Wording a small model is likely to misread

- `reviewer/system.md` 39: "(`wrong` or `edge-case` gap)": `edge-case` is not a valid `question` value; a 35B model may write
  `FINDING | edge-case | ...`, which is refused. Write "as `wrong`, or as `gap` for an unhandled edge case".
- `reviewer/plan-polish-system.md` 6–8 numbers its categories 1–3 directly after the framework's own 1–3 (rendered partial): two numbered lists
  with different meanings run together. Give the categories a heading.
- `planner/system.md` 2 and `module-card-system.md` 2: "Workers ... see ONLY their own card" next to module card 21 "test against the real accepted
  upstream modules": a model may infer the tester cannot see upstream code, and mock it. Say what the tester is given (the upstream's accepted file
  via `deps`).
- `test-audit-system.md` 22: `CONVERGED` "if a prior round already covered all meaningful ..." is easy to emit on round 2 with 3 journeys for 36
  observables. Tie it to P12: "only when every obligation names a passing journey or test".
- `designer/frame-system.md` 8: the `Kit:` example list (`web/3d@1, web/app@1, cpp/app@1, py/app@1`) is copyable; a model may pick the first.
  Prefer "`Kit: <an id from # Available Kits>`".
- `designer/ideate-*`: "6 to 9 axes, 3 to 6 ideas each" then "select the highest-leverage expansions" without a budget: up to 54 ideas compete
  for selection with no stated size limit, the likeliest single source of the 117-module plan. A selection budget relative to the request
  ("at most as many expansions as core obligations") is a C-ranked idea that needs the benchmark.
- `stance/plain-piece.md` 1: `{{verb}} only the files` reads well only for "write"; check the other values rendered.

## 6. On the census

Keep it, as the brief says, as a ledger rather than a baseline: every proposal above is judged by reading its census diff, and `markerGlued`
and "every file rendered by some case" are cheap guarantees worth keeping. What it cannot do is say whether a change is better; the plan-bench
fingerprints (P9, P16, P22) and the delivery-faults zoo (P11–P13) are the judges for these proposals. Two additions would raise its value: a case
per Kit for the specialist worker (so P7 shows a smaller `cpp` render) and the literal-marker lint of P15.

## 7. Suggested order

1. P1, P2 (or its code twin), P3, P5, P6, P11, P13: small, each tied to a recorded row, one role per PR (reviewer; planner module card; validator).
2. P7 and the `test_prompts` Kit-term lint, then P19, P16, P17, P18, P20 (generalisation sweep).
3. P4, P8, P9, P10 with plan-bench seeds before and after (they move plan shape).
4. P15 with Sub0Canvas as its own change.
5. P12, P14 once the `eval` and SYMBOL questions are verified; P21, P22 only with a live run.

## Do not change

- The output forms and their parsers' line formats (`VERDICT`, `STATEMENT`, `FINDING` eight parts, `SCOPE`, `CONCERN`, `=== FILE`/`UNTIL`),
  and the reviewer's trace rules (`reviewer/system.md` 29, 35): precise, parser-tested, and the trace honesty sentence is the best guard against
  buried gaps in the set.
- `reviewer/system.md` 22: `met` with empty evidence counts as unverified. Right, and it is the seed of the G2 status vocabulary.
- The `closed` standing texts byte for byte (E1 pin), and `stance/concern-syntax.md` kinds: `missing (nobody owns it)` and `too-big` are the
  worker-side channel for exactly the ownership gaps the audit found.
- The architect prompts (`answer`, `arbitrate`, `revise`, `rearchitect`, `decompose`): their WHAT YOU ARE GIVEN sections and correction-turn
  contract are recent, evidence-based and not implicated in any audit row. The decompose worked example (parse/report) is a good, domain-free model.
- `architect/repair-review-system.md` line 3 (trace the first failing assertion from fixture through subject; interventions 140, 142): it is the
  structured-diagnosis wording G5 wants; reuse it in `validator/repair-system.md` rather than rewriting it.
- `common/plan-item-form.md` / `plan-item-rules.md` as the single schema copy, apart from the tester-deps note (P5).
- `planner/system.md` PRIORITIES and HARNESS LIMITS (limitations with `blocking:false` as the copied literal).
- `designer/system.md` field rules and checklist (parser-matched, line-start exact), apart from lines 31–32 (P9).
- The `test-audit-system.md` sentence on line 16 ("Opening a canvas, a changing pixel, or zero errors alone cannot establish that an interaction
  works"): correct and generic; P12 strengthens the example to match it.

## Needs a live run to judge

- Whether P4's registration table fits the card limit for a wide entry, or forces composing parents (P9) as intended.
- Whether P7's Kit-neutral framework loses web-worker quality the common copy was adding (compare a web Kit run before and after).
- Whether P8's facing/handle conventions are carried from the brief into the cards and honoured by isolated workers (A6 class).
- Whether P9/P16 bring plan shape back into a band for the medium request without making small requests grow parents (plan-bench live seeds,
  35B bar).
- Whether P12 (one check per obligation) lets the 35B auditor converge within its rounds, or whether G2's mechanical derivation must do it.
- Whether P13's "change the assumption" sentence breaks the 9 → 9 stagnation without G5's evidence packet.
- Whether P2's interim severity wording raises held plans on small requests above what the owner accepts.
- Whether `eval` journey steps can fail a journey (needed for P12's example) and whether validator repair applies SYMBOL edits (P14): code
  questions, answerable offline before any run.
