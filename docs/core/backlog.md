# Backlog

Open work only. **Done work is in `git log`; direction is in [project.md](project.md); open owner decisions are in [status.md](status.md#4-open-owner-decisions).**

## Now (Immediate Blockers & Active Milestone)

1. **Backbone remainder:**
   - Backbone adoption remainder (job journal onto Sub0Fabric log, GW22 planner push-back: harness gaps are declared and held in the inbox; still open: re-planning from the owner's answer; real-model S0–S4/T0 runs; Front Door F1–F5 / SQ0–SQ7 landed): [../sessions/canvas-backbone-adoption.md](../sessions/canvas-backbone-adoption.md).
2. **Many writers on one file (open follow-ons):** real-model T0 regression cases for R1/M1 and D3–D6 (`K0`–`K4`, `R1`, `L2-rest`, `M1` `three-leaves-one-page` fixture, daemon `run_document`, and `shared_page` refactor landed): [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md).
3. **Tester gate redesign:** fixed 7/10 fail-on-stub share ended the 2026-12-03 browser-OS run: [../sessions/tester-gate.md](../sessions/tester-gate.md).
4. **Folding structured rows & folded API docs:** move compact fold-line parsing and `path:line` issue-focus round trips onto Sub0Canvas structured rows; refresh live IDE MCP UI to `a65ed8c` and run quota-scoped (`smoke` default; `full` gate) live `canvas_batch`/`script` A/B, Codex CLI vs MCP guardian-review comparison, VSIX, and native port-8092 local-model follow-ups ([../proving/shootout/README.md](../proving/shootout/README.md), [../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md)); add `canvas_patch`/`append_continue` and `S3`/`S4` OSS dogfooding ([../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)).
   - **Context vs. visibility trade-off (`isolated` flip-side):** `isolated: true` + `returnFold: false` achieves single-file/multi-file token parity, but hiding sibling blocks, shared imports/types/constants, invariants, callers, or concurrent sibling edits can blind workers in coupled modules. Follow up with configurable visibility modes (`isolated` / `signatures` / `deps` / `neighbors` / `full`), pinned file-level imports/shared declarations, or sibling-change/drift notices, and evaluate both sides on `S3`/`S4` ([../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)).

## Next (Unified Workflow, CLI Tooling & Design-First)

- **Unified workflow phases U0–U8:** one cycle for all disciplines, plan as canvas docs, kept work & arbitrator, generic sizing/parallelism ceiling, telemetry, micro-delegation: [../sessions/unified-workflow.md](../sessions/unified-workflow.md).
  - Open groundwork: GW5 (pack-class & invisible-module fixtures), GW6a (`run salvage`), GW6b (`plan consolidate`), GW7b (turns/calls in compact status), GW9 (neutral telemetry snapshot & client floor), GW11 (Sub0Canvas CG1/CG3), GW12 (L2/L3 + faulted daemon runs), GW13 (infra retry-then-pause), GW14 (parked behind GW21), GW15 (viewer migration), GW16 (`run coverage` real-run baseline), GW18 (`READ` in forked sections), GW22 (planner push-back behind switch), GW24 (parked page outline-then-delegate), GW25/GW26 (contradicting suites, concern routing, remaining status gaps), GW28 (layered iterative planning), GW29 (test-on-standin precheck).
- **Agent tooling on the command line (owner, 2026-12-02):** `sub0squad metrics`, `--json` on `project wait`, a workflow resume verb, agents raising inbox requests, and `project watch` reading a canvas subscription (Sub0Canvas backlog #23). *(Note: `preflight` and `process mends` are built.)*
- **Design-first & fidelity past green:** build S1 (scoping), A1-rest, P1 (prompt lineage), D3 (card review), D4 (expert charter + H2–H6), D5 (test push-back), D6 (rounds after green), rating kit, contradicting-suites check (`designed` built-in process landed): [../sessions/design-first.md](../sessions/design-first.md).
- **Built-page gates:** web workspaces now ship a real-browser helper (`tests/helpers/browser.mjs`: installed Chrome over its DevTools protocol, no dependencies), so worker tests can check layout, WebGL/WebGPU, motion, sound and input. Still open: gates that drive the delivered page against the request (close and reopen windows, tie the page to tested modules), comparing screenshots, judging play, Firefox and Safari (WebDriver BiDi), and running the browser inside an OS sandbox.
- **Dynamic context by default (owner, 2026-11-16):** soft target `squadCtx` vs unified KV (`llama_n_ctx_seq`, `--kv-unified-per-slot N`), compact/split on `finish_reason: "length"`.
- **Slot model (L2/L3 statement/expression grain):** [../sessions/slot-model.md](../sessions/slot-model.md).
- **Proving ladder & reasoned workflow decisions:** hello world end-to-end on local model; replace hard `--min-speedup 2.0` bar with reasoned sizing; test plan before tests; fix `build/calc_cli` string in `src/harness_cpp.cpp` for app-only projects: [../sessions/tier-work-resume.md](../sessions/tier-work-resume.md).
- **Scientific calculator clean-slate receiving case:** Issue #7 ([../proving/experiments.md](../proving/experiments.md#4-clean-slate-scientific-calculator-receiving-case-issue-7)); single scope clarification through inbox.
- **Engine integration:** `Sub0LlmEngine` / `Sub0LlmModelRegistry` ([../sessions/engine-registry-integration.md](../sessions/engine-registry-integration.md)) and async/canonical `/slots` capacity discovery (folded into U1).
- **Multi-engine ladder** — owner-approved hosted launch is built; each live run still needs the owner's request. Open: count planning calls, bind adapter content. M6 needs independent owner confirmation, revocation and provider request limits ([design](../architecture/multi-engine-backbone.md), [brief](../sessions/multi-engine-backbone.md)).

## Pluggable harnesses (owner, 2026-12-14)

Today three harnesses are built in (`web-static`, `cpp-cmake`, `py-unittest`), registered at start-up from `src/harness_registry.cpp`; some code still compares harness names (K0 below). Review and work packages: [kits-and-parts](../architecture/kits-and-parts.md), three foundational increments; the first, a clean-room kit core with the tester gate inside it, is proposed next and awaits the owner. In order:

1. **Plug-in harnesses:** a harness is added as a package, not compiled into Squad; an old and a new version can be installed side by side and a plan names the one it was made for. The web harness now ships both the fake DOM and the real browser; comparing them needs them split into two versions.
2. **More web app types, as later packages:** for example bundled or framework apps, services with a front end, multiplayer and offline apps, other browser engines.
3. **Terminal app harness:** drive a program through a pseudo-terminal; check screen contents, keys and exit.
4. **Windowed app harness:** drive a native desktop app; check windows, input and pixels.

These packages are called **kits**, and nest: each plan node names its own kit and may be planned by its own squad planner, so a library inside an application gets its own lighter workflow ([kits and parts](../architecture/tool-box.md#kits-and-parts)). Library, shared-library and module kits belong in the list above. In progress: the kit core ([increment 1](../architecture/kits-and-parts.md), [build design](../architecture/kit-core.md)).

**In house first** (owner): external kits and parts need an explicit flag and user-defined trust, and are otherwise never searched, fetched or loaded ([rules](../architecture/tool-box.md#in-house-first-owner-2026-12-14)). This comes before any external source is built.

**Bug (2026-12-14, run 8):** with hosted command-line workers, every `llm-architect` job failed at once ("only http:// URLs are supported"), so division and re-architecture never ran; the architect needs the planner's completion profile.

**Windows (owner, 2026-12-14):** development here is Linux only; the kit core is set up and verified on a native Windows machine in its own session: [brief](../sessions/windows-verification.md).

**Old C++ integrator passes a crashing app (found in kit core step 4):** it fails an exit code of 128 or more, so an app ended by a signal
(exit -1) passes. The `ctest` runner's delivery refuses it; the old path goes in [kit core](../architecture/kit-core.md) step 5 to 9.

**Teardown gaps (kit core step 3):** a child that starts its own session and outlives a normally exiting program is only caught by the job shim, and Ctrl+C no longer reaches the programs a run started. Both need support in Sub0Platform.

**Interaction and image capture (owner, 2026-12-14; after the kit core):** the browser helper can already click, type and take screenshots from inside a test. Still to design:
- A worker or reviewer drives the running app and looks at it, not only through tests written beforehand.
- Screenshots and short frame sequences are kept as evidence with each verdict, and shown in the portal and the report.
- A model that reads images judges layout, appearance and play; comparisons against accepted images catch regressions.
- The same for terminal screens and native windows, through their kits.
- Review and testing through capture and control: scripted control of a running app, and a dry run that exercises it before anything is judged.

**Planning, implementing and testing interleaved (owner, 2026-12-14; parked for the next major planning session):** that session designs it clean-room, as a big foundation.
- Seen in the browser-OS runs, "testing paralysis": tests written first held implementations to a narrow, inelegant minimum, instead of edges being found and widened while the code was written.
- Test becomes iterative, after a plan or a spike: guided by the design, covering what is of real value, not limiting it.
- The usual shapes are plan, implement, then test what is needed; or test when something depends on the result, such as a refactor or a fix.
- Planning, implementation and testing run in parallel and iterate at a finer grain. This reopens the tester-first gate, so the kit core's tester rule is only an interim.

## Vision: the tool box

- **A growing library the squad builds from (owner, 2026-12-14):** earlier squad modules, off-the-shelf code, and plugged-in sources (registries, marketplaces, GitHub search) answer a plan's subsystem needs, then get refined. Needs its own design step; first prerequisite is a module name, contract and origin in `plan.json`. Concept and prerequisites: [../architecture/tool-box.md](../architecture/tool-box.md).

## Experiments & Measurement Queue

- **Core queue E1–E10:** [../proving/experiments.md](../proving/experiments.md#5-experiment-queue-e1e10) (E1 specialist stance & planner wording A/B, E2 KV window plan, E3 plan-lint in repair, E4/E5 plan format, E6 slot save/restore, E7 executor A/B, E8 decode curve, E9 spec-check turn, E10 20-seed clean-slate campaign).
- **T0 reasoning & workflow seams:** structured alternatives, compact repair context, scratch checks ([../sessions/canvas-reasoning-workflow.md](../sessions/canvas-reasoning-workflow.md)); GitHub Issues #2 (manager-led isolated retry), #3 (workflow extension seams), #4 (prompt restatement diagnostic), #6 (staged unary-minus proving grounds).
- **Issues layer A/B:** off vs adaptive (`SUB0SQUAD_ISSUE_LAYER=0|2`) and inline (`SUB0SQUAD_ISSUE_INLINE=0|3`) on clipped cases (`bugs-10`+, n=10).
- **Metrics & reconciliation:** per-session ledger rows with `purpose`, 2% engine reconciliation, engine ticks, `sub0squad metrics`, Craft Score ([../proving/metrics.md](../proving/metrics.md)).
- **T0 DAG Step 5:** switch `GATE` to tops + `RELEASE` to all 30 nodes, wire `REQUIRES` in `gate_t0.py` ([../proving/block-proving-grounds.md](../proving/block-proving-grounds.md)).
- **Tool surface:** production canonical 5-op table, `--encoding native` arm, multi-address & blind adoption cases ([../tooling/tool-surface.md](../tooling/tool-surface.md)).

## Later, Platform & Quality

- **Intermittent test flakes under load:** `test_planner` and `test_e2e` each failed once under load and passed on rerun—capture full output if either recurs.
- **Portal:** work overview slices 3–4 ([../architecture/portal-work-overview.md](../architecture/portal-work-overview.md)); remote summary viewer rebased onto front door ([../sessions/portal-access.md](../sessions/portal-access.md)).
- **Codebase & CI hygiene:** migrate remaining `printf` calls to `std::format`/`std::print` layer-by-layer (kernel upward until `git grep printf` is empty); migrate HTTP to Boost.Beast + Asio behind `IHttpFront`/`IHttpClient`; split `test_workflow.cpp`, `client.cpp`, `portal.cpp`; MSVC domain build & ASan/UBSan/TSan/clang-tidy CI; seeded-fault campaign (`registry/faults/*.json`, `--inject`); fix `scripts/campaign.py` `mem_available_mib()` 1 TiB Windows fallback once `Sub0Platform` Python host module lands.
- **Unbuilt process features:** `Plan::extended`, timeboxes, `--capacity-classes`, auto-scaling in harness, larger sandbox project (knowledge store).
- **Sibling repositories:** `Sub0Canvas` gaps CG1–CG11 ([../sessions/unified-workflow.md](../sessions/unified-workflow.md)) and FD1–FD13 ([../sessions/canvas-front-door.md](../sessions/canvas-front-door.md)); `Sub0Platform#1` owns cross-repo platform moves (and unmerged branch `docs/platform-agent-summary`); `Sub0LlmEngine` CI failing on every leg at "C++ fixtures match the reference" (since 2026-11-24) + Qwen3.8-27B CUDA fault brief; `Sub0Pub` CI failing on `main` (instruction budgets + collapse-evidence); `Sub0Llm` FetchContent→CPM & issues #100/#101.
