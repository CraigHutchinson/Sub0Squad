# Follow-up Session: Multi-Action Canvas Ops, Unix Primitives, and OSS Dogfooding

Status: open (2026-12-11 — design & quota-scoping brief; **live Gemini model runs paused on multi-arm matrices in favour of `smoke`/`single-file` iteration and future local inference on port 8092**). Backlog: [../core/backlog.md](../core/backlog.md). Shootout baseline: [../proving/mcp-shootout.md](../proving/mcp-shootout.md). Related: `Sub0Canvas/docs/sessions/write-tooling.md` (Backlog #25), [../tooling/tool-surface.md](../tooling/tool-surface.md), [folded-api-docs-and-tool-validation.md](folded-api-docs-and-tool-validation.md).

## Goal

Cut worker turns and token burn even further beyond Scenario 2's `-41.7%` to `-50.6%` prompt-token reduction while scaling from toy fixtures up to real multi-module C++/Python codebases—without burning cloud inference quota during iteration.

## 1. Multi-Action Canvas Commands (Turn Compression)

Today a worker spends 3–4 turns: `canvas_fold` → `canvas_zoom` → `canvas_edit_section` → final summary. Each removed round-trip saves ~1 full re-read of the running context (~5–11k prompt tokens per worker):
1. **`canvas_batch` (ordered atomic pipeline, `write-tooling.md` §3):** run `find` / `zoom` / `edit` / `append` / `materialize` over staged in-memory buffers with forward references (`@match_end`, `@target_file`) and single-transaction rollback on conflict or syntax error.
2. **`returnFold` & post-edit receipt on `canvas_edit_section`:** optionally return the updated local fold window (`before_lines`/`after_lines`) + `ast.parse`/build precheck status inside the edit response (`canvas_read_near` / `anchor=last_put`), avoiding a verification read turn.
3. **Directional & guarded writes (`write-tooling.md` §1–2):** `append_at` (`front`/`back`/`before`/`after`), `append_continue` (longest suffix/prefix seam alignment), and scratch `draft` + `materialize` (`create-if-absent` with idempotent receipt).

## 2. Unix-Like Primitives Over Pinned Snapshots

Align `Sub0Canvas` MCP with `write-tooling.md` §4 and the 5-op surface in [../tooling/tool-surface.md](../tooling/tool-surface.md), keeping schema bloat bounded so Turn-1 context does not erode:
- **Symbol-tagged `canvas_grep`:** bounded literal/regex search over a snapshot returning `file#symbol` handles and 1-line context (`1` call vs `fold` all files → guess target).
- **Paged `canvas_ls` with claims:** compact tree + line counts + active claim holders (`# active-claims:`).
- **Strict unified-diff `canvas_patch`:** multi-hunk atomic apply + dry-run through the Canvas lock/revision path (no fuzz, no shell execution).
- **Bounded `head`/`tail` & optional `sed`/`awk` slices:** read-only line/column extraction on pinned snapshots.
- **Schema-budget guard:** fold extra verbs behind a compact action enum (`canvas_query` or `canvas_batch`) rather than adding 8 new top-level tool schemas (+1,000+ Turn-1 tokens).

## 3. Complexity & OSS Dogfood Scenario Ladder (`S3`–`S4`)

| Scenario | Size & Structure | Why It Matters |
|---|---|---|
| **S3 — Multi-module refactor** | ~25–40 KB spec/docs, ~600–1,000 LOC across 6+ files (`class` methods + cross-module types + unit suite) | Forces Control arms past the 16k worker budget while testing Canvas `grep` + `zoom` + claims at scale. |
| **S4 — Pinned-commit OSS / `Sub0Squad` dogfood** | Real pinned git commit of `Sub0Squad` (e.g. `printf` → `std::print` slice, or new CLI subcommand + `cli-reference.md` + unit test) | Proves multi-worker conflict avoidance, cross-language outlining (C++/CMake/Markdown), and real `cmake`/`ctest` gating on non-synthetic code. |

## 4. Quota-Conscious Iteration Policy

- **Default loop (`smoke`):** iterate with `shootout.py plan --tier smoke` (`S2-Canvas-B` single-file only, **3 workers** instead of 24) and deterministic `shootout.py replay` + `multi_agent_harness.py selftest --tier smoke`.
- **Single-file sweep (`--tier single-file`):** 6 Canvas workers across S1/S2 before broad multi-arm checks.
- **Full / Release Gate (`--tier full`):** 24 workers across S1/S2 Control + Canvas multi-file & single-file, updating `mcp-shootout.md` tables/plots — reserved for release gates or local port-8092 model runs (`27B–35B` / `9B–14B`) once available.

## Done Means

`canvas_batch` and `canvas_grep`/`canvas_patch` prototypes exist in `Sub0Canvas`, deterministic `S3` fixture + `S4` pinned-commit dogfood harness pass model-free `selftest`, and paired local-model results on port `8092` are logged in [../proving/mcp-shootout.md](../proving/mcp-shootout.md).
