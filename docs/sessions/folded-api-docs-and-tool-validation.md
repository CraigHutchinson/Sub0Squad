# Follow-up Session: Folded API Docs and Small-Model Tool-Calling Validation

Status: in progress — **cross-runner VSIX and port-8092 local-model runs queued** (landed work is in `git log` and the shootout evidence). Backlog: [../core/backlog.md](../core/backlog.md). Evidence and tables: [../proving/shootout/README.md](../proving/shootout/README.md). Related: [../tooling/cli-card.md](../tooling/cli-card.md), [../tooling/cli-reference.md](../tooling/cli-reference.md), [../tooling/tool-surface.md](../tooling/tool-surface.md), [unified-workflow.md](unified-workflow.md), [many-writers-after-backbone.md](many-writers-after-backbone.md).

## Goal

Treat the Sub0Squad harness as a **codified platform** whose API documentation and multi-writer surface are delivered through **Sub0Canvas** (`canvas_fold`, `canvas_zoom`, `canvas_edit_section`, `canvas_info`):
- Physical multi-file layouts and virtual multi-section single-file layouts are **synonymous flat views** over the project.
- **Sub0Canvas owns the concurrency, transaction, and claim layer** (currently per-file lock + `claims.json` in `Sub0Canvas/antigravity/bin/sub0canvas_mcp.py`, migrating onto C++ `DocumentEditor` / `ClaimPolicy` as the backbone lands).
- Validate small-model tool calling across model sizes and IDE/CLI runners against this folded surface.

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
   - Run `S1`/`S2` via **`sub0squad` native harness** against **local 27B–35B Haiku-class** and **9B–14B** models (port 8092, unavailable on 2026-12-11 dev host) plus larger `S3+` multi-module scenarios; record results under the statistical bar in [../proving/experiments.md](../proving/experiments.md#1-method-rules).

## Done Means

A 16k worker receives a <=600-token folded API summary from Sub0Canvas, zooms and edits sections safely in parallel across physical files or virtual blocks, passes CTest doc/sandbox gates, and has cross-runner (`vscode-vsix`, `sub0squad`) local 27B–35B results recorded in [../proving/shootout/README.md](../proving/shootout/README.md).
