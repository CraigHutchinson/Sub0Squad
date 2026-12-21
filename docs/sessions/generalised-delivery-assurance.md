# Follow-up Session: Generalised delivery assurance

Status: open (2026-12-21, Opus-class design). Backlog: [../core/backlog.md](../core/backlog.md). Baseline: milestone `lylat-run-2-2026-12-21` ([audit](../proving/lylat-milestone-audit.md): plan 3.2, parts 8, assembled behaviour 1.0, report honesty 2, all /10). Model: [development evidence](../architecture/development-evidence.md), [loop core §5.6](../architecture/loop-core.md#56-the-acceptance-floor-and-the-records-of-a-decision).

## Goal

Move acceptance from *node accepted* to *behaviour evidenced* for any request and any Kit, in five whole increments (G1–G5), each proved offline with scripted agents and fixtures before any separately authorised real-model run. Measurement lands first (scorecard, planner benchmark). Not in scope: repairing the milestone product, project-specific checks, frontier tiers.

## A. Problem and conclusions (audit rows in brackets)

1. **Obligations never reach checks** [12, 14]. 36 vision `Observable:` lines became 3 journeys; the statement floor (`card.acceptance`, `covers: aN`) is off in `full-polish@2` and has no root scope. `writeReport` (`src/kit_gate.cpp`) writes the "all N items accepted" summary inside `runIntegrate`, *before* validation.
2. **Composition is nobody's work** [1, 4–6, 9, 10]. Both plans hold zero `Work::compose` items; one entry leaf depends on every module (fan-in ratio 1.0 in both runs); shapes, axes and handles are undeclared. `runLlmPlanner` (`src/planner.cpp`) routes findings by leaf-slug substring (`notesByMod`, `polMap`), so a *missing* owner matches nothing and the loop exits; `unresolvedBlocking` ignores `major`. Designer polish appends prose (`runLlmDesigner`); duplicates are judged by exported name.
3. **Gates read source, not behaviour** [1–3, 7, 8, 11, 13]. `findDeadModules` in `kDrive` (`src/runner_node.cpp`) counts imports; drive text is re-parsed in three places (`checkDriveDefects`, and twice in `src/kit_gate.cpp`); journeys are sliced at fixed counts; one viewport, no touch, no lifecycle or layout census; nothing fails closed.
4. **Repair lacks structure** [15]. `runLlmValidator` retries prose repairs (9 → 9, 8 → 8); `sendDown` (`src/daemon_workflow.cpp`) picks owners by file-name text with fixed weights.
5. **Lifecycle verbs destroy resumability** [16]. `endRunningWork` (`src/first_use.cpp`) cancels on `down`; `doWorkflowResume` takes only `paused`; `doWorkflowRetry` only plan items.
6. **Plan shape drifts unmeasured**: 22 modules/92 edges, then 117/875, for one request.

Every mechanism is stated over obligations, composition, contracts, lifecycle and environment, which any request (calculator, document tool, browser OS, service, game) has; Kit specifics are Kit data.

## B. Design

### G1. Truthful lifecycle and measurement

- **Lifecycle.** `down` pauses (`down --cancel` cancels); `resume` accepts `paused` and `cancelled`; `retry` accepts `root.<stage>` (reset in the resumed-record handling of `src/workflow.cpp`). One state × verb table in code drives the CLI card and a test over every state, including re-opening `succeeded`. *Non-game:* `down` mid-validation of a calculator must not strand it.
- **Report at finish**: `report.md`/`deliverables.json` are written on `workflowFinished` from terminal state and open findings.
- **Scorecard** `validation/scorecard.py` (outside the harness, per the clean-slate invariant in [experiments.md](../proving/experiments.md)): `score WORKFLOW_DIR [--oracle F] --out card.json`, `compare A B`, `ratchet NAME card.json --reason T`, `selftest`. Reads the workflow's plan, review, design, journal, validation and report files plus G2/G3's `obligations.json`/`observations.json`. `validation/scorecard/rubric.json` keeps the audit's plan dimensions and weights, each 10 × a measured ratio: traceability (owned and checked ÷ obligations), composition (owned with a compose/contract item ÷ composition obligations), contracts (shared boundaries with contract and real-consumer test ÷ boundaries), ownership (1 − multiply-owned ÷ obligations), decomposition (leaves with card, gate, own test ÷ leaves), test strategy (real-upstream tests ÷ items with upstream), staging (core proved before breadth ÷ core). Parts = accepted ÷ items and passed ÷ tests; assembled = proved ÷ applicable obligations; honesty = consistent claims ÷ claims. Raw counts print beside every score.
- **Milestone re-score** from a pinned external oracle `validation/milestones/lylat-run-2-2026-12-21/oracle.json` that enumerates the playtest rows (data, not engine), pinned as `…@mech`; comparisons are mechanical on both sides.
- **Benchmark** (section C) and its first baselines are cut here, before G2–G5 change anything.

### G2. Obligation evidence matrix

- **Derive** after design from request clauses (split mechanically, confirmed by the designer), vision `Observable:` lines and G4's conventions → `obligations.json` (`obligations-1`: `id oN, text, source, tags [core | context: | input:], owner, checks, status, evidence, waiver`). Reuse statements: `covers: oN` (as `src/verdict.cpp` parses `aN`); `statementIds` (`src/node.cpp`) gains root scope.
- **Status** `proved | failed | not-exercised | waived` (conflicting or stale → `not-exercised` with reason); evidence pins job and artefact.
- **Gate:** `src/predicate.cpp` gains `obligations.open`, `obligations.unproved(TAG)`; processes finish on `job(validator).succeeded && obligations.open == 0`, else `failed` with counts. Waivers record authority and stay in the denominator.
- **One check per obligation**, authored by the validator audit (`registry/prompts/validator/test-audit-system.md`); `kDrive` drops its slices and shares the deadline. Unchecked is `not-exercised`, never dropped.
- **Report** and `deliverables.json` quote the matrix ("12 of 40 proved, 9 failed, 19 not exercised"). *Non-game:* an unjourneyed "exports PDF" keeps a document tool from `succeeded`.

### G3. Runtime-observing gates

The Kit driver writes `observations.json` (`observation-1`); the engine reads only that, retiring free-text `Delivery::driven` (`include/sub0squad/runner.hpp`) and its three parsers. Each observer reports `observed`, `violated` or `not-exercised: <capability>` (fails closed).

| Observer (engine contract) | Web Kit | C++/CLI Kit |
|---|---|---|
| Consumption: modules *executed during journeys*, not just imported | export-call counts | coverage per unit |
| Registration: compose contract's declared vs observed | declared state probe | handler table dump |
| Faults: any callback, first stack, loop liveness | per-frame errors, rAF heartbeat | signals, event-loop heartbeat |
| Environment: platform services real or faithfully stubbed | gesture-unlocked audio, touch, storage | filesystem, stdin |
| Lifecycle: start/stop/restart counts; repeated growth is a leak | DOM, canvases, listeners, timers | fds, threads, memory |
| Contexts: each obligation's `context:` tag | Kit viewports, overflow, target size | terminal width, locale |
| Input → state → output beyond an equal idle control window | hit-tested pointer, keys, touch | argv/stdin → stdout, exit |

Kits declare `contexts`, `inputs` and `observers` in `kit.json`; ergonomic minimums are Kit data (published guidelines), not engine constants. The state probe is a read-only part of the compose contract. `tests/helpers/browser.mjs`, byte-identical in `web/app@1` and `web/3d@1`, becomes one shared helper with `touch`, `viewport` and `census` primitives.

### G4. Composition-first planning

- **Ownership by responsibility:** sections declare `Owns: oN` and `Delegates: oN to <section>`; `src/design.cpp` flags orphans and undelegated duplicates. The model claims; the engine checks.
- **Compose and contract items:** each branch gets a `compose` item (registrations, wiring, state probe); each boundary shared by two or more modules a `contract` item (fields, units, axes, handles, lifecycle, plus a validator). Producer tests validate outputs; consumer tests use fixtures from the *real* producer. `src/plan_checks.cpp` refuses plans lacking either.
- **Vertical slice:** `process-2` gains `delegate.slice` (obligation-tag predicate, default `core`): build the closure of slice owners and compose items over scaffold stubs (`startingFiles`), integrate, and require slice obligations `proved` before releasing the rest. Single-path plans collapse to today's flow.
- **No acceptance over open gaps:** open `blocking`/`major` findings, routable or not, convert to a new authored leaf (missing owner), routing by obligation id (existing owner), or a waiver with authority. Stagnation or the `--max-plan-reviews` failsafe without conversion records `accepted-with-deficiency`; affected obligations start `not-exercised: plan gap`. Findings gain an `obligation` field; the fixed "At most 12 FINDING lines" goes.
- **Polish in place:** structured `add-owner | amend-owner | merge-duplicate` edits to `design.md`, re-projected and re-checked (absorbs the ownership section of [plan-quality-hardening.md](plan-quality-hardening.md)). *Non-game:* a browser OS gets a shell compose item, a `window-handle` contract and a slice (open, type, save, reopen) before other apps.

### G5. Structured repair

- **Evidence packet** per finding: obligation ids, check trace, census diff (declared, registered, executed), first fault and stack, state before/after input, last attempt's diff and fingerprint delta.
- **Route by responsibility:** obligation → owner; never-executed module → owner of the compose item that should register it; contract violation → contract owner, both sides re-tested.
- **Stagnation escalates:** fingerprint = sorted (obligation, check, fault signature). An identical fingerprint never retries the same owner and strategy; the move ladder (`src/moves.cpp`: `adaptive-repair`, `revise-tests`, `rearchitect`, `escalate`) changes owner, then strategy, then holds with a recorded stop.
- **One repair path:** the validator authors checks and evaluates the matrix; repairs reopen owner nodes in the node loop.

## C. Planner and design consistency benchmark

> **Status after G1d (2026-12-21).** The offline half is built: `validation/plan_bench/bench.py` (`fingerprint`, `invariants`, `pin`, `check`, `selftest`), pinned request texts in `requests.json` (small: the T3 calculator CLI; medium and large texts are still to be written; the blueprint names `calculator-web`, `text-stats-web` and `os-mini-web` are NOT requests, a known blueprint starts at once and skips the planner), and one recorded baseline, `lylat-wars@recorded` (run-1 and run-2). What differs from the text below: a single sink is the normal top-level assembler and is not a failure (the failure is a flat star with no composers, which needs G4's compose items); `plan-review.json` does not mark plan-polish rounds, so acceptance and the open findings at acceptance cannot be read from it (backlog: mark them, or read the engine's issue store); counts are plan items (44 and 234), the audit's module counts are 22 and 117; `run --offline` and the keyed replay engine are not built. How it is run: [../proving/g1-delivery-assurance-process.md](../proving/g1-delivery-assurance-process.md).

`validation/plan_bench/` runs design and planning only (`--stop-after plan`) on pinned `requests/`: **small** the T3 calculator CLI (`REQUEST` in `validation/tiers/product_tiers.py`); **medium** and **large** (a browser desktop with file manager, editor, terminal, settings and persistence): texts to be written; **historic** the milestone request.

- **Fingerprints**, normalised by obligation count O: modules ÷ O, edges ÷ items, max fan-in ÷ modules, compose items ÷ branches, contract items ÷ shared boundaries, duplicate and orphan obligations ÷ O, owned-and-checked ÷ O, verdict and open `blocking`/`major` at acceptance, review rounds, leaf `Size:` relative to `DesignLimits::divideAt`, vision format (`Observable:` lines).
- **Invariants fail outright**: open majors accepted without waiver, a branch without compose, orphan obligations, a flat star (one entry wiring every module directly, no composers). Built offline today: only an empty plan fails; the rest wait for G2, G4 and marked review rounds.
- **Bands are distribution-free.** A candidate drifts when its seed range misses the baseline range; proportions use non-overlapping 95% Wilson intervals ([statistical bar](../proving/experiments.md), `wilsonUpperBound` in `src/scenario_compare.cpp`). Seeds are added until two successive seeds leave the range unchanged; a high ceiling is only a failsafe.
- **Pinning.** `baseline/<request>/<engine>.json` (harness commit, rendered-prompt hashes per role, Kit ids, engine, seeds, samples) is in git and changes only through `scorecard ratchet`.
- **Offline (CI, `full` tier).** Recorded calls keyed by (role, call key, rendered-prompt hash) replay through current code via a new keyed mode of `tests/fake_engine.hpp`, which today answers in script order and so cannot serve parallel per-module calls. A hash miss serves the same-key reply marked `stale`: invariants and routing are still judged, and bands report `needs live rebaseline`. `mock-designer`/`mock-planner` fixtures give each invariant a positive and a negative case.
- **Live (authorised):** `bench.py run --engine SPEC --seeds auto` covers small and medium requests; large and historic run only on request; cost comes from the run ledger.
- **Motivating example.** One sample per run is too few for bands, and the tool says so. The invariants fail both runs anyway: a single sink, no compose items, and run 2 accepted with two open majors. Vision format drift (0 → 36 `Observable:` lines) is flagged. Run 2 would have stopped before 234 nodes were built.
- **Protecting small plans.** Small baselines are pinned in G1. "Hello world stays cheap" ([loop core §13](../architecture/loop-core.md#13-hello-world-stays-cheap)) becomes a banded call-count fingerprint. Ladder goldens (`test_loop_cases`, `test_e2e`) stay byte for byte, and new behaviour stays off until it shows no regression. The single-reply path's `--min-speedup` repair text ("more INDEPENDENT deliverables") pushes against composition, so it is benchmarked separately from `--per-module`.

## D. The iteration cycle

1. **Pick** the next increment, or the dependency-free scorecard dimension with the largest weighted gap.
2. **Implement** with scripted-agent fixtures and ctest; each claimed row gets detector, mend and fixture in [interventions.md](../proving/interventions.md).
3. **Gate:** `ctest --preset quick`, `ctest --preset full`, `python3 -I validation/plan_bench/bench.py selftest` (the offline replay `run --offline` is not built yet).
4. **Prove end to end** offline with mock agents: `calculator-web`, `os-mini-web`, `text-stats-web` and the **defect-class zoo** `validation/fixtures/delivery-faults/` (small products each planting one audit class, in a web and a C++ Kit; recall = detected ÷ planted). Real-model runs only when authorised.
5. **Score:** `python3 -I validation/scorecard.py score`, `compare` against `…@mech` and the previous card → `out/iterations/<increment>/scorecard.json`.
6. **Record and ratchet:** append to `docs/proving/delivery-assurance-scores.md`; floors in `validation/baselines/` only rise (`--lower --reason` leaves a committed entry); CI checks zoo and benchmark against floors; hand off with commit, commands and evidence path.

**Stop** when G1–G5 meet Done Means and an authorised real-model run meets the targets; stop early, for Opus-class re-review, if two consecutive increments move neither zoo recall nor offline assembled score beyond run-to-run spread.

| After | Plan | Assembled | Honesty | Reason |
|---|---|---|---|---|
| Milestone | 3.2 | 1.0 | 2 | audit (hand) |
| G1 | 3.2 | 1.0 | ≥ 8 | summary from terminal state |
| G2 | ≈ 4.0 | 1.0, now measured | ≥ 9 | traceability 2 → 7 |
| G3 | ≈ 4.2 | ≥ 2.0 | ≥ 9 | faults surfaced; the node loop fixes the cheap ones |
| G4 | ≥ 6.5 | ≥ 4.0 | ≥ 9 | composition 2 → 6, contracts 3 → 6, staging 1 → 6, ownership 4 → 7 |
| G5 | ≥ 6.5 | ≥ 5.0 | ≥ 9 | owner routing ends stagnation |

Iteration target: plan ≥ 6.5 and assembled ≥ 5.0 (above the hand-repaired copy's 3.1), with parts ≥ 8 and small fingerprints in band.

## E. Increments

| | Touchpoints | Detector / mend / fixture | Tests to add | Cost | Retires |
|---|---|---|---|---|---|
| G1 | `endRunningWork`; `doWorkflowResume`, `doWorkflowRetry`; `src/workflow.cpp` reset; `writeReport`, `runIntegrate`; `docs/tooling/cli-card.md` | down→resume, root retry / pause / zoo `cancel-on-down`, `false-report` | `test_workflow` route table; `test_e2e` down-resume; scorecard `selftest` | ctest | cancel in `down`, count summary, hand scoring |
| G2 | `src/designer.cpp`, `statementIds`, `covers:`, `src/predicate.cpp`, `handUp` (`src/loop_engine.cpp`), audit prompt, `registry/processes/*.json` | unproved obligation / authored check, `failed` end / zoo `unreachable-feature` | `test_obligations` (new), `test_predicate`, `test_workflow_stages` | ctest + Chrome | `kDrive` slices, root `statements: off` |
| G3 | `kDrive`, `findDeadModules`, `Delivery`, `browser.mjs`, `kit.json` | censuses, faults, lifecycle, contexts / fail closed, route / zoo rows 1–3, 7, 8, 11, 13 (web + C++) | `test_observations` (new), `test_kit_gate`, `test_kit_cases` | ctest + Chrome | `checkDriveDefects`, both `kit_gate.cpp` parsers, import reachability, `.click()` fallback, duplicate helper |
| G4 | `runLlmPlanner` review/polish loops, `runLlmDesigner` polish, `src/design.cpp`, `src/plan_checks.cpp`, `src/loop_process.cpp`, designer/planner/reviewer prompts | orphan, duplicate, missing compose/contract, open major / add owner, route, waive, slice / zoo rows 4–6, 9, 10 | `test_design`, `test_planner` cap cases, `test_plan`, `test_loop_cases` slice, offline bench | ctest; live bench authorised | `notesByMod`/`polMap` slug routing, prose append, name-only duplicates, 12-finding cap |
| G5 | `runLlmValidator`, `sendDown`, `src/moves.cpp`, `validator/repair-system.md` | identical fingerprint / change owner then strategy then hold / zoo row 15, self-repeating scripted repairer | `test_loop_cases` routing, `test_thrash`, `test_heal` | ctest | validator repair loop, `bestFailed` restore, `sendDown` scoring |

The order is G1 → G5. G4's review-cap conversion is small and may ship early with stubbed obligation ids.

## F. Risks, decisions, non-goals

- **Risks:** instrumentation perturbs timing (cross-check uninstrumented); clause splitting over-fragments small requests (designer merges; small baselines); the slice adds latency (measured); cassettes go stale on prompt edits (visible, batched rebaselines); mechanical and hand scores diverge (both pinned).
- Provisional: one vocabulary, `proved | failed | not-exercised | waived`, replaces `met | unevidenced` in development-evidence.md.
- Provisional: an unconverted open major records `accepted-with-deficiency` by default; `hold` is a policy option.
- Provisional: `cancelled` is resumable; `project cancel --discard` discards.
- Provisional: `divideAt` is derived from the author engine's measured context, not 3500, on benchmark evidence.
- Provisional: the live benchmark runs small and medium requests on the shared local engine (35B bar).
- Provisional: plan-quality-hardening keeps its static ESM work; its ownership/polish section moves here.
- **Stop and ask:** hosted or frontier runs of the proving set or milestone request; Sub0Pipeline/Sub0Pub changes.
- **Non-goals:** game-, ThreeJS- or project-specific engine checks; fixed numeric caps; repairing the milestone product; new multimodal judging.

## G. Audit rows closed

| Increment | Closes | Partly |
|---|---|---|
| G1 | 16 | 14 (honest state; matrix quote in G2) |
| G2 | 12, 14 | 13 (contexts tagged) |
| G3 | 1, 2, 3, 7, 8, 11, 13 | 4, 6 (detected; prevented in G4) |
| G4 | 4, 5, 6, 9, 10 | — |
| G5 | 15 | — |

After G5, no class stays open. Quality beyond the obligations (look, feel, depth) remains review territory and is not claimed.

## Done Means

Section E's tests pass in `ctest --preset full`. The offline benchmark and zoo meet the ratcheted floors. `scorecard compare` against `…@mech` is recorded in `docs/proving/delivery-assurance-scores.md`. Intervention rows exist for audit rows 1–16. The absorbed backlog entries (shift-left integration, observable-to-evidence matrix, import-only reachability, cancelled workflows, responsibility overlap, testable construction contracts) are deleted as they land.

## Corrections to the audit

Resolved on 21 December 2026: items 1, 2, 3 and 4 are folded into [../proving/lylat-milestone-audit.md](../proving/lylat-milestone-audit.md) (plan review mechanism, the 16 areas, corrected hand-repaired score 3.1, the tag). Item 5 stays open. Original list:

1. **Plan review did not reach its cap** (`--max-plan-reviews` defaults to 6). Run-2 round 1 (turn 149) returned `revise` with two majors addressed to `plan` (parent orchestrators, audio bus). These matched no leaf slug, so `notesByMod` was empty and the loop exited, and the plan was accepted because `unresolvedBlocking` counts only `blocking`. "Round 2" (turn 150) is plan polish, which exited the same way. This affects row 10 and the plan-review line of the passes table.
2. **Run-1's plan-review verdict was recorded.** It shows rounds 1–3 `revise` (blocking), 4 `accept`, then two polish rounds that left majors open.
3. **The local tag `milestone/lylat-run-2-2026-12-21` does not exist.** `git tag -l` lists `parked-v1` and `v0.1.0` only, although `MILESTONE.md` names the tag.
4. **The assembled scores cannot be recomputed.** The 16 areas are not enumerated. The matrix has 18 rows with three squad passes, which gives 1.7 if each row counts as one area.
5. **Row 3's "no audio in the headless drive" is unverified.** The Kit helper taps `AudioNode` in real Chrome, and the drive may never have reached play.
