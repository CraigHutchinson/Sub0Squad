# Canvas Integration and Executors

How Sub0Squad workers read, edit, and fork code over **[Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas)**. Core canvas primitives (`canvas`, `outline`, `edits`, `doc_layers`) live in `Sub0Canvas` with forwarding headers here; worker loops (`src/canvas_agent.cpp`, `src/fork.cpp`) stay in Squad.

## Sub0Canvas Reference

| Sub0Canvas doc | Covers |
|---|---|
| Sub0Canvas `docs/CANVAS.md` | Transactions, outline, edits |
| Sub0Canvas `docs/FOLDING.md` | Folding, claims, reply framing |
| Sub0Canvas `docs/BACKBONE.md` | Event store, layers, claims, subscriptions |
| Sub0Canvas `docs/LAYERED_DOCUMENT.md` | Issues layer design |
| Sub0Canvas `docs/INTEGRATION.md` | Breaking changes reaching Squad from `main` |

## Three Executors (`--executor session|canvas|fork`)

1. **`session` (`llm_agent.cpp`):** conversation baseline; carries turn history.
2. **`canvas` (`canvas_agent.cpp`):** rebuilds prompt each turn from live canvas state (never carries prior files/replies).
   - **Atomic transactions:** edits (`SYMBOL`, `LINES`, `AFTER`, `FILE` with `UNTIL token` framing) apply on a scratch copy, pass the kit precheck (first 3 refusals free), then commit to the attempt's log (`store/segments/canvas-<item>-a<n>.ndjson`, `canvas.edit@1`) + `canvas.json`; a job stopped after a commit goes on from it. Auto-reverts on test regression.
   - **Streaming guards:** `detectRunaway` early abort + `trimOverlap` continuation.
3. **`fork` (`fork.cpp`):** developer items only (testers use `canvas` under `--executor fork`; governed by the kit's `divideBySections`).
   - **Skeleton → parallel sections:** primer declares `@@ <signature>` → `expandSkeleton` emits stubs → sections run concurrently (`kAnySlot` via `planParallel`, `--sequential-reason`, `--mem-floor-mib`, slot pinning via `SUB0SQUAD_LEASE_INDEX`).
   - **Precheck & assembly:** partial compile (`-c -o /dev/null`, unused warnings suppressed) per section; `applySectionSignature` enforces skeleton signature; routed assembly maps missing stubs/compile errors to owning section, deletes uncalled helpers, flags outside-function errors as `compile-outside-sections`.
   - **Budgets & resume:** `--attempt-wall` (900 s), `--section-wall` (150 s), canvas resume (`resumedFrom`), recorded in `fork.json`.

## Folded Views & `READ` Requests

- `foldRegions(..., all=true)` builds symbol-addressed views (`foldedView`, `sectionView`).
- Workers request context via `=== READ: path LINES a-b ===` or `SYMBOL name` (max 160 lines; path-only returns outline; 2 free reads). Any project file is readable read-only in `canvas`/`session` (not yet in `fork`).

## Layered Document & Issues Layer

Squad projects gate failures onto Sub0Canvas's issues layer (`src/canvas_agent.cpp`: `layeredVerdict`, `=== READ: ISSUE n ===`; `src/kit_gate.cpp` writes full `failures.txt` beside clipped `gate.txt`).

- **Format (Sub0Canvas v0.5.0+, schema `layered-doc-1`):** `layers/turn-N.json` stores delta block events + deduplicated `texts` table (read turn files in order; incompatible with pre-2026-12-01 v0.3.0 runs).
- **Env switches (MUST pass through `src/shim.cpp` for A/B):**
  - `SUB0SQUAD_ISSUE_LAYER`: `0` off, `1` always on, `2` adaptive default (activates on clipped verdict or > `kAdaptiveIssues` = 6 issues; never force always-on + inline detail on short verdicts).
  - `SUB0SQUAD_ISSUE_INLINE`: inline detail count (default `3`, 3000-char cap; `0` = summary only).
- `agent.json` records `issueLayer`, `issueReads`, `issueMode`, `issueInline`, `layerShown`, `layerPassed`.

## Known Limits & Next Steps

- Default executor stays `session` until real-model A/B (E7).
- `fork` limits: C++ default arguments in generated prototypes, templates above `@@`, forked sections cannot `READ`, `llm-fork --agent-exit 1` untested through daemon; cross-file outlines and `=== SEARCH: text ===` unbuilt.
- `idleShare` from `/slots` and multi-slot daemon lease accounting remain open.
- Open design questions: section identity across renames/moves; human view as true shared editor vs read+annotate; whether 35B uses `ASK` unprompted; token budget cap for claims/notes.
- Backbone & many-writers migration: [../sessions/canvas-backbone-adoption.md](../sessions/canvas-backbone-adoption.md), [../sessions/many-writers-after-backbone.md](../sessions/many-writers-after-backbone.md).
