# Follow-up Session: Multi-Action Canvas Ops, Unix Primitives, and OSS Dogfooding

Status: in progress — `S3`/`S4`, live `canvas_batch` trials, and port-8092 local inference remain queued (landed `0.6.x` ops and `M1`–`M6` evidence: [../proving/shootout/README.md](../proving/shootout/README.md)). Backlog: [../core/backlog.md](../core/backlog.md). Related: `Sub0Canvas/docs/sessions/write-tooling.md` (Backlog #25), [../tooling/tool-surface.md](../tooling/tool-surface.md), [folded-api-docs-and-tool-validation.md](folded-api-docs-and-tool-validation.md).

## Goal

Cut worker turns and token burn even further beyond Scenario 2's `-41.7%` to `-50.6%` prompt-token reduction while scaling from toy fixtures up to real multi-module C++/Python codebases—without burning cloud inference quota during iteration.

## 1. Multi-Action Canvas Commands (Turn Compression)

Landed in Sub0Canvas `0.6.x` and not re-described here: `canvas_batch` (ordered ops and restricted `script=...`), `returnFold=false` receipts, `edits[]`, symbol-tagged `grep`, paged `ls`, bounded `read_near`, rollback, and `F11` `\"` recovery — evidence in [../proving/shootout/README.md](../proving/shootout/README.md). Remaining:

- **Directional/guarded continuations (`write-tooling.md` §1–2):** `append_continue` longest suffix/prefix seam alignment and scratch `draft` + `materialize` (`create-if-absent` with idempotent receipt).
- **Unix-like primitives:** strict unified-diff `canvas_patch` (dry-run + atomic apply, no fuzz/shell) and bounded `head`/`tail` / optional `sed`/`awk` read slices, aligned with `write-tooling.md` §4 and [../tooling/tool-surface.md](../tooling/tool-surface.md), keeping schema bloat bounded inside `canvas_batch`.
- **Script A/B gate:** the landed `canvas_batch(script=...)` POC is a strictly whitelisted `ast.parse` subset (`MAX_SCRIPT_STEPS=250`, `MAX_LOOP_ITERS=64`, zero `exec`/imports/dunders); benchmark `JSON ops[]` vs `script=...` on `S3`/`S4` multi-file loops and local `27B–35B` models on port `8092`.
- **Live trials:** benchmark live `canvas_batch`/`script` A/B (the `M1`–`M6` rounds are recorded in the shootout docs, not here).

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
