# Backlog

Open work only. **Done work is in `git log`; direction is in [PROJECT.md](PROJECT.md); open owner decisions are in [STATUS.md](STATUS.md#4-open-owner-decisions).**

## Now (Immediate Blockers & Active Milestone)

1. **Canvas backbone & front door (next milestone):**
   - Backbone adoption (one run store, `orchestration`/`control`/`test`/`bench` layers, scheduler subscription, `run coverage` baseline): [sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md).
   - Viewer front door (F1–F5, SQ0–SQ7, retiring old native portal in F1): [sessions/canvas-front-door.md](sessions/canvas-front-door.md).
   - Traceability before F1 (T5–T8/T10, lost-data fixes): [sessions/traceability-f1.md](sessions/traceability-f1.md).
2. **Fix 3 full-tier tests broken by Sub0Canvas qualified C++ names (2026-12-08):** `test_heal`, `test_nearpass`, `test_thrash` expect unqualified `evaluate` / `Parser::term` while Sub0Canvas tree-sitter emits `calc::evaluate` / `calc::Parser::term`. Decide canonical section name vs symbol and update `tests/calculator_fake.hpp` + fork checks.
3. **Many writers on one file:** K0–K4, R1, L2/M1, reconciled section write claims: [sessions/many-writers-after-backbone.md](sessions/many-writers-after-backbone.md).
4. **Tester gate redesign:** fixed 7/10 fail-on-stub share ended the 2026-12-03 browser-OS run: [sessions/tester-gate.md](sessions/tester-gate.md).
5. **Folding structured rows:** move compact fold-line parsing and `path:line` issue-focus round trips onto Sub0Canvas structured rows.

## Next (Unified Workflow & Design-First)

- **Unified workflow phases U0–U8:** one cycle for all disciplines, plan as canvas docs, kept work & arbitrator, generic sizing/parallelism ceiling, telemetry, micro-delegation: [sessions/unified-workflow.md](sessions/unified-workflow.md).
  - Open groundwork: GW5 (pack-class & invisible-module fixtures), GW6a (`run salvage`), GW6b (`plan consolidate`), GW7b (turns/calls in compact status), GW7d (`sub0squad preflight`), GW9 (neutral telemetry snapshot & client floor), GW11 (Sub0Canvas CG1/CG3), GW12 (L2/L3 + faulted daemon runs), GW13 (infra retry-then-pause), GW14 (parked behind GW21), GW15 (viewer migration), GW18 (`READ` in forked sections), GW22 (planner push-back behind switch), GW24 (parked page outline-then-delegate), GW25/GW26 (contradicting suites, concern routing, remaining status gaps), GW28 (layered iterative planning), GW29 (test-on-standin precheck).
- **Design-first & fidelity past green:** enable `design.md` in a built-in process; build S1 (scoping), A1-rest, P1 (prompt lineage), D3 (card review), D4 (expert charter + H2–H6), D5 (test push-back), D6 (rounds after green), rating kit, contradicting-suites check: [sessions/design-first.md](sessions/design-first.md).
- **Built-page gates:** gates that actually drive the built web page (close/reopen windows, tie delivered page to tested modules).
- **Slot model (L2/L3 statement/expression grain):** [sessions/slot-model.md](sessions/slot-model.md).
- **Proving ladder & reasoned workflow decisions:** hello world end-to-end on local model; replace hard `--min-speedup 2.0` bar with reasoned sizing; test plan before tests; fix `build/calc_cli` string in `src/harness_cpp.cpp` for app-only projects: [sessions/tier-work-resume.md](sessions/tier-work-resume.md).
- **Scientific calculator clean-slate receiving case:** Issue #7 ([EXPERIMENTS.md](EXPERIMENTS.md#4-clean-slate-scientific-calculator-receiving-case-issue-7)); single scope clarification through inbox.
- **Engine integration:** `Sub0LlmEngine` / `Sub0LlmModelRegistry` ([sessions/engine-registry-integration.md](sessions/engine-registry-integration.md)) and async/canonical `/slots` capacity discovery (folded into U1).

## Experiments & Measurement Queue

- **Core queue E1–E10:** [EXPERIMENTS.md](EXPERIMENTS.md#5-experiment-queue-e1e10) (E1 specialist stance & planner wording A/B, E2 KV window plan, E3 plan-lint in repair, E4/E5 plan format, E6 slot save/restore, E7 executor A/B, E8 decode curve, E9 spec-check turn, E10 20-seed clean-slate campaign).
- **T0 reasoning & workflow seams:** structured alternatives, compact repair context, scratch checks ([sessions/canvas-reasoning-workflow.md](sessions/canvas-reasoning-workflow.md)); GitHub Issues #2 (manager-led isolated retry), #3 (workflow extension seams), #4 (prompt restatement diagnostic), #6 (staged unary-minus proving grounds).
- **Issues layer A/B:** off vs adaptive (`SUB0SQUAD_ISSUE_LAYER=0|2`) and inline (`SUB0SQUAD_ISSUE_INLINE=0|3`) on clipped cases (`bugs-10`+, n=10).
- **Metrics & reconciliation:** per-session ledger rows with `purpose`, 2% engine reconciliation, engine ticks, `sub0squad metrics`, Craft Score ([METRICS.md](METRICS.md)).
- **T0 DAG Step 5:** switch `GATE` to tops + `RELEASE` to all 30 nodes, wire `REQUIRES` in `gate_t0.py` ([BLOCK_PROVING_GROUNDS.md](BLOCK_PROVING_GROUNDS.md)).
- **Tool surface:** production canonical 5-op table, `--encoding native` arm, multi-address & blind adoption cases ([TOOL_SURFACE.md](TOOL_SURFACE.md)).

## Later & Quality

- **Intermittent test flakes under load:** `test_planner` and `test_e2e` each failed once under load and passed on rerun—capture full output if either recurs.
- **Portal:** work overview slices 3–4 ([PORTAL_WORK_OVERVIEW.md](PORTAL_WORK_OVERVIEW.md)); remote summary viewer rebased onto front door ([sessions/portal-access.md](sessions/portal-access.md)).
- **Script fix:** `scripts/campaign.py` `mem_available_mib()` defaults to 1 TiB on Windows until `Sub0Platform` Python host module lands.
- **Unbuilt process features:** `Plan::extended`, timeboxes, `--capacity-classes`, auto-scaling in harness, larger sandbox project (knowledge store).
- **Sibling repositories:** `Sub0Canvas` gaps CG1–CG11 ([sessions/unified-workflow.md](sessions/unified-workflow.md)) and FD1–FD13 ([sessions/canvas-front-door.md](sessions/canvas-front-door.md)); `Sub0Platform#1` owns remaining cross-repo platform moves; `Sub0LlmEngine` owns Qwen3.8-27B CUDA fault brief; `Sub0Llm` FetchContent→CPM migration & issues #100/#101.
