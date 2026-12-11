# Tool Surface and Exercises

Design of the worker tool surface (not yet wired into the production parser) and the operator runbook for the active tool-call exercises in `validation/tiers/`.

## 1. Three-Layer Separation

- **Layer 0 (Operations):** canonical 5-operation set below.
- **Layer 1 (Guidance):** usage instructions generated from one source-of-truth table.
- **Layer 2 (Embedding):** Harness text protocol (default, Arm A) vs Native tool calling (`--encoding native`, opt-in Arm B). Both share common T1/T2/T3 tiers plus a separate framing metric.

## 2. Five-Operation Set

| Op | Purpose & Addressing |
|---|---|
| `view` | Read `text` or `outline` by file, line range, symbol, or handle + context |
| `search` | Search `content` or `paths` (`literal`, `regex`, `identifier`); capped; returns handles |
| `edit` | Modify by range, symbol, after-anchor, `match` (with **expected count**), or whole-file |
| `rename` | Move path; delete = rename into `.bin/<path>` |
| `request` | Record missing capability (`FIND TOOL` → `tool-needs.jsonl`) |

**Aliases (`ALIASES` in `validation/tiers/t0_tools.py`):** score strict vs `aliased` intent separately; unmapped verbs become `request`; dropped arguments are never guessed.

**Capacity warning:** `engineSlots` queries `/slots`, but planner/workflow leases still use configured `maxConcurrent`—set `slots=1` for a 1-slot Inkling 2 Mini server until reconciled.

**Early findings (Nov 2026 exercises):** direct contract exercises separate framing compliance from task reasoning; `squad_system_candidate.txt` (general candidate) is tested against `tool_prompt_v2.txt` (exercise-only control).

## 3. Running Tool Exercises (`validation/tiers/`)

Run serially against a running server; use a fresh `--out` directory per run.

- **Model-free scorer tests:**
  ```sh
  python -B -m unittest discover -s validation/tiers -p 'test_t0_*.py'
  # or specifically: test_t0_contract test_t0_tools test_t0_self_format
  ```
- **Check server capacity:** `GET /props` (`model_alias`, `total_slots`) and `GET /slots`.
- **Contract exercise & comparator:**
  ```sh
  python -B validation/tiers/run_t0_contract.py --out "$outDir/squad" --model "$modelName" --url "$endpoint" --samples 3 --seed 9201 --max-tokens 1024 --direct-exercise [--prompt FILE] [--heldout]
  python -B validation/tiers/compare_t0_contract.py A/manifest.json B/manifest.json
  ```
  `compare_t0_contract.py` refuses incomplete or mismatched runs.
- **Self-format exploration:**
  ```sh
  python -B validation/tiers/t0_self_format.py [--prompt-from manifest.json]
  python -B validation/tiers/t0_self_format_check.py
  ```
- **Tool-use probe (`t0_tools.py`, T1/T2/T3 tiers, `need` arm):**
  ```sh
  python -B validation/tiers/t0_tools.py list
  python -B validation/tiers/t0_tools.py selftest   # 26 model-free controls
  python -B validation/tiers/t0_tools.py run --out NEW_DIR --model qwen35 --arm need --samples 3
  ```

**Guardrails:** `--heldout` is a stress set, not a blind evaluation. The checker verifies syntax, operation, and exact arguments only—not execution effect, safety, or real-workflow adoption.

## 4. Open

- Unbuilt: production canonical op table, `--encoding native` arm, usage variants A/B, multi-address & blind adoption cases, reconciling `maxConcurrent` with `/slots`.
- Open owner decisions (#14: Inkling 2 Mini `tools` template check, `request` signal vs queue, 5-op grain): [../core/status.md](../core/status.md#4-open-owner-decisions).
