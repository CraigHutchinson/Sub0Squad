# Resume Here

Current state and immediate priorities. **Done work is in `git log`.** Direction: [project.md](project.md) · Rules & open decisions: [status.md](status.md) · Open work: [backlog.md](backlog.md).

## Latest proving handover (2026-12-28)

- Squad `e00a1b4e`, Canvas `73873bbc`: the Gemini Hydrogen requested and ambitious Lylat runs passed. The high-polish Hydrogen run paused in validation when approaching its quota, and Neon paused in planning ([proving ladder](backlog.md#proving-ladder-goal-state)). The latest Squad repair protects controlled-subject telemetry from newly spawned scene objects.
- The owner-approved hosted Qwen run `out/proving/e2e/lylat-qwen-max-polish-1`, workflow `w-000001`, finished failed at 00:56 UTC on 2026-12-28 (`planner failed twice`, no accepted plan or items). Flags `--process full-polish --scope ambitious --polish max --harness-diagnostics`; shared bridge port 8095, epoch 6, $5 cap and 3,000 calls. `j-000003` and `j-000004` each held a candidate after five review rounds. The retained 30-item candidate is the second planner's initial proposal, earlier than its last reviewed one. The local `independent-plan-review.md` beside the sandbox records a full card review and concrete harness gaps. Isolate further proofs at the plan stage or by recorded call before a fresh sweep.
- The [requirements-layer evidence](../sessions/requirements-layer-2026-12-24.md#12-lylat-qwen-evidence-2026-12-28) records a malformed override, stale interface facts and misrouted findings. The [harness-reviewer brief](../sessions/harness-resilience-2026-12-24.md#independent-harness-reviewer-owner-2026-12-28-provisional) owns the Terra/Sol diagnostic path. Both are generic harness work.

## Next Priorities

Ordered pointers; each brief owns its detail, and [backlog.md](backlog.md) owns the full queue.

0. **Extensible 3D harness, Sub0Canvas validator & `lylat-wars-3d` proving (2026-12-19, `main` @ `fc12aadb`):**
   - Landed: offline `web/3d@1` kit (vendored ThreeJS r170 + `GLTFLoader`), Designer-driven kit selection (`Kit:` in `design-brief.md`), dead-module reachability gate (`--drive-strict 1`), isolated per-journey reloads & `clickAt`/`move`/`drag` actions, Multimodal Visual Reviewer, clickable Portal Work Graph + Node/Artifact Inspector Drawer (light/dark CSS tokens + mobile `<= 640px`), `browser.mjs` stack-frame error pinning + Playwright aliases, Sub0Canvas folded/zoomed (`=== READ:`) + canonical `=== EDIT ===` validator (5.5×–7.6× cheaper, ~80% KV cache hit), single-source Canvas syntax partials (`registry/prompts/worker/canvas/*.md`), and Canvas `code` layer publishing.
   - Baseline: `out/lylat-wars-3d/run-1` (`w-000001`, request `docs/requests/lylat-wars-3d.txt`, since replaced by [../requests/emberwake-3d.txt](../requests/emberwake-3d.txt)) — 44/44 build items accepted, 0 dead modules, 605/610 tests passing, `drive: errors: 0` (playable preview `standalone.html` verified with honest gap log).
   - Shift-left proof: `out/lylat-wars-3d/run-2` (`w-000001`, portal port 8784), code from `a0b60080`. Design and plan complete: 234 nodes, 61 of 117 test nodes depend on upstream implementations. The bridge exhausted request threads; the bounded-worker repair (`adc8d643`) recovered on 8095 and the run was retried in place. At 01:19 on 2026-12-20 the workflow finished failed (88 accepted including 39 implementation nodes, 39 failed, 107 pending). Of 15 accepted dependency-bearing test nodes, 10 corresponding implementations were accepted, including camera effects and projectile manager with a test set aside. Three accepted implementations in total have `gaps.json` records (camera effects, combat, projectile manager). `test-app-flightcontroller-physics` imports the accepted state machine (`sha256` matches the workspace), and its developer passed all 27 tests on attempt 4; `test-app-flightcontroller-barrelroll` has the same upstream file but does not import it. Entry-node live Chrome evidence and final integration were not reached. Preserve accepted work for targeted recovery. The portal was unresponsive under the 796 MB orchestration projection; [responsive workflow workspace](../architecture/portal-work-overview.md#responsive-workflow-workspace-provisional-design-2026-12-19) and [in-place design polish/ownership audit](../sessions/plan-quality-hardening.md#responsibility-ownership-and-in-place-polish-provisional-2026-12-20) are the next improvements.
   - Recovery (2026-12-20, 11:26): the initial retry preserved 88 accepted nodes but reused pre-fix gate observations. Harness commits `2a886027` and `08ff7913` now resolve browser-origin imports in Node, recover archived drafts, invalidate observations across builds, and hold/cancel queued jobs correctly on pause/retry. The original workflow resumed with 89/234 accepted (formation tester newly accepted after previously failing to load), zero terminal node failures and four active jobs. The formation developer is queued. Qwen bridge remains healthy, and the portal is live. Integration and final drive remain unproven.
   - Continued recovery (2026-12-20, 16:25): the second wave ended with 168/234 accepted and 16 failures. Compact status and an owner-approved outbound provider now feed the private Android Site (`d8b27b5a`), including real active job progress and token counts. Hosted worker concerns and browser reachability were repaired generally (`193bdd21`), including the previously failing scripted calculator browser fixture. All eight targeted CTest checks and 30 adapter tests passed. Retried the 16 failed roots and their downstream closure (66 affected nodes, zero accepted invalidated); 169/234 accepted, four jobs active, no terminal node failures at 16:25. The original approved 900-call ceiling remains. Final integration is still unproven; native sample latency under heavy Canvas inbox replay needs further work.
1. **Loop core (increment A of the [iterative workflow](../architecture/iterative-workflow.md)): built, steps 1 to 9.** `process-2` and the node loop
   are the only engine; the old engine, personas and tester rules are deleted ([loop-core.md](../architecture/loop-core.md), [decision 17](decisions.md#active-adrs)).
   Next: the Windows run ([windows-verification.md](../sessions/windows-verification.md)), then increments B and C ([backlog](backlog.md)).
1. **Kits:** the [kit core](../architecture/kit-core.md) is the only path (built and proven on Linux). Next: the [Windows verification](../sessions/windows-verification.md), then planning with kits ([backlog](backlog.md#kits-owner-2026-12-14)).
2. **Canvas backbone:** landed; the front door on a large run and the model runs remain ([backlog](backlog.md), row 13 and the proofs that need a model).
3. **Many writers on one file:** [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md) (`K0`–`K4`, `R1`, `L2-rest`, `M1` `three-leaves-one-page` fixture landed; real-model T0 regression cases, D3–D6, and rating kit remain; 6 owner choices in [status.md](status.md#4-open-owner-decisions)).
4. **Design first:** [../sessions/design-first.md](../sessions/design-first.md). Opt-in built-in `designed` process (`llm-designer` → `llm-planner --design`) landed; S1, A1-rest, P1, D3–D6, and rating kit remain.
5. **Folding & MCP tool validation:** remaining work only: run `helper-composition` (`S3`) pairs, structured rows for compact fold-line/`path:line` parsing, live `canvas_batch`/`script` A/B, VS Code VSIX and native-harness local-model follow-ups (port 8092), `canvas_patch`/`append_continue`, and `S3`/`S4` dogfooding ([../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md), [../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)). Completed rounds and evidence: [../proving/shootout/README.md](../proving/shootout/README.md) and `git log`.

*(Verified 2026-12-13 at `v0.1.0` against `Sub0Canvas v0.6.3`: full `ctest` 64/64 passing + live portal controls e2e; zero unaccounted calls in `coverageOf` across agent/planner/fork/single-file runs.)*

**Current 3D production workstream:** [adaptive repair and hero-first roadmap](../sessions/3d-production/production-roadmap.md). The [development evidence model](../architecture/development-evidence.md) and [session handoff](../sessions/README.md#evidence-led-session-handoff) define the shared review and accounting method for future work.

## Standing Test Request

Verbatim request: [../requests/browser-os.txt](../requests/browser-os.txt). Run records stay outside git.

- **2026-12-02 (small local model, 2 slots):** 14/14 items accepted and page opens from disk, but windows stack/cannot drag, reopened windows are empty, game 2 is a straight road, and the page carries its own `boot` while the tested module never builds the taskbar. **Takeaway:** gates do not exercise close/reopen or tie the delivered page to the tested module.
- **2026-12-03 (4 slots, same context, canvas store + built-page check on):** failed—13 accepted, 3 failed, 8 not started (no page built). The 3 failures were test items rejected by the fixed-share tester gate (rule since decided by replay: [tester rule record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15)).
- **2026-12-14 (hosted Qwen4 35B, owner-requested; Sub0Canvas `ba426cc`):** the planner wrote 22 items in 2 calls (23,857 tokens in, 12,555 out, about $0.006), declared four blocking harness gaps (3D, moving wallpapers, layout and CSS, rendering and play feel) and is held on the owner's inbox answer; no item has run. Earlier attempts that day: the planner refused in prose, planned a thinner 10 items, then the run failed at the hosted launch lock.
- **2026-12-14, real browser (run 8, `out/runs/browser-os-qwen-8`):** 14 items; 5 accepted (window manager built and passing; game and utility tests), 6 failed, 3 never started; 59 calls, 127k tokens in, 261k out, about $0.10. Testers used the real browser. Three items failed for writing one `test()` where three are needed and the blank-canvas check was misread; both instructions are fixed and not yet rerun. Run 7 before it accepted nothing: the hosted adapter's outcome was refused.
- **2026-12-14, browser-OS runs parked (owner):** backlog changes come first and will make today's results stale; they stand as a foundation, not a baseline. Run 9 (the fixed test instructions) was stopped part way: 3 items accepted and 12 running after 10 calls (about $0.01), so those fixes are still unmeasured. Do not rerun until the owner asks.

## Proving Ladder

Run a rung only after the rung below passes ([../dev/dev-setup.md](../dev/dev-setup.md), [../sessions/tier-work-resume.md](../sessions/tier-work-resume.md)):

| Rung | Scope | Status |
|---|---|---|
| Hello world | `sub0squad do "Write a hello world app in C++"` (`planned`) | Not yet run on local model |
| T0 | Single worker, single seeded edit on reference calculator (`run_t0.sh`, `gate_t0.py`) | Failing in whole-engine cases |
| T1 | Single worker builds calculator against owner's tests | Gated on T0 |
| T2 | Same plan with forked sections | Gated on T1 |
| Clean slate | Scientific calculator from bare request | Builds/passes; design gaps in [backlog.md](backlog.md) |

## Engine

Shared local OpenAI-compatible server on port 8092: **Basalt 0.6.2 + Inkling 2 Mini** (slots chosen per run: 6, 4, 2, or 1). Before any real run, verify `/props` slot count and per-slot context fit Squad's configured context limit, and compare 4-slot vs 6-slot speed.
