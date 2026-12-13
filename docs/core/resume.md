# Resume Here

Current state and immediate priorities. **Done work is in `git log`.** Direction: [project.md](project.md) · Rules & open decisions: [status.md](status.md) · Open work: [backlog.md](backlog.md).

## Next Priorities

1. **Canvas front door follow-ons & backbone remainder:** [../sessions/canvas-front-door.md](../sessions/canvas-front-door.md) (**F2–F5** remain; F1 shipped replacing native portal) and [../sessions/canvas-backbone-adoption.md](../sessions/canvas-backbone-adoption.md) (job journal onto Sub0Fabric log, GW22/real-model S0–S4 & T0 runs remain; unified run store, B3–B5, S3/S4 fault routing landed).
2. **Many writers on one file:** [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md) (K0–K2 landed; R1, K3–K4 multi-file acceptance, L2-rest, M1, D3–D6, and rating kit remain; 6 owner choices in [status.md](status.md#4-open-owner-decisions)).
3. **Design first:** [../sessions/design-first.md](../sessions/design-first.md). Libraries/flags exist (`design.md` projection, `mock-designer`, `llm-designer`, nested claims, one-page skeleton, shared-page calls, test-name ratchet), but **no built-in process enables them yet**.
4. **Folding & MCP tool validation:** strict framing, nested claims, Antigravity `sub0canvas_canvas` MCP (`Sub0Canvas a65ed8c`: `SUB0CANVAS_WORKSPACE`, `compact=text`, `*#TARGET` cross-file open, doc-claim filter, `F18` hint; building on `0.6.2` `isolated=true` + `returnFold=false` & `0.6.1` `canvas_batch`/`script`), modular cross-engine `canvas_prompts.py`, Open VSX alpha scaffold, codified CTest gates (`17/17` replay), and `3 × gemini-3.5-flash-lite` S1/S2/`M1`–`M7` (`M7-Prefold`: `63,194` tok / `-67.7%`) plus Codex PR #24 (`targeted`: `-10.1%`) shootouts are complete ([../proving/mcp-shootout.md](../proving/mcp-shootout.md)). Remaining: reload IDE MCP UI to `a65ed8c` for live autonomous `M7`; move compact fold-line/`path:line` parsing onto structured rows; benchmark `canvas_batch`/`script`, **VS Code VSIX**, and **`sub0squad` native harness** on local models (port 8092); prototype `canvas_patch`, `append_continue`, and `S3`/`S4` OSS dogfooding ([../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md), [../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)).

*(Verified 2026-12-13 after Phase 5 backbone completion: full `ctest` 64/64 passing + Tier 0 Python unit tests 28/28 passing; zero unaccounted calls in `coverageOf` across agent/planner/fork/single-file runs.)*

## Standing Test Request

Verbatim request: [../requests/browser-os.txt](../requests/browser-os.txt). Run records stay outside git.

- **2026-12-02 (small local model, 2 slots):** 14/14 items accepted and page opens from disk, but windows stack/cannot drag, reopened windows are empty, game 2 is a straight road, and the page carries its own `boot` while the tested module never builds the taskbar. **Takeaway:** gates do not exercise close/reopen or tie the delivered page to the tested module.
- **2026-12-03 (4 slots, same context, canvas store + built-page check on):** failed—13 accepted, 3 failed, 8 not started (no page built). The 3 failures were test items rejected by the fixed-share tester gate ([../sessions/tester-gate.md](../sessions/tester-gate.md)).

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
