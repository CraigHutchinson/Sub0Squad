# Block Proving Grounds and Model Tiers

Bottom-up validation ladder: model-free blocks first, then T0–T5 model tiers, T0 DAG layers, and the iterative T0 sandbox. Historical Nov 2026 experiment logs are in [../archive.md](../archive.md).

## 1. Model-Free Blocks (0–12)

Run with `sub0squad block list` and `sub0squad block run [--block -1] [--fixtures <Sub0Canvas checkout>/fixtures/replies] [--out out/scenarios] [--cases 1000] [--exe PATH]` (defaults shown; `--block -1` runs all blocks) → `block-results.json` (`block-results-1`). Throughput by default (`planParallel` in `include/sub0squad/throughput.hpp`).

- **Proven model-free:** Block 0 (`test_stream`), Block 1 (reply fixtures from the Sub0Canvas checkout selected by CMake — 30 historical copies in `tests/data/replies/` — turn control), Block 2 (`scenario selftest`), Block 4 (folded views), Block 5 (`canvasModelCheck`, 1,000 cases), Block 6 (`parallelSectionsProof` + `SlotModel` placeholder), Block 9 (golden decision logs `tests/data/actions/*.ndjson`), Block 10 (`test_process`/`test_predicate`).
- **Open / unbuilt:** Block 3 (model results), Block 4 (read-then-edit model scenario), Block 5 (canvas model scenarios), Block 6 (real model speed-up/parity), Block 7 (seam integration fixture), Block 8 (division fixture, partial), Block 9 (real-run replay), Blocks 11–12.

## 2. Model Tiers (T0–T5) & Release Policy

- **T0 (single worker, seeded edit):** `validation/tiers/make_t0.py`, `check_t0.sh` (verify seeds fail model-free), `run_t0.sh` (repo-wide lock `out/runs/t0.lock`, exit `4` on contention; `START=n run_t0.sh <repo> <engine> <repeats> <case...>`; `@smoke` writes `smoke.json/md`, non-admitting; `@quick --dig` enables interactive root-cause digging, off in CI), `gate_t0.py` (`gate.json/md`, PASS = 100% over ≥3 counted runs matching build/engine/`case_key`; exits `0` PASS / `1` FAIL / `2` INCOMPLETE), `quality_t0.py` (leftovers hard-fail; collateral/repetition/format reported).
- **T1 & T2 (calculator against owner's tests; T2 adds forked sections):** `validation/tiers/t1-plan.json`, `run_tier.sh <repo> 1|2 <engine>` (blocks without enforced T0 PASS, exit 3; `--force "why"` writes `forced.txt` + `t0-gate.json`). Note: `run_tier.sh` does not yet enforce T1 PASS before T2.
- **T3–T5 (product tiers):** `validation/tiers/product_tiers.py stage 3|4|5` and `run <tier> --prior <received-run> [--staged ID]`; model-free acceptance for T3/T4 (10 cases) and T5 (13 cases, right-assoc power + unary precedence).
- **Release policy:** `v*`, `milestone/*`, and `ci:release` PRs (a label no workflow in this repo honours) require a local enforced T0 PASS and `ctest --preset full` (which enforces `test_cli_docs`, `test_agent_sandbox` single-agent Canvas folding/zooming + integrity/trace validation, and `test_agent_multi_sandbox` concurrent 3-agent Mode A multi-file vs Mode B single-file Canvas editing parity, alongside `test_sub0canvas_mcp` and `test_openvsx_manifest` in `Sub0Canvas`); `agents`-layer edits run touched T0 cases or `@smoke`.
- **Single-turn KPI vs N-turn gate:** first-pass acceptance is a KPI; the quality gate is acceptance within `--repair-turns N`.

## 3. T0 DAG Layers & Calibration

`make_t0.py` models 30 T0 cases as a `requires` DAG (8 tops including `edit-mix`, `build-mix`, `files-mix` + 22 lower nodes).

- **Built (steps 1–4):** `make_t0.py . --list tree`, `gate_t0.py` tree rendering, selectors `@calibration`/`@quick`/`@release`/`@tops`, `dig_t0.py` (`validation/tiers/dig_t0.py <repo> --engine NAME [--top NAME ...] [--budget-min 90] [--dig-runs 3]`; writes `dig-<top>.md/json`; exits `0` root found / `1` flaky only / `2` budget spent), `run_t0.sh --plan`, `T0_OUT`.
- **Active operational switches & scripts:**
  - `SUB0SQUAD_EDIT_ADDRESS=visible-range` (opt-in edit addressing; benchmarks: `edit_syntax_shootout.py`, `edit_address_ab.py`, `edit_address_full.py`).
  - `T0_COST_MODE=measure` (writes non-admitting `gate-measure.json/md`) + `python -B validation/tiers/calibrate_t0.py OUT_DIR`.
  - `T0_PROCESS_PROFILE=simple|legacy` (`t0-simple-process.json`; writes `workflow-profile.txt` and requires a fresh `T0_OUT` directory to change), `t0-golden-paths.json` (shadow warnings).
  - Case dispositions: park `half-written` tuning; debug smallest mechanism before `wrong-approach`/`skeleton`; keep continuation separate.
- **Open (step 5):** switch `GATE` to tops + `RELEASE` to all 30 nodes, wire `REQUIRES` blocking in `gate_t0.py`, owner decision #15 (`quick` PASS vs same-build `release` PASS and release leaf repeat count 1 vs 2 in [../core/status.md](../core/status.md#4-open-owner-decisions)).

## 4. T0 Iterative Sandbox (`validation/tiers/t0_sandbox.py`)

Isolated single-case prompt/repair iteration with fairness preflight, prepared resume contexts (`--cut`), private tester (rule preservation, leakage, test gaming, negative controls), immutable trial ledger, shadow-mode 5-call early-stop, and 10-seed paired held-out proof gate (10/10 + private tester PASS):

```sh
python -B validation/tiers/t0_sandbox.py preflight [--cut 116 --handoff FILE]
python -B validation/tiers/t0_sandbox.py run --seed 4101 --prompt FILE [--parent TRIAL-ID] [--cut 116 --handoff FILE] [--t1-source FILE]
python -B validation/tiers/t0_sandbox.py review --parent TRIAL-ID
python -B validation/tiers/t0_sandbox.py continuation --seed 4101 --timeout 180
```

*(Tool-surface exercises `t0_tools.py` / `run_t0_contract.py` live in [../tooling/tool-surface.md](../tooling/tool-surface.md).)*
