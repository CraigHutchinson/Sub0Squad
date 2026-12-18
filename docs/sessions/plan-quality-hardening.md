# Planning Quality Hardening: Static Verification, Stateful Review, and Brief Errata

Status: in progress (2026-12-18). Backlog: [../core/backlog.md](../core/backlog.md). Grounded in [../core/project.md](../core/project.md), [design-first.md](design-first.md), and [3d-production/development-evidence.md](3d-production/development-evidence.md).

## Goal

Eliminate the structural planning-quality failure classes surfaced by the 4-arm Qwen4-35B 3D Tennis Championship study (`Arm 4d`, Neon multi-discipline review): broken ESM import paths/extensions across isolated per-module stubs, oscillating plan reviews against poisoned design briefs, silent acceptance of plans with unresolved `blocking` findings, and single-sided re-authoring of cross-module interface mismatches. All fixes are generic to the shared harness — no topic-specific rules.

## Design

### 1. Canonical Per-Module File Paths (`src/planner.cpp`)
- In `--per-module` mode, assign each leaf module a canonical, deterministic source file path (`src/<slug>.mjs` for `web/app@1` / `web/library@1`, `src/<slug>.py` for `py/app@1`, `src/<slug>.cpp` for `cpp/app@1`, plus `index.html` on the final entry module for `web/app@1`).
- Publish every sibling module's exact file path in `# All Modules` (`- app.constants (dev-app-constants, file: src/app-constants.mjs): ...`) so isolated module calls never guess conflicting directory layouts (`./constants.mjs` vs `./app/constants.mjs`).

### 2. Deterministic Pre-Review Static Plan & Scaffold Validator (`src/plan_checks.cpp`)
Runs mechanically (zero LLM calls) after plan assembly and before every LLM Plan Review round:
- **Relative ESM import path resolution:** For every `.js`/`.mjs` file in `plan.scaffold`, resolve relative `import ... from './...'` / `'../...'` and dynamic `import('./...')` targets against the importing file's directory; flag any target missing from `plan.scaffold` and any missing `dev-*` dependency edge between importing and target items.
- **Named export symbol parity:** For every `import { a, b as c } from './target.mjs'`, verify that `a` and `b` are exported (`export function`, `export const`/`let`/`var`, `export class`, `export { ... }`) in the target scaffold file.
- **HTML module script check:** For every `.html` file in `plan.scaffold`, verify local `<script type="module" src="...">` paths resolve to a real scaffold file.
- In `--per-module`, feed any static scaffold errors directly back to the owning module(s) for targeted repair *before* spending a Plan Reviewer call.

### 3. Stateful Plan Review Ledger, Paired Re-Authoring, Brief Errata, and Blocking Gate (`src/planner.cpp`, `registry/prompts/reviewer/plan-review-system.md`)
- **Stateful finding ledger:** Assign stable IDs (`F1`, `F2`, ...) across rounds and pass `# Prior Open Findings` into each subsequent Plan Reviewer prompt so the reviewer verifies prior fixes instead of oscillating or dropping unresolved issues.
- **Controlled `design-brief.md` errata (`brief-errata`):** Allow the Plan Reviewer to emit `FINDING | brief-errata | brief | blocking | <correction>` when `design-brief.md` itself contains a contradiction or domain error (e.g. swapped dimensions). Append `## Errata (Plan Review Round N)` to `design-brief.md` so subsequent re-authoring and review rounds converge on the corrected ground truth.
- **Paired cross-module re-authoring:** When a `blocking`/`major` finding names multiple items or an `interface` mismatch, re-author all implicated modules together with their current sibling contracts shown.
- **Stagnation early-stop & blocking gate:** Stop early when the exact same blocking/major finding signatures repeat across consecutive rounds (stagnation); never silently accept `plan.json` if unresolved `blocking` findings remain — fail with a clear diagnostic pointing to `plan-review.json`.

### 4. Configurable Planning Quality Levers & Thin Stubs (Arm 5 Follow-up)
- **Severity discipline (`plan-review-system.md`):** Any cross-card contradiction (sign, axis, unit, scale, function arity, or worked-example formula mismatch) and any singleton state that blocks required concurrent instances is always `blocking`, never `minor`.
- **Strictness lever (`--plan-review-strictness standard|strict`):** `standard` (default) revises `blocking` + `major` findings; `strict` also tracks and revises concrete `minor` findings so caught defects cannot be silently dropped across rounds.
- **Finish-quality / embellishment loop (`--plan-polish`, `--plan-polish-rounds <N>`, `plan-polish-system.md`):** Normal iterative workflow capability that runs *after* functional review returns `VERDICT: accept`. Controlled by a determinism/iteration lever (`--plan-polish-rounds <N>`, converging early on `VERDICT: accept` / no further proposed expansions or stagnation). Every polish edit undergoes full due-diligence re-verification (static ESM/symbol + thin-stub checks), and a polish pass may expand the plan (including opening new modules when justified) until convergence.
- **Structural non-functional scaffolds (`module-card-system.md`, `plan_checks.cpp`):** Refuse export-less `.js`/`.mjs` stubs, imperative control flow / stateful collections (`for`, `while`, `switch`, `new Map`, `new Set`, `addEventListener`, `requestAnimationFrame`), and multi-statement exported function bodies — with no arbitrary total line cap so large-project facades scale freely while small-module or single-line minified implementations are caught. Always use `web/app@1`'s native `src/<slug>.js` convention (listed in tester `card.include`) so `intent: new` tests fail cleanly against stubs.
- **Codified workflow bundler (`sub0squad project bundle <wf> [--scope plan|node:<id>|product|all] [--out FILE]`):** Offline-readable CLI tool exporting any workflow slice into one deterministic reviewable Markdown packet.

## Done Means

1. Deterministic unit tests in `tests/test_plan.cpp` prove broken relative ESM paths, missing exported symbols, missing `dev-*` dep edges, and broken HTML `<script type="module" src="...">` are caught mechanically.
2. `build_current`, `test_plan`, `test_planner`, `test_design`, `test_reviewer`, `test_prompts_census`, `test_topic`, `test_cli_docs`, and smoke `ctest` pass 100%.
3. Arm 5 (`designed-per-module`) on `qwen4-35b-a3b` produces a statically valid, review-clean `plan.json` (zero broken ESM imports, zero unresolved blocking findings) and is verified + pushed to `origin/main`.
