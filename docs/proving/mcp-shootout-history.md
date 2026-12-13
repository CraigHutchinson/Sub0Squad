# Sub0Canvas Shootout History & Failure Analysis

Historical round-by-round progression (`R0`–`R5`, `M1`–`M7`) and cross-round failure analysis for [mcp-shootout.md](mcp-shootout.md) (baseline vs. current). Source catalogue: [../../validation/antigravity_sandbox/failure_catalogue.json](../../validation/antigravity_sandbox/failure_catalogue.json) (`F01`–`F19`, `22` recorded shootout arms).

## Failure Analysis (`F01`–`F19` & Live `0.6.2` Triage)

Across the `19` catalogued entries (`15` `fixed-in-server`, `1` `mitigated-in-server`, `2` `mitigated-in-prompt`, `1` `open-consider-supporting`: `F09`), failures separate cleanly into protocol/tool errors and model code-generation/spec misses:

| Failure Layer | IDs | Observed Pattern | Server / Harness Status | Next Follow-Up |
|---|---|---|---|---|
| **1. Path & `workspaceRoot` Addressing** | `F02`, `F03`, `F07`, `F18` | **#1 live MCP error on `0.6.2` (`3/3` in `M6`):** workers omitted `workspaceRoot` (defaulted to server CWD), then `M6-A W1` retried with an in-repo abs path while still omitting `workspaceRoot` (`F18`). | All fixed (`a65ed8c` adds `SUB0CANVAS_WORKSPACE` + `workspaceRoot='<parent>'` hint, `17/17` replay) | Also bind session root automatically via MCP `initialize` `roots/list` where hosts advertise root capabilities. |
| **2. Double-JSON Escaping & Embedded Escape Drift** | `F11` (+ `M6-A W3`) | Double-encoded `\"\"\"` / unescaped `\n` triggered `9` `SyntaxError` fails in `R1`–`R5`; `0.6.1`/`lines[]` eliminated `SyntaxError` MCP rejects (`0` in `M6`), though `M6-A W3` wrote literal `"\\n"` inside `lines[]` (`6/7` FAIL). | `F11` fixed (`lines[]`, `ast.parse`, `\"` recovery) | Prefer native non-stringified MCP args where host supports them; consider advisory lint on literal `"\\n"` joiners inside `lines[]`. |
| **3. Schema Discovery & Wrapper Friction** | `F01`, `F04`–`F06`, `F09`, `F10`, `F12`, `F19` | Drove `R0` (`13` fails) and stale-`0.5.0` retries (`M2` `6`, `M5` `5`); `M7-Prefold W3` (`F19`) hit wrapper `{}` fallback once before passing `7/7`. | `F04`–`F06`, `F12` fixed; `F01`/`F10`/`F19` mitigated; `F09` **open** | Lazy `.json` schema files still tempt small models to guess keys (`F09`); keep prompts showing JSON object `Arguments` cleanly. |
| **4. Turn-Budget & Structural Overhead** | `F08`, `F13`–`F17` | `R0` unbatched zooms (`F08`), nested `Class.method` indentation (`F13`), aggressive `budget=5000`/`3200` on stale `0.5.0` (`M2`/`M5`), and single-file sibling bloat + `returnFold=true` (`F17`). | All fixed (`0.5.1`–`0.6.2`, `16/16` replay) | Live `0.6.2` (`isolated=true`, `returnFold=false`) matched clean `W2` single-file vs multi-file within `14` peak tokens (`8,530` vs `8,516`). Evaluate the visibility flip-side in `S3`/`S4` ([../core/backlog.md](../core/backlog.md)). |
| **5. Model Semantic / Spec Misses (`0` MCP Fails)** | `M5 W3`, `M6-A W3` | Both `M1`–`M6` suite failures (`M5 W3` omitting `EMPTY_ORDER` checksum; `M6-A W3` emitting `"\\n"` in `lines[]`) happened with `0` MCP tool errors on `W3`. | Distinct from MCP tool health | Track semantic/spec verification (`verifyPassed`) separately from MCP tool errors (`failsSum`). |

## Historical Progression Tables (`shootout.py summary --format history`)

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

### Scenario 2 Multi-Action & View-Parity Progression (`M1` -> Latest)

**Multi-Action Provenance:** model `gemini-3.5-flash-lite` | runners `antigravity-subagent-builtin`, `antigravity-subagent-mcp` | live MCP `0.5.0`, `0.6.2`, `0.6.2-a65ed8c` (`0.6.2` verified in `replay` & `selftest`)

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
| M7 (`S2-Canvas-B-M7-Prefold`) | `prefold-v7-modular` / `0.6.2-a65ed8c` | 10 | 7 / 1 | 7,245 | 63,194 | -67.7% | -34.6% | PASS |

*(Notes: in `M5`, `W1` at `budget=3200` finished in `4` turns / `0` fails / `7,255` peak ctx / `25,309` prompt tokens while `W2` hit `F02`/`F03` on cached `0.5.0` and `W3` omitted the `EMPTY_ORDER` checksum. In `M6` on live `0.6.2`, `isolated: true` + `returnFold: false` brought clean `W2` parity within `14` peak tokens: `8,530` vs `8,516` peak ctx and `29,512` vs `29,493` prompt tokens. In `M7-Prefold`, coordinator pre-folding via `canvas_prompts.py` + `Sub0Canvas a65ed8c` cut clean workers `W1`/`W2` to `3` turns / `0` fails (`17,495` tok / `6,068` peak and `19,254` tok / `6,749` peak); `W3` hit `F19` once before passing `7/7` at `63,194` total prompt tokens.)*

## Historical Progression Charts (`shootout.py charts --format history`)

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
    x-axis ["Ctrl B", "Canvas B", "M1", "M2", "M3", "M4", "M5", "M6", "M7"]
    y-axis "Prompt Tokens (k)" 0 --> 200
    bar [195.7, 96.7, 84.4, 125.0, 90.1, 96.4, 122.8, 96.5, 63.2]
    line [18, 13, 12, 18, 13, 14, 17, 13, 10]
```
