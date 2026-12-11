# Follow-up Session: Folded API Docs and Small-Model Tool-Calling Validation

Status: in progress (2026-12-11 — Antigravity plugin & Sub0Canvas folding proven model-free; **Step 4 live 27B–35B local-model proving run queued for a host with a local model runtime on port 8092**). Backlog: [../core/backlog.md](../core/backlog.md). Related: [../tooling/cli-card.md](../tooling/cli-card.md), [../tooling/cli-reference.md](../tooling/cli-reference.md), [../tooling/tool-surface.md](../tooling/tool-surface.md), [unified-workflow.md](unified-workflow.md).

## Goal

Treat the Sub0Squad harness as a **codified platform** whose API documentation is delivered to small (16k-context) workers through **Sub0Canvas's own folding mechanism**: a folded view summarizes capabilities within a strict token budget (acting as an API card), and workers zoom into deeper sections on demand (`READ ... SYMBOL` or `canvas_zoom`). Validate small-model (27B–35B Haiku-class) tool-calling capability end-to-end against this folded surface.

## Proven So Far (2026-12-11, Model-Free)

- **Antigravity IDE plugin (`Sub0Canvas/antigravity/`, symlinked at `~/.gemini/config/plugins/sub0canvas`):** parallel integration to `tools/vscode-fold.mjs` (Copilot), exposing `canvas_fold` (1–16 files or workspace-relative `dir`, with compact 1-line byte/token budget header), `canvas_zoom` (with unmatched-target typo warning), and `canvas_info` over stdio MCP (`sub0canvas_canvas`), a self-contained MCP App viewer (`ui://sub0canvas/viewer.html`, `aux_pane` + `global` entrypoints with symbol/heading target + line-range controls), and the `sub0canvas-folding` skill. Verified via `antigravity/test_sub0canvas_mcp.py` (**5/5 passing in 0.292s**) and live Antigravity `GetAllPlugins` / `RefreshMcpServers`.
- **Measured folded token budgets on `docs/tooling/cli-reference.md` (10,234 B / ~2,558 tok raw):**
  - `level: "context"`: **234 B (~58 tokens)** — 97.7% reduction.
  - `level: "declarations"`: **757 B (~189 tokens)** — 92.6% reduction.
  - `canvas_zoom` on `Engine Spec Format`: **1,708 B (~427 tokens)** — 83.3% reduction vs full file.

## Design & Open Steps

1. **Codified platform check (no doc drift):** add a model-free CTest check verifying that every public subcommand in `src/sub0squad.cpp` and canonical op in `docs/tooling/tool-surface.md` is documented in `docs/tooling/cli-reference.md`.
2. **Worker delivery via Sub0Canvas folding:** expose read-only harness/CLI API docs as canvas documents reachable by `READ` / `view` in `canvas_agent` and CLI-agent roles behind an opt-in switch; track zoom-in reads (`docReads`, bytes shown, turns to valid tool call) in `agent.json` / `bench`.
3. **Progressive-disclosure benchmark arm (`validation/tiers/`):** extend `t0_tools.py` and `run_t0_contract.py` with:
   - *Arm A (flat card):* full `cli-card.md` + inline examples.
   - *Arm B (folded reference):* Sub0Canvas-folded `cli-reference.md` + `READ`/`canvas_zoom` on demand.
   - Tasks: (a) direct tool/CLI call, (b) flag/exit-code lookup requiring 1 zoom-in, (c) multi-step workflow (`preflight` → `do` → `project watch`), (d) negative control (unsupported flag → `request`/`CONCERN`, never hallucinated).
4. **Follow-up on a machine with local 27B–35B runtime (port 8092):** run paired seeds on a Haiku-class 27B–35B local model (e.g. Basalt/Inkling or Qwen 35B; unavailable on the 2026-12-11 dev host) scoring strict tool-call compliance, zoom-in accuracy, token cost, and 95% Wilson intervals; record results in [../proving/experiments.md](../proving/experiments.md).

## Done Means

A 16k worker receives a ≤600-token folded API summary from Sub0Canvas, zooms into exact CLI/tool sections on demand, passes the codified-platform CTest drift guard, and has paired 27B–35B local-model tool-calling validation results recorded.
