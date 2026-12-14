# Follow-up Session: Multi-Action Canvas Ops, Unix Primitives, and OSS Dogfooding

Status: in progress (2026-12-13 — **`Sub0Canvas a65ed8c` (`SUB0CANVAS_WORKSPACE`, `compact=text`, `*#TARGET`, doc-claim filter, `F18` hint on top of `0.6.2`) + modular `canvas_prompts.py` landed (`17/17` replay); `M7-Prefold` hit `63,194` tok (`-67.7%` vs `Ctrl-B`, `7,245` peak)**; `S3`/`S4`, live `canvas_batch`, and port-8092 local runs queued). Backlog: [../core/backlog.md](../core/backlog.md). Shootout: [../proving/shootout/README.md](../proving/shootout/README.md). Related: `Sub0Canvas/docs/sessions/write-tooling.md`, [../tooling/tool-surface.md](../tooling/tool-surface.md), [folded-api-docs-and-tool-validation.md](folded-api-docs-and-tool-validation.md).

## Goal

Cut worker turns and token burn even further beyond Scenario 2's `-41.7%` to `-50.6%` prompt-token reduction while scaling from toy fixtures up to real multi-module C++/Python codebases—without burning cloud inference quota during iteration.

## 1. Multi-Action Canvas Commands (Turn Compression)

Today a worker spends 3–4 turns: `canvas_fold` → `canvas_zoom` → `canvas_edit_section` → final summary. Each removed round-trip saves ~1 full re-read of the running context (~5–11k prompt tokens per worker):
1. **`canvas_batch` (landed in `Sub0Canvas 0.6.0`/`0.6.1`):** runs ordered read/query/atomic-write ops (`fold`, `zoom`, `grep`, `ls`, `read_near`, `edit`, `append`) OR restricted Python-AST `script=...` loops with staged `ast.parse` pre-commit checks, `F11` `\"` recovery, and all-or-nothing rollback (`F14`–`F16`, `15/15` replay).
2. **`returnFold=false`, `edits[]`, & `read_near` (`landed 0.6.0`):** omit post-edit re-folding for 1-line receipts, batch multi-section edits atomically, and inspect `last_put` +/-N-line windows cleanly.
3. **Directional/guarded continuations (`write-tooling.md` §1–2, remaining):** `append_continue` longest suffix/prefix seam alignment and scratch `draft` + `materialize` (`create-if-absent` with idempotent receipt).
4. **Live `M1`–`M7` rounds:** `M1` batched `canvas_fold` cut autonomous `S2-Canvas-B` to **84,354** (**-56.9%** vs `Ctrl-B`); `M6` (`0.6.2` `isolated=true`, `returnFold=false`) matched clean `W2` single-file vs multi-file within `14` peak tokens (`8,530` vs `8,516`). `M7-Prefold` (coordinator pre-folding via modular `canvas_prompts.py` + `Sub0Canvas a65ed8c`) cut `S2-Canvas-B` to **63,194** (**-67.7%** vs `Ctrl-B`, **7,245** max peak; clean `W1`/`W2` `17,495`/`19,254` in `3` turns). Details: [../proving/shootout/README.md](../proving/shootout/README.md).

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

- **Context vs. visibility trade-off (open concern):** `isolated=true` removes single-file bloat, but hiding siblings can conceal shared types/imports/invariants or concurrent neighbor edits; use `S3`/`S4` to evaluate configurable visibility levels (`isolated` / `signatures` / `deps` / `full`), automatic shared-header pinning, or sibling-edit drift notices.

## 4. Quota-Conscious Iteration Policy

- **Default loop (`smoke`):** iterate with `shootout.py plan --tier smoke` (`S2-Canvas-B` single-file only, **3 workers** instead of 24) and deterministic `shootout.py replay` + `multi_agent_harness.py selftest --tier smoke`.
- **Single-file sweep (`--tier single-file`):** 6 Canvas workers across S1/S2 before broad multi-arm checks.
- **Full / Release Gate (`--tier full`):** 24 workers across S1/S2 Control + Canvas multi-file & single-file, appending rows to `shootout/results/arms.csv` and regenerating the overviews — reserved for release gates or local port-8092 model runs (`27B–35B` / `9B–14B`) once available.

## Done Means

`canvas_batch` and `canvas_grep`/`canvas_patch` prototypes exist in `Sub0Canvas`, deterministic `S3` fixture + `S4` pinned-commit dogfood harness pass model-free `selftest`, and paired local-model results on port `8092` are logged in [../proving/shootout/README.md](../proving/shootout/README.md).
