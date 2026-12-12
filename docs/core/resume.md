# Resume Here

Current state and immediate priorities. **Done work is in `git log`.** Direction: [project.md](project.md) · Rules & open decisions: [status.md](status.md) · Open work: [backlog.md](backlog.md).

## Next Priorities

Ordered pointers; each brief owns its detail, and [backlog.md](backlog.md) owns the full queue.

1. **Canvas backbone (next milestone):** [../sessions/canvas-backbone-adoption.md](../sessions/canvas-backbone-adoption.md) and its viewer half [../sessions/canvas-front-door.md](../sessions/canvas-front-door.md) (viewer not yet started).
2. **Many writers on one file:** [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md) (backbone first for the gated items; 6 owner choices in [status.md](status.md#4-open-owner-decisions)).
3. **Design first:** [../sessions/design-first.md](../sessions/design-first.md) — libraries/flags exist, but **no built-in process enables them yet**.
4. **Folding & MCP tool validation:** remaining work only — structured rows for compact fold-line/`path:line` parsing, the `F18` omitted-`workspaceRoot` hint, live `canvas_batch`/`script` A/B, VS Code VSIX and native-harness local-model follow-ups, `canvas_patch`/`append_continue`, and `S3`/`S4` dogfooding ([../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md), [../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)). Completed rounds and evidence: [../proving/mcp-shootout.md](../proving/mcp-shootout.md) and `git log`.
5. **Traceability before F1:** [../sessions/traceability-f1.md](../sessions/traceability-f1.md).

*(Verified 2026-12-11 against Sub0Canvas `a5e61d8` and Sub0Platform `3b35f7e`: smoke tier 19/19; `test_blocks`, `test_canvas_agent`, `test_heal`, `test_nearpass`, `test_thrash` pass. C++ sections are asked by full path (`calc::Parser::term`); tests count them with `askedCount()`, which accepts any trailing qualification. The rest of the full tier was not re-run.)*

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
