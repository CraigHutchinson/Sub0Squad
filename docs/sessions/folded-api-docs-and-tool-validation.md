# Follow-up Session: Folded API Docs and Small-Model Tool-Calling Validation

Status: in progress (2026-12-11 — Antigravity plugin, deterministic sandbox harness, `flash_lite` proving trial, and `pro` dogfood fault analysis complete; **Step 4 live 27B–35B local-model proving run queued for a host with a local model runtime on port 8092**). Backlog: [../core/backlog.md](../core/backlog.md). Related: [../tooling/cli-card.md](../tooling/cli-card.md), [../tooling/cli-reference.md](../tooling/cli-reference.md), [../tooling/tool-surface.md](../tooling/tool-surface.md), [unified-workflow.md](unified-workflow.md).

## Goal

Treat the Sub0Squad harness as a **codified platform** whose API documentation is delivered to small (16k-context) workers through **Sub0Canvas's own folding mechanism**: a folded view summarizes capabilities within a strict token budget (acting as an API card), and workers zoom into deeper sections on demand (`READ ... SYMBOL` or `canvas_zoom`). Validate small-model (27B–35B Haiku-class) tool-calling capability end-to-end against this folded surface.

## Proven So Far (2026-12-11)

- **Antigravity IDE plugin (`Sub0Canvas/antigravity/`, installed at `~/.gemini/config/plugins/sub0canvas`):** parallel integration to `tools/vscode-fold.mjs` (Copilot), exposing `canvas_fold`, `canvas_zoom`, and `canvas_info` (all with `readOnlyHint: true` annotations) over stdio MCP (`sub0canvas_canvas`), a self-contained MCP App viewer (`ui://sub0canvas/viewer.html`, `aux_pane` + `global` entrypoints), and the `sub0canvas-folding` skill. Verified via `antigravity/test_sub0canvas_mcp.py` (**5/5 passing**) and live Antigravity `GetAllPlugins` / `RefreshMcpServers`.
- **Measured folded token budgets on `docs/tooling/cli-reference.md` (10,234 B / ~2,558 tok raw):**
  - `level: "context"`: **234 B (~58 tokens)** — 97.7% reduction.
  - `level: "declarations"`: **757 B (~189 tokens)** — 92.6% reduction.
  - `canvas_zoom` on `Engine Spec Format`: **1,708 B (~427 tokens)** — 83.3% reduction vs full file.
- **Deterministic Antigravity sandbox harness (`validation/antigravity_sandbox/harness.py`):**
  - `setup`, `verify --trace`, `analyze <transcript.jsonl>`, and `selftest` (`SELFTEST OK`: verifies failing baseline, Sub0Canvas MCP fold+zoom including gitignored `out/`, transcript analysis, reference pass, and test/spec tamper rejection).
- **Dogfood two-role trial (`flash_lite` worker + `pro` Fault Analyst):**
  - `pro` Fault Analyst dogfooded `sub0canvas_canvas` and caught 6 concrete issues (subsequently fixed): (1) `app/fold.cpp` walking above `--root` into parent `.git` and failing on gitignored `out/`, (2) `canvas_zoom` schema missing `anyOf([target, reveal])` and allowing `level="full"` file dumps, (3) `harness.py` trace gating accepting errored/`full` calls, (4) missing `peakContextTokens` (`input + cache_read`), (5) `_TOKEN_RE` bug on `"10-5"` / invalid chars, (6) `setup` `__pycache__` / `verdict.json` hygiene.
  - Post-fix **`flash_lite` worker V2** (`out/runs/ag-sandbox-flash-lite-2`): Turn 1 `canvas_fold(dir=".", level="context")` succeeded inside `out/`; worker fixed `calc.py` and passed **8/8** stricter tests; `harness.py verify --trace` passed (`succeededFoldCount=1`, `succeededProgressiveZoomCount=3`, `turns=13`, `peakContextTokens=16359`, `failedCallCount=3` from recoverable schema misses such as passing `reveal: [1, 35]` before self-correcting to `"1-35"`).

## Design & Open Steps

1. **Codified platform check (no doc drift):** add a model-free CTest check verifying that every public subcommand in `src/sub0squad.cpp` and canonical op in `docs/tooling/tool-surface.md` is documented in `docs/tooling/cli-reference.md`.
2. **Worker delivery via Sub0Canvas folding:** expose read-only harness/CLI API docs as canvas documents reachable by `READ` / `view` in `canvas_agent` and CLI-agent roles behind an opt-in switch; track zoom-in reads (`docReads`, bytes shown, turns to valid tool call) in `agent.json` / `bench`. Also accept `[start, end]` integer pairs in `canvas_zoom.reveal` (or clarify `"1-35"` string examples) to cut `flash_lite` call retries.
3. **Progressive-disclosure benchmark arm (`validation/tiers/`):** extend `t0_tools.py` and `run_t0_contract.py` with:
   - *Arm A (flat card):* full `cli-card.md` + inline examples.
   - *Arm B (folded reference):* Sub0Canvas-folded `cli-reference.md` + `READ`/`canvas_zoom` on demand.
   - Tasks: (a) direct tool/CLI call, (b) flag/exit-code lookup requiring 1 zoom-in, (c) multi-step workflow (`preflight` → `do` → `project watch`), (d) negative control (unsupported flag → `request`/`CONCERN`, never hallucinated).
4. **Follow-up on a machine with local 27B–35B runtime (port 8092):** run paired seeds on a Haiku-class 27B–35B local model (e.g. Basalt/Inkling or Qwen 35B; unavailable on the 2026-12-11 dev host) scoring strict tool-call compliance, zoom-in accuracy, token cost, and 95% Wilson intervals; record results in [../proving/experiments.md](../proving/experiments.md).

## Done Means

A 16k worker receives a ≤600-token folded API summary from Sub0Canvas, zooms into exact CLI/tool sections on demand, passes the codified-platform CTest drift guard, and has paired 27B–35B local-model tool-calling validation results recorded.
