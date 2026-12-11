# Follow-up Session: Folded API Docs and Small-Model Tool-Calling Validation

Status: open (written 2026-12-11). Backlog: [../core/BACKLOG.md](../core/BACKLOG.md). Related: [../tooling/CLI_CARD.md](../tooling/CLI_CARD.md), [../tooling/CLI_REFERENCE.md](../tooling/CLI_REFERENCE.md), [../tooling/TOOL_SURFACE.md](../tooling/TOOL_SURFACE.md), [unified-workflow.md](unified-workflow.md).

## Goal

Treat the Sub0Squad harness as a **codified platform** whose API documentation is delivered to small (16k-context) workers through **Sub0Canvas's own folding mechanism**: a folded view summarizes capabilities within a strict token budget (acting as an API card), and workers zoom into deeper sections on demand (`READ ... SYMBOL`). Validate small-model tool-calling capability end-to-end against this folded surface before scaling to larger workflows.

## Design

1. **Two-tier documentation contract:**
   - **API Card** ([../tooling/CLI_CARD.md](../tooling/CLI_CARD.md), ~600 tokens): always fits in a small worker's base prompt; maps tasks to commands and names the zoom-in sections.
   - **Foldable Reference** ([../tooling/CLI_REFERENCE.md](../tooling/CLI_REFERENCE.md), [../tooling/TOOL_SURFACE.md](../tooling/TOOL_SURFACE.md)): concise, complete reference structured with unique `##` / `###` headings and a 1-line summary under each heading so `sub0canvas::foldedViewFor` produces a compact capability outline (~450 tokens) and `READ <doc> SYMBOL <heading>` returns only the requested section.
2. **Codified platform check (no doc drift):**
   - Add a model-free CTest check (e.g. `test_cli_docs` or extension of `test_reporting`) verifying that every public subcommand registered in `src/sub0squad.cpp` and every canonical tool op in `TOOL_SURFACE.md` is documented in `CLI_REFERENCE.md` (and vice versa).
3. **Worker delivery via Sub0Canvas folding:**
   - Expose read-only harness/CLI API docs as canvas documents reachable by `READ` (or `view`) in `canvas_agent` and CLI-agent roles, with a configurable token budget for the folded summary.
   - Track zoom-in reads (`docReads`, bytes shown, turns to valid tool call) in `agent.json` / `bench`.
4. **Small-model tool-calling validation (`validation/tiers/`):**
   - Extend `t0_tools.py` and `run_t0_contract.py` with a **progressive-disclosure arm**:
     - *Arm A (flat card):* full `CLI_CARD.md` + inline examples.
     - *Arm B (folded reference):* Sub0Canvas-folded `CLI_REFERENCE.md` (~450 tokens) + `READ`/`view` zoom-in on demand.
   - Benchmark tasks: (a) direct tool/CLI call from card, (b) flag/exit-code lookup requiring 1 zoom-in `READ`, (c) multi-step CLI workflow (`preflight` → `do` → `project watch`), (d) negative control (unsupported flag/command → `request` / `CONCERN`, never hallucinated).
   - Run paired seeds on the local small model (Inkling 2 Mini) and score strict compliance, zoom-in accuracy, token cost, and 95% Wilson intervals ([../proving/EXPERIMENTS.md](../proving/EXPERIMENTS.md)).

## Steps

1. Verify Sub0Canvas CG1/CG3 (`foldedViewFor` / `sectionViewFor` / `SYMBOL` on Markdown headings) against `docs/tooling/CLI_REFERENCE.md` in a model-free unit test (assert folded size ≤ 600 tokens and exact section zoom-in).
2. Add the codified-platform CTest check pinning `src/sub0squad.cpp` commands against `docs/tooling/CLI_REFERENCE.md`.
3. Wire read-only folded API doc access into the agent read path behind an opt-in switch.
4. Add the progressive-disclosure benchmark arm to `validation/tiers/run_t0_contract.py` / `t0_tools.py` with model-free scorer tests (`test_t0_contract.py`).
5. Run paired validation on the local small model and record results in [../proving/EXPERIMENTS.md](../proving/EXPERIMENTS.md).

## Done Means

A 16k worker receives a ≤600-token folded API summary from Sub0Canvas, zooms into exact CLI/tool sections on demand via `READ`, passes the codified-platform CTest drift guard, and has paired small-model tool-calling validation results recorded.
