# Follow-up Session: Folded API Docs and Small-Model Tool-Calling Validation

Status: in progress (2026-12-11 — Antigravity plugin with concurrent `canvas_edit_section` + active claims, synonymous multi-file/single-file multi-agent sandbox harness, `3 × flash_lite` concurrency parity proof, and Open VSX alpha extension priming complete; **live 27B–35B local-model proving run queued for a host with a port 8092 model runtime**). Backlog: [../core/backlog.md](../core/backlog.md). Related: [../tooling/cli-card.md](../tooling/cli-card.md), [../tooling/cli-reference.md](../tooling/cli-reference.md), [../tooling/tool-surface.md](../tooling/tool-surface.md), [unified-workflow.md](unified-workflow.md), [many-writers-after-backbone.md](many-writers-after-backbone.md).

## Goal

Treat the Sub0Squad harness as a **codified platform** whose API documentation and multi-writer surface are delivered through **Sub0Canvas** (`canvas_fold`, `canvas_zoom`, `canvas_edit_section`, `canvas_info`):
- Physical multi-file layouts and virtual multi-section single-file layouts are **synonymous flat views** over the project.
- **Sub0Canvas owns the concurrency, transaction, and claim layer** (currently per-file `flock` + `claims.json` in `antigravity/bin/sub0canvas_mcp.py`, migrating onto C++ `DocumentEditor` / `ClaimPolicy` as the backbone lands).
- Validate small-model (27B–35B Haiku-class) tool calling against this folded surface.

## Proven So Far (2026-12-11)

- **Antigravity IDE plugin (`Sub0Canvas/antigravity/`, installed at `~/.gemini/config/plugins/sub0canvas`):**
  - Exposes `canvas_fold` (files or dir, `# active-claims:` header), `canvas_zoom` (progressive zoom + `"file#target"` shorthand + `actor` claim acquisition + `# notice:` on active blocks + `[start, end]` reveal tolerance), `canvas_edit_section` (cross-platform `flock`/`msvcrt` lock, live re-resolved AST/Canvas section spans, Python `ast.parse` pre-write check, atomic replace, encroachment refusal naming holder), and `canvas_info`.
  - Verified via `antigravity/test_sub0canvas_mcp.py` (**8/8 passing**, CTest `test_sub0canvas_mcp`, including 3 concurrent MCP server processes editing 3 sections of one file and active-claim encroachment guard) and live Antigravity `RefreshMcpServers`.
- **Measured folded token budgets on `docs/tooling/cli-reference.md` (10,234 B / ~2,558 tok raw):**
  - `level: "context"`: **234 B (~58 tokens)** — 97.7% reduction.
  - `level: "declarations"`: **757 B (~189 tokens)** — 92.6% reduction.
  - `canvas_zoom` (`Engine Spec Format`): **1,708 B (~427 tokens)** — 83.3% reduction.
- **Single-agent sandbox (`validation/antigravity_sandbox/harness.py`):** `setup`, `verify --trace`, `analyze`, `selftest` (`SELFTEST OK`), and live `flash_lite` V2 (**8/8** tests passing; Turn 1 `canvas_fold(dir=".")` succeeded inside `out/`).
- **Multi-agent concurrent sandbox parity (`validation/antigravity_sandbox/multi_agent_harness.py`):**
  - `selftest`: **SELFTEST OK** (9/9 tests on both layouts, zero lost writes, tamper guard).
  - **Live `3 × flash_lite` Canvas-only trials (`EnableWriteTools=false`):**
    - **Mode A (`multi-file`: `part_normalize.py`, `part_stats.py`, `part_render.py`):** 3 parallel workers passed **9/9** tests (`reportOutput`: `"hardware: count=3 total=12.50 avg=4.17\nsoftware: count=1 total=99.99 avg=99.99"`).
    - **Mode B (`single-file`: 3 sections in ONE shared `pipeline.py`):** 3 parallel workers passed **9/9** tests in **6 turns each** with **peak context 6,333–6,572 tokens** (well under 16k), automatically re-resolving shifted line spans (`8-10`, `3-5`, `47-49`), producing **byte-for-byte identical `reportOutput`** to Mode A.
- **Open VSX Alpha Package (`Sub0Canvas/vscode-extension/`):** `0.1.0-alpha.1` (`publisher: craighutchinson`, MIT, commands `foldActiveFile`/`foldFolder`/`checkCli`, `test_manifest.py` **2/2 passing** / CTest `test_openvsx_manifest`, publish guide at `Sub0Canvas/vscode-extension/PUBLISH_OPENVSX.md` for https://open-vsx.org/publish).
- **Codified release-gate CTests (`Sub0Squad/CMakeLists.txt`, `cmake/TestTiers.cmake`):** `test_cli_docs` (`smoke`/`structure`: verifies all 32 `src/sub0squad.cpp` subcommands in `docs/tooling/cli-reference.md` and 0 broken markdown links via `validation/antigravity_sandbox/check_cli_docs.py`), `test_agent_sandbox` (`full`/`agents`: `harness.py selftest`), and `test_agent_multi_sandbox` (`full`/`agents`: `multi_agent_harness.py selftest`).

## Design & Open Steps

1. **Codified platform & ergonomics (done in CTest, remaining below):**
   - Optional future extension: also cross-check `docs/tooling/tool-surface.md` ops if `tool-surface.md` changes dynamically.
   - Move `sub0canvas_mcp.py` section locking & claims onto `Sub0Canvas`'s native C++ `DocumentEditor` / `ClaimPolicy` store when the backbone lands ([many-writers-after-backbone.md](many-writers-after-backbone.md)).
2. **Worker delivery & progressive-disclosure arm (`validation/tiers/`):**
   - Expose folded API docs in `canvas_agent` / CLI roles behind an opt-in switch (`docReads` in `agent.json`/`bench`).
   - Add Arm A (flat `cli-card.md`) vs Arm B (folded `cli-reference.md` + `READ`/`canvas_zoom`) to `t0_tools.py` / `run_t0_contract.py`.
3. **Open VSX Alpha publish (owner credentials):** claim `craighutchinson` on https://open-vsx.org/publish and run `vsce package --pre-release` + `ovsx publish --pre-release` per `Sub0Canvas/vscode-extension/PUBLISH_OPENVSX.md`.
4. **Follow-up on a machine with local 27B–35B runtime (port 8092):** run paired seeds on a Haiku-class 27B–35B local model (unavailable on the 2026-12-11 dev host) scoring compliance, zoom accuracy, concurrency, and 95% Wilson intervals; record in [../proving/experiments.md](../proving/experiments.md).

## Done Means

A 16k worker receives a ≤600-token folded API summary from Sub0Canvas, zooms and edits sections safely in parallel across physical files or virtual blocks, passes the codified-platform CTest drift guard, and has paired 27B–35B local-model tool-calling validation results recorded.
