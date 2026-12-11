# Sub0Canvas MCP & Multi-Agent Shootout Evidence

Canonical metrics, tables, and visual plots comparing Sub0Canvas folded/section-edit views against standard whole-file reading/editing across concurrent multi-agent sandboxes. Session follow-up plan and open items live in [../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md).

## Reproducibility & Failure Catalogue

- **Catalogue & scorer:** [../../validation/antigravity_sandbox/failure_catalogue.json](../../validation/antigravity_sandbox/failure_catalogue.json) (`schema: "sub0squad-mcp-failure-catalogue-2"`, entries `F01`–`F18`) and [../../validation/antigravity_sandbox/shootout.py](../../validation/antigravity_sandbox/shootout.py).
- **Commands:**
  ```sh
  python3 validation/antigravity_sandbox/shootout.py plan                   # smoke default: S2 Canvas single-file (3w) to conserve quota
  python3 validation/antigravity_sandbox/shootout.py plan --tier full       # release gate: all 8 S1/S2 Control+Canvas arms (24w)
  python3 validation/antigravity_sandbox/multi_agent_harness.py selftest    # smoke default (--tier single-file | --tier full for CI gate)
  python3 validation/antigravity_sandbox/shootout.py replay [--filter TAG]  # 16/16 failure=>pass vectors against sub0canvas_mcp.py (0.6.2)
  python3 validation/antigravity_sandbox/shootout.py report                 # failure catalogue summary (F01-F18)
  python3 validation/antigravity_sandbox/shootout.py summary --format full  # regenerate tables below
  python3 validation/antigravity_sandbox/shootout.py charts --format full   # regenerate Mermaid xychart-beta blocks below
  ```
- **Next-wave roadmap (multi-action Canvas ops, Unix primitives, `S3`/`S4` OSS dogfooding):** [../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md).
- **Deterministic release gates:** CTest `test_cli_docs` ([check_cli_docs.py](../../validation/antigravity_sandbox/check_cli_docs.py)), `test_agent_sandbox` ([harness.py](../../validation/antigravity_sandbox/harness.py)), and `test_agent_multi_sandbox` ([multi_agent_harness.py](../../validation/antigravity_sandbox/multi_agent_harness.py) + [ledger_harness.py](../../validation/antigravity_sandbox/ledger_harness.py)).

## Folded API Reference Token Budgets

Measured on [../tooling/cli-reference.md](../tooling/cli-reference.md) (`10,234 B` / `~2,558` tokens raw) via `sub0canvas_canvas`:

| Fold / Zoom View | Payload | Token Reduction vs Raw |
|---|---:|---:|
| `level: "context"` | 234 B (~58 tok) | -97.7% |
| `level: "declarations"` | 757 B (~189 tok) | -92.6% |
| `canvas_zoom` (`Engine Spec Format`) | 1,708 B (~427 tok) | -83.3% |

## Key Findings & Bias Audit

1. **Lower Turn-1 & Peak Context:** Dropping write-tool schemas cuts Turn-1 context by ~1,050 tokens (`4,819–4,886` Canvas vs `5,889–5,904` Control). On the small 43-line Scenario 1 fixture, hardened Canvas arms save **10%–18% prompt tokens** and **14%–17% peak context** while keeping multi-file and single-file shared-canvas outputs byte-for-byte identical.
2. **Scaling & Neutral-Prompt Proof (Scenario 2 — Inventory & Order Ledger):** To confirm zero prompt creep from Scenario 1 `R4`/`R5` hints, Scenario 2 scales to an ~8.3 KB / 8-section spec and ~160+ LOC shared `ledger.py` (`PricingEngine.price_order` plus untouched helpers) using strictly neutral prompts (`neutral-control-worker` vs `neutral-canvas-worker`)—delivering **0/19 Canvas tool failures** and **-41.7% / -50.6% total prompt tokens** while Control-B Worker 3 neared the 16k limit (`14,329` peak context).
3. **Runtime & View-Parity Note (`0.6.2`):** `S1`, `S2` baselines, and `M1`–`M5` ran against cached `0.5.0`, while `M6` ran on the live reloaded Antigravity IDE `0.6.2` MCP server (`isolated: true` virtual-scope folding + `returnFold: false` compact edit receipts). On `0.6.2`, clean `W2` (`PricingEngine.price_order`, 0 fails in both) reached single-file vs multi-file parity within **14 peak tokens** (`8,530` single vs `8,516` multi, `4` turns each, `29,512` vs `29,493` prompt tokens). `0.5.1`–`0.6.2` hardening is verified deterministically via `shootout.py replay` (`16/16`), `ledger_harness.py selftest` (`7/7`), and `Sub0Canvas` CTest `test_sub0canvas_mcp` (`11/11`).

## Shootout Tables (`shootout.py summary --format full`)

**Scenario 1 Provenance:** model `gemini-3.5-flash-lite` | runners `antigravity-subagent-builtin`, `antigravity-subagent-mcp` | live MCP `0.5.0` (`0.6.2` verified in `replay` & `selftest`)

| Arm (`3 × flash_lite`, `9/9` unit tests) | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | vs Ctrl Peak | Gate |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| Control A (`multi-file`, `read_file`/`edit_file`) | 12 | 12 / 0 | 5,889 | 7,356 | 81,230 | baseline | baseline | PASS (control) |
| Control B (`single-file`, `read_file`/`edit_file`) | 12 | 12 / 0 | 5,904 | 7,571 | 83,107 | baseline | baseline | PASS (control) |
| Canvas A R0 (`multi-file`, pre-hardening) | 25 | 22 / 10 | 4,819 | 7,615 | 141,243 | +73.9% | +3.5% | PASS (pre-fix) |
| Canvas B R0 (`single-file`, pre-hardening) | 18 | 15 / 3 | 4,852 | 6,572 | 101,502 | +22.1% | -13.2% | PASS (pre-fix) |
| Canvas B R4 (`single-file`, hardened 0-fail) | 12 | 9 / 0 | 4,886 | 6,482 | 68,467 | -17.6% | -14.4% | GATE: PASS |
| Canvas A R5 (`multi-file`, hardened) | 13 | 10 / 1 | 4,883 | 6,101 | 72,190 | -11.1% | -17.1% | verify=PASS |
| Canvas B R5 (`single-file`, hardened) | 13 | 10 / 1 | 4,886 | 6,405 | 74,570 | -10.3% | -15.4% | verify=PASS |

### Scenario 2 — Inventory & Order Ledger (~8.3 KB spec, ~160+ LOC, neutral prompts)

**Scenario 2 Provenance:** model `gemini-3.5-flash-lite` | runners `antigravity-subagent-builtin`, `antigravity-subagent-mcp` | live MCP `0.5.0` (`0.6.2` verified in `replay` & `selftest`)

| Arm (`3 × flash_lite`, `7/7` unit tests) | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | vs Ctrl Peak | Outcome |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| Control A (`multi-file`, `read_file`/`edit_file`) | 14 | 12 / 0 | 5,904 | 10,474 | 123,839 | baseline | baseline | PASS |
| Control B (`single-file`, `read_file`/`edit_file`) | 18 | 15 / 0 | 5,898 | 14,329 | 195,730 | baseline | baseline | PASS |
| Canvas A (`multi-file`, `canvas_fold`+`edit_section`) | 12 | 9 / 0 | 4,840 | 7,146 | 72,147 | -41.7% | -31.8% | PASS |
| Canvas B (`single-file`, `canvas_fold`+`edit_section`) | 13 | 10 / 0 | 4,844 | 11,266 | 96,685 | -50.6% | -21.4% | PASS |

### Scenario 2 Multi-Action & View-Parity Iteration (`M1` -> Latest)

**Multi-Action Provenance:** model `gemini-3.5-flash-lite` | runners `antigravity-subagent-builtin`, `antigravity-subagent-mcp` | live MCP `0.5.0`, `0.6.2` (`0.6.2` verified in `replay` & `selftest`)

| Arm (`3 × flash_lite`, `7/7` unit tests) | Profile / MCP | Turns | Calls / Fails | Peak Ctx | Prompt Tok (sum) | vs Ctrl | vs Canvas Base | Outcome |
|---|---|---:|---:|---:|---:|---:|---:|---|
| Control B (minimal control baseline) | `neutral-control` / `none` | 18 | 15 / 0 | 14,329 | 195,730 | baseline | +102.4% | PASS |
| Canvas B Baseline (`S2-Canvas-B`) | `neutral-canvas` / `0.5.0` | 13 | 10 / 0 | 11,266 | 96,685 | -50.6% | baseline | PASS |
| M1 (`S2-Canvas-B-M1`) | `multi-action-v1` / `0.5.0` | 12 | 9 / 0 | 9,042 | 84,354 | -56.9% | -12.8% | PASS |
| M2 (`S2-Canvas-B-M2`) | `multi-action-v2-budget5k` / `0.5.0` | 18 | 15 / 6 | 9,406 | 124,987 | -36.1% | +29.3% | PASS |
| M3 (`S2-Canvas-B-M3`) | `multi-action-v3-py-dsl` / `0.5.0` | 13 | 10 / 1 | 8,532 | 90,059 | -54.0% | -6.9% | PASS |
| M4 (`S2-Canvas-B-M4`) | `multi-action-v4-py-no-f11` / `0.5.0` | 14 | 11 / 2 | 8,576 | 96,426 | -50.7% | -0.3% | PASS |
| M5 (`S2-Canvas-B-M5`) | `multi-action-v5-budget3200` / `0.5.0` | 17 | 14 / 5 | 10,359 | 122,824 | -37.2% | +27.0% | FAIL |
| M6 (`S2-Canvas-B-M6`) | `multi-action-v6-isolated-062` / `0.6.2` | 13 | 10 / 1 | 9,494 | 96,499 | -50.7% | -0.2% | PASS |
| M6 (`S2-Canvas-A-M6`) | `multi-action-v6-isolated-062` / `0.6.2` | 14 | 11 / 2 | 8,766 | 102,789 | -17.0% | +42.5% | FAIL |

*(In `M5`, `W1` at `budget=3200` finished in `4` turns / `0` fails / `7,255` peak ctx / `25,309` prompt tokens while `W2` hit `F02`/`F03` on cached `0.5.0` and `W3` omitted the `EMPTY_ORDER` checksum. In `M6` on live `0.6.2`, `isolated: true` + `returnFold: false` brought clean `W2` single-file vs multi-file parity to `8,530` vs `8,516` peak ctx and `29,512` vs `29,493` prompt tokens; `M6-B` passed `7/7` cleanly, while `M6-A` reached `6/7` because `W3` emitted literal `"\\n"` inside `lines[]` in `stage_manifest.py`, and `W1` hit `F03`/`F18` when omitting `workspaceRoot` before passing an absolute path.)*

### Full Scenario 1 Round-by-Round Progression (`R0` -> Latest)

| Round / Arm (`3 × flash_lite`) | Verify | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | Gate |
|---|---|---:|---:|---:|---:|---:|---:|---|
| Control A (`read_file`/`edit_file`) | PASS | 12 | 12 / 0 | 5,889 | 7,356 | 81,230 | baseline | control |
| Control B (`read_file`/`edit_file`) | PASS | 12 | 12 / 0 | 5,904 | 7,571 | 83,107 | baseline | control |
| R0 / Canvas A (`multi-file`) | PASS | 25 | 22 / 10 | 4,819 | 7,615 | 141,243 | +73.9% | ITERATE |
| R0 / Canvas B (`single-file`) | PASS | 18 | 15 / 3 | 4,852 | 6,572 | 101,502 | +22.1% | ITERATE |
| R1 / Canvas-A-R1 | PASS | 13 | 10 / 1 | 4,794 | 6,107 | 70,375 | -13.4% | ITERATE |
| R1 / Canvas-B-R1 | PASS | 14 | 11 / 2 | 4,801 | 6,294 | 78,601 | -5.4% | ITERATE |
| R2 / Canvas-A-R2 | PASS | 13 | 10 / 1 | 4,861 | 6,104 | 72,073 | -11.3% | ITERATE |
| R2 / Canvas-B-R2 | PASS | 15 | 12 / 3 | 4,864 | 6,765 | 87,513 | +5.3% | ITERATE |
| R3 / Canvas-A-R3 | PASS | 13 | 10 / 1 | 4,865 | 6,087 | 72,082 | -11.3% | ITERATE |
| R3 / Canvas-B-R3 | PASS | 13 | 10 / 1 | 4,868 | 6,382 | 74,361 | -10.5% | ITERATE |
| R4 / Canvas-A-R4 | PASS | 14 | 11 / 0 | 4,885 | 7,223 | 82,405 | +1.4% | ITERATE |
| R4 / Canvas-B-R4 | PASS | 12 | 9 / 0 | 4,886 | 6,482 | 68,467 | -17.6% | PASS |
| R5 / Canvas-A-R5 | PASS | 13 | 10 / 1 | 4,883 | 6,101 | 72,190 | -11.1% | ITERATE |
| R5 / Canvas-B-R5 | PASS | 13 | 10 / 1 | 4,886 | 6,405 | 74,570 | -10.3% | ITERATE |

### Model × Runner Compatibility & Follow-Up Matrix

| Model (`Class`) | Runner | MCP / Ext Version | Scenarios | Status | Calls / Fails | Peak Ctx | Notes |
|---|---|---|---|---|---|---|---|
| `gemini-3.5-flash-lite` (`cloud-flash-lite`) | `antigravity-subagent-builtin` | `none` | S1-pipeline, S2-order-ledger | verified-control | 24 / 0 (S1), 27 / 0 (S2) | 7,356-7,571 (S1), 10,474-14,329 (S2) | Baseline read_file/edit_file arms; S2 Control-B-W3 approached 16k limit (14,329). |
| `gemini-3.5-flash-lite` (`cloud-flash-lite`) | `antigravity-subagent-mcp` | `0.5.0, 0.6.2 (live) / 0.6.2 (replay & selftest)` | S1-pipeline, S2-order-ledger | verified-pass | 0 fails (B-R4, A-R4, S2 19/0, M1 9/0); M6-B 10/1 PASS | 6,101-6,482 (S1), 7,146-11,266 (S2), 8,530-9,494 (M6) | -41.7% / -50.6% S2 prompt tokens vs Control (M1 -56.9%); live 0.6.2 isolated=true + returnFold=false brought clean W2 single-file/multi-file parity within 14 peak tokens (8,530 vs 8,516); M6-A W3 emitted \\n in lines[] (6/7). |
| `local-27b-35b-haiku-class` (`local-27b-35b`) | `sub0squad-native-harness` | `native-bridge / 0.6.2+` | S1-pipeline, S2-order-ledger | queued-follow-up | pending | pending | Requires host with local runtime on port 8092 (e.g. Qwen/Basalt 27B-35B); unavailable on 2026-12-11 dev host. |
| `local-or-cloud-models` (`variable`) | `vscode-vsix` | `0.1.0-alpha.1 + 0.6.2` | S1-pipeline, S2-order-ledger | queued-follow-up | pending | pending | Run S1/S2 via Sub0Canvas VS Code VSIX extension to test non-Antigravity local and cloud IDE runners. |
| `local-9b-14b-small` (`local-9b-14b`) | `sub0squad-native-harness` | `native-bridge / 0.6.2+` | S1-pipeline | queued-follow-up | pending | pending | Measure minimum viable local model size/version before schema-alias or indentation failures rise. |
| `multi-model-suite` (`cloud + local`) | `antigravity-mcp + vscode-vsix + sub0squad` | `0.6.2+` | S3+ (multi-module) | queued-follow-up | pending | pending | Larger multi-module projects where Control exceeds 16k ctx and Canvas zoom/claims are load-bearing. |

## Visual Shootout Charts (`shootout.py charts --format full`)

```mermaid
xychart-beta
    title "Scenario 2 Total Prompt Tokens (k, 3 x gemini-3.5-flash-lite)"
    x-axis ["Ctrl A (Multi)", "Ctrl B (Single)", "Canvas A (Multi)", "Canvas B (Single)"]
    y-axis "Prompt Tokens (k)" 0 --> 200
    bar [123.8, 195.7, 72.1, 96.7]
```

```mermaid
xychart-beta
    title "Scenario 2 Peak Context vs 16k Cap (k: bars = Peak, line = 16k Cap)"
    x-axis ["Ctrl A (Multi)", "Ctrl B (Single)", "Canvas A (Multi)", "Canvas B (Single)"]
    y-axis "Peak Context (k)" 0 --> 18
    bar [10.5, 14.3, 7.1, 11.3]
    line [16.0, 16.0, 16.0, 16.0]
```

```mermaid
xychart-beta
    title "Scenario 1 Prompt Tokens R0-R5 (k: bars = Canvas A, line = Canvas B; Ctrl ~81-83k)"
    x-axis ["R0", "R1", "R2", "R3", "R4", "R5"]
    y-axis "Prompt Tokens (k)" 0 --> 160
    bar [141.2, 70.4, 72.1, 72.1, 82.4, 72.2]
    line [101.5, 78.6, 87.5, 74.4, 68.5, 74.6]
```

```mermaid
xychart-beta
    title "Scenario 1 Failed MCP Calls R0-R5 (bars = Canvas A, line = Canvas B)"
    x-axis ["R0", "R1", "R2", "R3", "R4", "R5"]
    y-axis "Failed Calls (3 workers)" 0 --> 12
    bar [10, 1, 1, 1, 0, 1]
    line [3, 2, 3, 1, 0, 1]
```

```mermaid
xychart-beta
    title "S2 Single-File Multi-Action Prompt Tokens (k: bars) & Turns (line)"
    x-axis ["Ctrl B", "Canvas B", "M1", "M2", "M3", "M4", "M5", "M6"]
    y-axis "Prompt Tokens (k)" 0 --> 200
    bar [195.7, 96.7, 84.4, 125.0, 90.1, 96.4, 122.8, 96.5]
    line [18, 13, 12, 18, 13, 14, 17, 13]
```
