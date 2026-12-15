# Resume Here

Current state and immediate priorities. **Done work is in `git log`.** Direction: [project.md](project.md) · Rules & open decisions: [status.md](status.md) · Open work: [backlog.md](backlog.md).

## Next Priorities

0. **Loop core (increment A of the [iterative workflow](../architecture/iterative-workflow.md)):** the eight decisions are taken,
   provisional ([decision 17](decisions.md#active-adrs)); build the nine steps of [loop-core.md](../architecture/loop-core.md) in order,
   steps 1 (`process-2`, loop facts, moves), 2 (nodes, contracts, budgets, termination, role records, plan-4), 3 (the test-intent rule in the judge and the gate; kits stay on `share-70`) and 4 (work kinds instead of personas; `WorkItem::persona` gone, routes and ladder roles keyed by role) are built; step 5 (roles as jobs: reviewer, arbitrator, contract revision, scripts) next.
1. **Kits:** the [kit core](../architecture/kit-core.md) is the only path (built and proven on Linux). Next: the [Windows verification](../sessions/windows-verification.md), then planning with kits ([backlog](backlog.md#kits-owner-2026-12-14)).
2. **Canvas backbone remainder:** [../sessions/canvas-backbone-adoption.md](../sessions/canvas-backbone-adoption.md) (job journal onto Sub0Fabric log, GW22/real-model S0–S4 & T0 runs remain; Front Door F1–F5 / SQ0–SQ7, unified run store, B3–B5, and S3/S4 fault routing landed).
3. **Many writers on one file:** [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md) (`K0`–`K4`, `R1`, `L2-rest`, `M1` `three-leaves-one-page` fixture landed; real-model T0 regression cases, D3–D6, and rating kit remain; 6 owner choices in [status.md](status.md#4-open-owner-decisions)).
4. **Design first:** [../sessions/design-first.md](../sessions/design-first.md). Opt-in built-in `designed` process (`llm-designer` → `llm-planner --design`) landed; S1, A1-rest, P1, D3–D6, and rating kit remain.
5. **Folding & MCP tool validation:** strict framing, nested claims, Antigravity `sub0canvas_canvas` MCP (`Sub0Canvas v0.6.3`: `SUB0CANVAS_WORKSPACE`, `compact=text`, `*#TARGET` cross-file open, doc-claim filter, `F18` hint; building on `0.6.2` `isolated=true` + `returnFold=false` & `0.6.1` `canvas_batch`/`script`), modular cross-engine `canvas_prompts.py`, Open VSX alpha scaffold, codified CTest gates (`test_shootout_store`, `test_claude_ledger_shootout`), and the restructured **`0.6.3` `order-ledger` shootout** ([../proving/shootout/overview/0.6.3.md](../proving/shootout/overview/0.6.3.md), `arms.csv`) are complete: Claude Code Haiku 5.5 (`targeted-text` `5/5` wins: `-14.0%` input, `-63.3%` uncached, `-39.9%` cost, `0` fails; `neutral` `5/6` valid: `+49.0%` input), Codex CLI Terra Low (`targeted`/`targeted-text`: `-10.1%` input; `neutral`: `+82.2%–106.2%`), and Antigravity `gemini-3.5-flash-lite` (`prefold-v7-modular`: `63,194` tok / `-67.7%` vs unpaired Control), plus the scalable `helper-composition` (`S3`) fixture generator. Remaining: run `helper-composition` (`S3`) pairs; reload IDE MCP UI to `v0.6.3` for live autonomous runs; move compact fold-line/`path:line` parsing onto structured rows; benchmark `canvas_batch`/`script`, **VS Code VSIX**, and **`sub0squad` native harness** on local models (port 8092); prototype `canvas_patch`, `append_continue`, and OSS dogfooding ([../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md), [../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)).

*(Verified 2026-12-13 at `v0.1.0` against `Sub0Canvas v0.6.3`: full `ctest` 64/64 passing + live portal controls e2e; zero unaccounted calls in `coverageOf` across agent/planner/fork/single-file runs.)*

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
