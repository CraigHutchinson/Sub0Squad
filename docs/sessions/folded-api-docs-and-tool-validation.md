# Follow-up Session: Folded API Docs and Small-Model Tool-Calling Validation

Status: in progress (2026-12-11 — Antigravity plugin `0.5.3`, single/multi-agent sandbox parity, `3 × gemini-3.5-flash-lite` S1/S2 shootouts, failure catalogue `sub0squad-mcp-failure-catalogue-2`, and Open VSX alpha extension scaffold complete; **cross-runner VSIX and port-8092 local-model runs queued**). Backlog: [../core/backlog.md](../core/backlog.md). Evidence, tables, and charts: [../proving/shootout/README.md](../proving/shootout/README.md). Related: [../tooling/cli-card.md](../tooling/cli-card.md), [../tooling/cli-reference.md](../tooling/cli-reference.md), [../tooling/tool-surface.md](../tooling/tool-surface.md), [unified-workflow.md](unified-workflow.md), [many-writers-after-backbone.md](many-writers-after-backbone.md).

## Goal

Treat the Sub0Squad harness as a **codified platform** whose API documentation and multi-writer surface are delivered through **Sub0Canvas** (`canvas_fold`, `canvas_zoom`, `canvas_edit_section`, `canvas_info`):
- Physical multi-file layouts and virtual multi-section single-file layouts are **synonymous flat views** over the project.
- **Sub0Canvas owns the concurrency, transaction, and claim layer** (currently per-file lock + `claims.json` in `Sub0Canvas/antigravity/bin/sub0canvas_mcp.py`, migrating onto C++ `DocumentEditor` / `ClaimPolicy` as the backbone lands).
- Validate small-model tool calling across model sizes and IDE/CLI runners against this folded surface.

## Landed So Far

- **Antigravity MCP plugin (`Sub0Canvas/antigravity/`, `sub0canvas_canvas`):** `0.5.3` with per-section locking, active claims, `"file#target"` shorthand, batched `canvas_fold`, `lines[]` edits, parameter alias normalization, and `Class.method` auto-indent (`test_sub0canvas_mcp` passing).
- **Codified release gates (`CMakeLists.txt`, `cmake/TestTiers.cmake`):** `test_cli_docs` (`smoke`: CLI parity + doc hygiene), `test_agent_sandbox`, and `test_agent_multi_sandbox` (Scenario 1, Scenario 2 `ledger_harness`, `shootout.py` replay/summary/charts).
- **Empirically verified shootout (`gemini-3.5-flash-lite`):** documented with all tables, provenance, failure catalogue `F01`–`F13`, and Mermaid `xychart-beta` plots in [../proving/shootout/README.md](../proving/shootout/README.md) (`0/19` S2 Canvas fails, `-41.7%` / `-50.6%` prompt tokens vs Control).
- **Open VSX Alpha package (`Sub0Canvas/vscode-extension/`):** `0.1.0-alpha.1` (`publisher: craighutchinson`, MIT, `test_openvsx_manifest` passing, publish guide in `Sub0Canvas/vscode-extension/PUBLISH_OPENVSX.md`).

## Open Steps

1. **Codified platform & backbone migration:**
   - Cross-check [../tooling/tool-surface.md](../tooling/tool-surface.md) ops if `tool-surface.md` changes dynamically.
   - Move `sub0canvas_mcp.py` section locking and claims onto `Sub0Canvas`'s native C++ `DocumentEditor` / `ClaimPolicy` store ([many-writers-after-backbone.md](many-writers-after-backbone.md)).
2. **Worker delivery & progressive-disclosure arm (`validation/tiers/`):**
   - Expose folded API docs in `canvas_agent` / CLI roles behind an opt-in switch (`docReads` in `agent.json`/`bench`).
   - Add Arm A (`cli-card.md`) vs Arm B (folded `cli-reference.md` + `READ`/`canvas_zoom`) to `t0_tools.py` / `run_t0_contract.py`.
3. **Open VSX Alpha publish (owner credentials):** claim `craighutchinson` on https://open-vsx.org/publish and run `vsce package --pre-release` + `ovsx publish --pre-release`.
4. **Cross-runner & local-model follow-up (`vscode-vsix`, `sub0squad` native harness, port 8092):**
   - Refresh the live Antigravity MCP server to `0.5.3` and re-score `S1`/`S2` with `shootout.py ingest --update-catalogue`.
   - Run `S1`/`S2` via **Sub0Canvas VS Code VSIX** (`Sub0Canvas/vscode-extension/`) across non-Antigravity local and cloud runners.
   - Run `S1`/`S2` via **`sub0squad` native harness** against **local 27B–35B Haiku-class** and **9B–14B** models (port 8092, unavailable on 2026-12-11 dev host) plus larger `S3+` multi-module scenarios; record paired seeds and 95% Wilson intervals in [../proving/experiments.md](../proving/experiments.md).

## Done Means

A 16k worker receives a <=600-token folded API summary from Sub0Canvas, zooms and edits sections safely in parallel across physical files or virtual blocks, passes CTest doc/sandbox gates, and has cross-runner (`vscode-vsix`, `sub0squad`) local 27B–35B results recorded in [../proving/shootout/README.md](../proving/shootout/README.md).
