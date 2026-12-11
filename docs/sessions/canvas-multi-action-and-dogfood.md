# Follow-up Session: Multi-Action Canvas Ops, Unix Primitives, and OSS Dogfooding

Status: in progress (2026-12-11 — **`Sub0Canvas 0.6.1` (`canvas_batch` ops + restricted `script` Python-AST sandbox, `grep`/`ls`/`read_near`, atomic rollback, `returnFold`/`edits[]`, `F11` `\"` recovery) landed (`15/15` replay, `10/10` MCP tests)** and 5 live `S2-Canvas-B` multi-action rounds `M1`–`M5` scored on cached `0.5.0`; `S3`/`S4`, live `0.6.1` reload, and port-8092 local inference queued). Backlog: [../core/backlog.md](../core/backlog.md). Shootout evidence: [../proving/mcp-shootout.md](../proving/mcp-shootout.md). Related: `Sub0Canvas/docs/sessions/write-tooling.md` (Backlog #25), [../tooling/tool-surface.md](../tooling/tool-surface.md), [folded-api-docs-and-tool-validation.md](folded-api-docs-and-tool-validation.md).

## Goal

Cut worker turns and token burn even further beyond Scenario 2's `-41.7%` to `-50.6%` prompt-token reduction while scaling from toy fixtures up to real multi-module C++/Python codebases—without burning cloud inference quota during iteration.

## 1. Multi-Action Canvas Commands (Turn Compression)

Today a worker spends 3–4 turns: `canvas_fold` → `canvas_zoom` → `canvas_edit_section` → final summary. Each removed round-trip saves ~1 full re-read of the running context (~5–11k prompt tokens per worker):
1. **`canvas_batch` (landed in `Sub0Canvas 0.6.0`/`0.6.1`):** runs ordered read/query/atomic-write ops (`fold`, `zoom`, `grep`, `ls`, `read_near`, `edit`, `append`) OR restricted Python-AST `script=...` loops with staged `ast.parse` pre-commit checks, `F11` `\"` recovery, and all-or-nothing rollback (`F14`–`F16`, `15/15` replay).
2. **`returnFold=false`, `edits[]`, & `read_near` (`landed 0.6.0`):** omit post-edit re-folding for 1-line receipts, batch multi-section edits atomically, and inspect `last_put` +/-N-line windows cleanly.
3. **Directional/guarded continuations (`write-tooling.md` §1–2, remaining):** `append_continue` longest suffix/prefix seam alignment and scratch `draft` + `materialize` (`create-if-absent` with idempotent receipt).
4. **Live `M1`–`M5` rounds (cached `0.5.0` MCP):** on minimal `S2-Canvas-B`, `M1` batched `canvas_fold` cut prompt tokens to **84,354** (**-12.8%** vs `S2-Canvas-B`, **-56.9%** vs `S2-Control-B`, `0` fails); `M3`–`M4` Python-call notation kept peak context at **8,532–8,576**; `M5` at `budget=3200` showed `W1` clean at **7,255 peak ctx / 25,309 prompt tok** while `W2` proved `0.5.0` still hits `F02`/`F03` fixed in `0.5.1+`. Details in [../proving/mcp-shootout.md](../proving/mcp-shootout.md).

## 2. Unix-Like Primitives Over Pinned Snapshots

Aligned with `write-tooling.md` §4 and [../tooling/tool-surface.md](../tooling/tool-surface.md), keeping schema bloat bounded inside `canvas_batch`:
- **Landed in `0.6.0`:** symbol-tagged `grep` (`file#symbol:line: text`), paged `ls` with active claim tags, and bounded `read_near` (`anchor=last_put` or explicit `line`).
- **Remaining:** strict unified-diff `canvas_patch` (dry-run + atomic apply, no fuzz/shell) and bounded `head`/`tail` / optional `sed`/`awk` read slices.

## 2b. Restricted Python-AST Expression POC (`canvas_script`)

- **Landed POC (`Sub0Canvas 0.6.1`, `F16`):** `canvas_batch(script=...)` evaluates a strictly whitelisted `ast.parse` subset (`MAX_SCRIPT_STEPS=250`, `MAX_LOOP_ITERS=64`, zero `exec`/imports/dunders) exposing `ls`, `grep`, `fold`, `zoom`, `read_near`, `edit`, and `append` with atomic write staging inside `canvas_batch` (no extra top-level schema bloat).
- **Next A/B gate:** benchmark `JSON ops[]` vs `script=...` on `S3`/`S4` multi-file loops and local `27B–35B` models on port `8092`.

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
