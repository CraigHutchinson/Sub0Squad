# Resume Here

Current state and immediate priorities. **Done work is in `git log`.** Direction: [project.md](project.md) · Rules & open decisions: [status.md](status.md) · Open work: [backlog.md](backlog.md).

## Latest handover (2026-12-30)

- Proving state and what each rung has shown: [proving ladder](backlog.md#proving-ladder-goal-state). Haiku-class calculator runs with
  `--harness-diagnostics` come first; every run is reviewed.
- The 2026-12-28 hosted Qwen Lylat run failed in planning (`planner failed twice`). Its evidence is in the
  [requirements layer](../sessions/requirements-layer-2026-12-24.md#12-lylat-qwen-evidence-2026-12-28); the diagnostic path it asked for is the
  [harness-reviewer brief](../sessions/harness-resilience-2026-12-24.md#independent-harness-reviewer-owner-2026-12-28-provisional). Emberwake has since replaced the Lylat Wars brief.
- The 2026-12-31 Emberwake run on Qwen Token Plan failed in planning the same way (9 plan-review rounds, findings stuck at 35–50, blocking down to 2). Traces, options and
  reproduction: [emberwake-qwen-plan-convergence-2026-12-31](../sessions/emberwake-qwen-plan-convergence-2026-12-31.md). The max-lever run waits on a plan that passes.
- The current plan is the [harness plan](../architecture/harness-plan.md): findings stages 0 to 5 and context stages 3b to 5 are built; next are the referee's trial, the faults to mend before the next large run, and the experiments (backlog row 15).

## Next Priorities

Ordered pointers; each brief owns its detail, and [backlog.md](backlog.md) owns the full queue.

1. **Loop core (increment A of the [iterative workflow](../architecture/iterative-workflow.md)): built, steps 1 to 9.** `process-2` and the node loop
   are the only engine; the old engine, personas and tester rules are deleted ([loop-core.md](../architecture/loop-core.md), [decision 17](decisions.md#active-adrs)).
   Next: the Windows run ([windows-verification.md](../sessions/windows-verification.md)), then increments B and C ([backlog](backlog.md)).
2. **Kits:** the [kit core](../architecture/kit-core.md) is the only path (built and proven on Linux). Next: the [Windows verification](../sessions/windows-verification.md), then planning with kits ([backlog](backlog.md#kits-owner-2026-12-14)).
3. **Canvas backbone:** landed; the front door on a large run and the model runs remain ([backlog](backlog.md), row 13 and the proofs that need a model).
4. **Many writers on one file:** [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md) (`K0`–`K4`, `R1`, `L2-rest`, `M1` `three-leaves-one-page` fixture landed; real-model T0 regression cases, D3–D6, and rating kit remain; 6 owner choices in [status.md](status.md#4-open-owner-decisions)).
5. **Design first:** [../sessions/design-first.md](../sessions/design-first.md). Opt-in built-in `designed` process (`llm-designer` → `llm-planner --design`) landed; S1, A1-rest, P1, D3–D6, and rating kit remain.
6. **Folding & MCP tool validation:** remaining work only: run `helper-composition` (`S3`) pairs, structured rows for compact fold-line/`path:line` parsing, live `canvas_batch`/`script` A/B, VS Code VSIX and native-harness local-model follow-ups (port 8092), `canvas_patch`/`append_continue`, and `S3`/`S4` dogfooding ([../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md), [../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)). Completed rounds and evidence: [../proving/shootout/README.md](../proving/shootout/README.md) and `git log`.

**Current 3D production workstream:** [adaptive repair and hero-first roadmap](../sessions/3d-production/production-roadmap.md). The [development evidence model](../architecture/development-evidence.md) and [session handoff](../sessions/README.md#evidence-led-session-handoff) define the shared review and accounting method for future work.

## Standing Test Request

Verbatim request: [../requests/browser-os.txt](../requests/browser-os.txt). Run records stay outside git.

The browser-OS runs are parked (owner, 2026-12-14): backlog changes came first, so their results are a foundation, not a baseline. Do not rerun
until the owner asks. The open lesson: gates did not exercise close and reopen, or tie the delivered page to the tested module.

## Proving Ladder

Run a rung only after the rung below passes ([../dev/dev-setup.md](../dev/dev-setup.md), [../sessions/tier-work-resume.md](../sessions/tier-work-resume.md)):

| Rung | Scope | Status |
|---|---|---|
| Hello world | `sub0squad do "Write a hello world app in C++"` (`planned`) | Not yet run on local model |
| T0 | Single worker, single seeded edit on reference calculator (`run_t0.sh`, `gate_t0.py`) | Failing in whole-engine cases |
| T1 | Single worker builds calculator against owner's tests | Gated on T0 |
| T2 | Same plan with forked sections | Gated on T1 |
| Clean slate | Scientific calculator from bare request | Builds/passes; design gaps in [backlog.md](backlog.md) |

## Engines & Providers

See [../dev/model-providers.md](../dev/model-providers.md) for the unified provider matrix, launch recipes and budgets. Summary: local server on `:8092` is shared (query `/props`, never stop/restart); owner-approved hosted Qwen runs implicitly prioritise the Token Plan bridge (`:8096`, `slots=2`, `qwen_token_plan_adapter.py`) before PAYG (`:8095`, fallback only).
