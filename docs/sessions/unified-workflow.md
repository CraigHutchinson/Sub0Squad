# Unified Workflow: Design and Phase Order

Status: active master design (consolidates `generic-harness.md`, `living-delivery.md`, `plan-decomposition.md`, and `engine-capacity-discovery.md` — all archived at `9902b38` in [../archive.md](../archive.md)). Open owner decisions (#11) live in [../core/status.md](../core/status.md#4-open-owner-decisions).

## 1. Core Architecture

- **One cycle for every discipline:** outline → fold → decide/divide → compose → check → reconcile. Only the artefact, fold, sibling agreements, and checks differ across planning, architecture, test planning, development, and QA.
- **Canvas as the one working surface:** workers edit canvas blocks (not raw files); deliverable layout (single HTML page, source tree) is a deterministic harness projection with a source map. Any role may `READ` any canvas block; write scope stays its own part.
- **Plan as canvas documents:** prose + typed fact lines on the canvas rather than monolithic JSON, edited section-by-section via `SYMBOL` and projected to `Plan`.
- **Two-way flow:** any role may raise `CONCERN` / requests upward; requests route to the owner and must be answered (`INCLUDE` / `DECLINE` / escalate); unanswered requests stay visible.
- **Kept work, faults & arbitrator:**
  - Fault classes: **I** infrastructure (retry with backoff, then pause — GW13, never spends attempts), **H** harness defect (loud failure, fixed in harness), **M** model error in own part, **C** contract/agreement mismatch.
  - Self-healing by default: model arbitrator waives unmeetable agent-plan faults into recorded **deficiencies** (`deficiency-1`, never shown as clean pass); recurring unhealable faults escalate.
  - Salvage: partial accepted work is kept across attempts, divisions, reshapes, and resumes.
- **Honest derived limits:** no hard numeric bounds on plan detail or item counts; budgets derive from engine context + reply room (reasoning included); token size is a lever asking for *more division*, never shorter text. Planner reports real parallelism ceiling with reason.
- **Engine profiles & telemetry:** named profiles with `offMachine` flag (refused without `--allow-off-machine`); neutral telemetry snapshot + client floor + llama.cpp/Basalt adapters; async canonical `/slots` capacity discovery reconciled with planner & daemon admission.
- **Every activity canvas-visible:** `control` (turns, decisions, verdicts), `test` (check runs), and `bench` (tokens, timings, cost) layers in the run store; `sub0squad run coverage` verifies every model call, journal record, and job is reachable from an `orchestration` part node. Scoped temporary items sweep cleanly after promoting durable records.

## 2. Sub0Canvas Gaps (CG1–CG11)

Implemented in `Sub0Canvas` first, consumed locally via `CPM_Sub0Canvas_SOURCE`:
- **CG1:** path-selected `foldedViewFor`/`sectionViewFor`/`answerReadFor` (Markdown headings fold/open by name).
- **CG2:** `markdown@2` nested headings with `block.carry@1`.
- **CG3:** `SYMBOL` addressing for headings (replace/create by id, refuse ambiguous).
- **CG4:** HTML outline provider (elements with `id`, `<script>`/`<style>` child blocks).
- **CG5:** deterministic block projector with line map back to `(path, blockId, rev)`.
- **CG6:** name anchors resolving when target block appears.
- **CG7:** scoped temporary items/docs with lifetime sweep + promotion to durable layer.
- **CG8–CG10:** viewer live-follow, generic layer rendering, deep links (CG8/CG9 superseded by [canvas-front-door.md](canvas-front-door.md); CG10 is FD13).
- **CG11:** content-addressed text store with retention policy (keep vs reduce to id + length + tail).

**Status against Sub0Canvas `a5e61d8` (2026-12-11, read from its docs and headers; Canvas does not use the CG labels, so check `Sub0Canvas docs/INTEGRATION.md` and `Sub0Canvas docs/BACKLOG.md` before relying on a row):**

| Gap | Status in Sub0Canvas |
|---|---|
| CG1 | Present: `foldedViewFor`/`sectionViewFor`/`answerReadFor` in `outline.hpp`. Squad does not use them yet (GW11). |
| CG2 | Present: `treesitter-markdown@2` and `block.carry@1`. |
| CG3 | Not verified. |
| CG4 | HTML is outlined by `treesitter-html@1`; element-`id` and script/style child-block behaviour not verified. |
| CG5 | Not found in Canvas docs: treat as open. |
| CG6 | Present: `Anchor.name` resolves when the block appears (BACKBONE B4, `anchor.hpp`/`resolver.hpp`). |
| CG7 | Open: designed in Canvas `docs/sessions/capture-and-lifetime.md`. |
| CG8–CG10 | Tracked as FD items in Canvas `docs/sessions/canvas-front-door.md` ("Left" table is current; Squad's pages and the new-project panel are listed there as "parked" on Squad's adoption). |
| CG11 | Open: Canvas capture-and-lifetime CL2 (content-addressed body store). |

## 3. Consolidated Phase Order (U0–U8 + B2–B5)

Each phase lands independently with tests seen failing first, new behaviour off by default (except self-healing/arbitration), quick tier passing, and superseded code deleted:

| Phase | Scope | Depends on |
|---|---|---|
| **U0** | Derived budgets, `--max-tokens` to planner, prompt-consistency check, planner `READ`, planner ledger tokens, salvage/consolidate tools, regression fixtures, CG1 | — |
| **U1** | `preflight`, `down`/`wait`/compact status, runner scripts, named profiles + `offMachine`, neutral telemetry + `/slots` capacity discovery, topic test | — (parallel w/ U0) |
| **U2** | Fault classes (I pauses, H detection), deficiencies, scripted arbitrator, partial gates, salvage across divisions | U0 |
| **B2–B3** | Backbone evidence + per-attempt/run `Store` ([canvas-backbone-adoption.md](canvas-backbone-adoption.md)) | U0 |
| **U3** | Plan documents on canvas + projector, `SYMBOL` heading edits, single-file deliverable projection + source map, CG2–CG5 | U0, B3, CG1–CG5 |
| **U4** | Unified cycle for planning/test/dev/QA, delegation grain & ceiling (`delegation-1`), sibling proposals, consolidation report | U2, U3 |
| **B4** | `orchestration` layer from daemon + scheduler subscription | B3 |
| **U5** | `deficiencies`/`proposals`/`plan`/`review` layers, temporary scopes, owners' inboxes, Sub0Canvas viewer front door, CG6–CG10 | B4, U2, U4 |
| **B5** | `control`/`test`/`bench` layers, `run coverage` gate on all fixture rungs, holistic deletion of side files (`prompt.txt`, `reply-N.txt`, `conversation*.md`, `live.txt`, etc.), CG11 | B4, U5 |
| **U6** | Micro-delegation at `statement`/`expression` grain ([slot-model.md](slot-model.md)), rungs L0–L3 with faults F1–F9 | U4 |
| **U7** | Reconcile plan from code, stale marking, reshape triggers, `PROPOSE: common`, mechanical duplicate detection | U4, U5 |
| **U8** | Paired A/B arms A–G on local engine + T0 ceiling exercise; delete losing arms | each arm's phase |

## 4. Fixture Ladder & A/B Arms

- **Scripted ladder (zero model calls, real daemon):** `L0` hello world `auto` (`whole, 1`, 3 calls), `L1` hello world `function`, `L2` `statement` slots, `L3` `expression` slots, `L4` web calculator `auto`, `L5` browser OS `auto` single-file projection.
- **Injected faults (F1–F9):** F1 harness-wrong decl (H), F2 syntax error in own part (M), F3 conflicting sibling types (C), F4 concurrent same-line edit (rebased/refused), F5 engine 502 (I pause), F6 unanswered part (soft), F7 unmeetable soft check (H), F8 cut-off reply, F9 read of invisible container.
- **A/B arms (U8, same seeds, 95% Wilson, 5 seeds look / 20 seeds decision):** A monolith vs B parallel vs C reasoned architectural blocks vs D parallel blocks; E canvas docs vs JSON; F U2 faults on vs off; G grain L0–L3.

## 5. Open Groundwork Items

*(Completed GW1a–GW4, GW7a/c/e, GW8-core, GW10, GW17a–c, GW19–GW21, GW23, GW27 are in `git log`.)*

| ID | Open work |
|---|---|
| **GW5** | Remaining regression fixtures: pack-class through seam, tester read of invisible module |
| **GW6a / GW6b** | `sub0squad run salvage <dir>` and `sub0squad plan consolidate` |
| **GW7b** | Add turns/calls/calls-left to compact `project status` *(GW7d `sub0squad preflight` is built)* |
| **GW9** | Neutral telemetry snapshot, client floor, llama.cpp/Basalt adapter; async/canonical `/slots` probe |
| **GW11** | Sub0Canvas CG1 and CG3 |
| **GW12** | L2/L3 fixture data + faulted daemon runs |
| **GW13** | Infra retry-with-backoff then `paused` state (behind switch; owner decided retry→pause) |
| **GW14 / GW24** | **Parked** until GW21/backbone lands: single-file projection spike (GW14), page outline-then-delegate tier test (GW24) |
| **GW15** | Viewer migration groundwork (superseded/driven by [canvas-front-door.md](canvas-front-door.md) F1) |
| **GW16** | Run `run coverage` baseline on next real run |
| **GW18** | Enable `READ` inside forked sections |
| **GW22** | Planner push-back (`CONCERN` → owner inbox → answer on next turn), behind off-switch |
| **GW25 / GW26** | Contradicting accepted suites check; remaining status gaps (items 4, 5, browser-gate `notChecked`, cancel state in stage view, unverified work ratio) |
| **GW28** | Layered iterative planning (prose design → milestone plan → cycle plans with explicit per-milestone integration checks) |
| **GW29** | Pre-accept tester check against known-good stand-in |

## 6. Blockers Before Starting

- No blocking arbitrator escalation to owner before decision #11b; no deleting JSON plan before Arm E A/B; no U8 A/B before decision #11c; no per-role larger local model before decision #11a; no U3 `plan` layer before B3; no U5 viewer switch before front-door F1.
