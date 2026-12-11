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
- **Token Usage Comparison — Canvas vs Normal Harness Control (`3 × flash_lite`, `multi_agent_harness.py`, 9/9 PASS in all 4 arms):**
  - *Canvas arms (`section-worker`, `EnableWriteTools=false`, MCP `sub0canvas_canvas` enabled)* vs *Control arms (`control-worker`, `EnableWriteTools=true`, standard `read_file`/`edit_file`)*:

| Arm (3× `flash_lite`) | Turns (tot) | Calls / Fails | Turn-1 Ctx (avg) | Peak Ctx (max) | Ctx Growth (max) | Prompt Tok (sum) | Uncached In (sum) | Cache Read (sum) | Out Tok (sum) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **Canvas A (`multi-file`, raw)** | 25 | 22 / 10 | 4,819 | 7,615 | +2,790 | 141,243 | 89,153 | 52,090 | 2,504 |
| *— Canvas A clean worker (`W2`, 0 fails)* | *5* | *4 / 0* | *4,813* | *5,972* | *+1,159* | *27,198* | *19,147* | *8,051* | *568* |
| **Canvas B (`single-file`, pre-`a5e61d8`)** | 18 | 15 / 3 | 4,852 | **6,572** | +1,721 | 101,502 | 59,252 | 42,250 | 1,993 |
| **Control A (`multi-file`, `read_file`/`edit_file`)** | 12 | 12 / 0 | 5,889 | 7,356 | +1,467 | **81,230** | **44,925** | 36,305 | 1,473 |
| **Control B (`single-file`, `read_file`/`edit_file`)** | 12 | 12 / 0 | 5,904 | 7,571 | +1,666 | 83,107 | 46,786 | 36,321 | **1,378** |

  - **Key takeaways:**
    1. **Lower Turn-1 & Peak Context with Canvas:** Dropping write-tool schemas cuts Turn-1 baseline context by **~1,050 tokens** (`4,819–4,852` vs `5,889–5,904`), keeping **Canvas B Peak Context (`6,333–6,572`, 14% below Control B's `7,571`)** well below Control even with 1 Turn-1 `"file#target"` retry.
    2. **Multi-file vs Single-file parity holds in both, but Canvas eliminates retry overhead once fixed:** `Canvas-A W2` (`0` fails, 5 turns, `27,198` prompt tok, `5,972` peak ctx) matches clean single-worker Control (`27,107` prompt tok, `7,294` peak ctx) while staying **1,322 peak tokens lighter**. Pre-fix `Canvas A W1` burned 9 retries omitting `workspaceRoot` (`81,796` prompt tok alone), and all 3 `Canvas B` workers spent 1 retry each on `"file#target"` without `file` (fixed in `Sub0Canvas` `a5e61d8`).
    3. **Scaling difference beyond the 43-line fixture:** On `multi_fixture` (`spec.md` 1,977 B, `pipeline.py` stub ~25 lines), full-file `read_file` cost only ~250 extra tokens per file (`+1,405`–`1,666` growth vs `+1,159` Canvas clean); on larger files (e.g., `cli-reference.md` 10,234 B), `canvas_fold`+`canvas_zoom` drops per-read payload from ~2,558 tok to ~485 tok (~81% reduction) and adds active-claim encroachment guards + AST syntax validation absent from `edit_file`.
- **Open VSX Alpha Package (`Sub0Canvas/vscode-extension/`):** `0.1.0-alpha.1` (`publisher: craighutchinson`, MIT, commands `foldActiveFile`/`foldFolder`/`checkCli`, canonical brand assets in `Sub0Canvas/docs/branding/` (`banner.webp`, `icon.png`, `logo.png`) mirrored in `vscode-extension/images/`, `test_manifest.py` **passing** via CTest `test_openvsx_manifest`, publish guide at `Sub0Canvas/vscode-extension/PUBLISH_OPENVSX.md` for https://open-vsx.org/publish).
- **Codified release-gate CTests (`Sub0Squad/CMakeLists.txt`, `cmake/TestTiers.cmake`):** `test_cli_docs` (`smoke`/`structure`: verifies all 32 `src/sub0squad.cpp` subcommands in `docs/tooling/cli-reference.md` and 0 broken markdown links via `validation/antigravity_sandbox/check_cli_docs.py`), `test_agent_sandbox` (`full`/`agents`: `harness.py selftest`), and `test_agent_multi_sandbox` (`full`/`agents`: `multi_agent_harness.py selftest` including `shootout.py replay`).
- **Codified Failure => Pass Catalogue & Iterative Shootout (`failure_catalogue.json`, `shootout.py`):**
  - `validation/antigravity_sandbox/failure_catalogue.json` (`F01`–`F13`) catalogues empirical `flash_lite` tool-call failures plus `0.5.3` server hardening (`_ARG_ALIASES` + nested `Arguments` unwrap, `Class.method` auto-indent & unambiguous method lookup).
  - `shootout.py replay` deterministically exercises all codified `failure => pass` and actionable-error vectors against `sub0canvas_mcp.py` (`0.5.3`, `REPLAY OK: 12/12`); `ledger_harness.py selftest` proves Scenario 2 concurrency + `Class.method` auto-indent; `shootout.py summary [--format headline|full] [--out FILE]` renders the Markdown tables below directly from `failure_catalogue.json`.
  - **Bias Audit & Scenario 2 (`Inventory & Order Ledger`, `ledger_harness.py`):**
    - Scenario 1 iterations `R4`/`R5` added single-quote and lowercase-key hints after observing `flash_lite` failures on `spec.md`/`pipeline.py`. To confirm no scenario-specific creep, Scenario 2 uses a larger, unrelated codebase (~8.3 KB / 8-section `design.md`, ~160+ LOC shared `ledger.py` with `Class.method` `PricingEngine.price_order` and untouched helpers) with strictly neutral, scenario-agnostic worker definitions (`neutral-control-worker` vs `neutral-canvas-worker`) — achieving **0/19 Canvas tool failures** and **-41.7% / -50.6% prompt-token reduction** vs Control (`Control-B-W3` neared the 16k limit at `14,329` peak context). *(Note: live IDE MCP server ran cached `0.5.0` during live runs, while `0.5.1`–`0.5.3` are verified via `test_sub0canvas_mcp`, `shootout.py replay`, and `ledger_harness.py selftest`.)*
  - **Generated Shootout Summary (`shootout.py summary --format full`):**

**Scenario 1 Provenance:** model `gemini-3.5-flash-lite` | runners `antigravity-subagent-builtin`, `antigravity-subagent-mcp` | live MCP `0.5.0` (`0.5.3` verified in `replay` & `selftest`)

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

**Scenario 2 Provenance:** model `gemini-3.5-flash-lite` | runners `antigravity-subagent-builtin`, `antigravity-subagent-mcp` | live MCP `0.5.0` (`0.5.3` verified in `replay` & `selftest`)

| Arm (`3 × flash_lite`, `7/7` unit tests) | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | vs Ctrl Peak | Outcome |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| Control A (`multi-file`, `read_file`/`edit_file`) | 14 | 12 / 0 | 5,904 | 10,474 | 123,839 | baseline | baseline | PASS |
| Control B (`single-file`, `read_file`/`edit_file`) | 18 | 15 / 0 | 5,898 | 14,329 | 195,730 | baseline | baseline | PASS |
| Canvas A (`multi-file`, `canvas_fold`+`edit_section`) | 12 | 9 / 0 | 4,840 | 7,146 | 72,147 | -41.7% | -31.8% | PASS |
| Canvas B (`single-file`, `canvas_fold`+`edit_section`) | 13 | 10 / 0 | 4,844 | 11,266 | 96,685 | -50.6% | -21.4% | PASS |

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
| `gemini-3.5-flash-lite` (`cloud-flash-lite`) | `antigravity-subagent-mcp` | `0.5.0 (live) / 0.5.3 (replay & selftest)` | S1-pipeline, S2-order-ledger | verified-pass | 0 fails (B-R4, A-R4, S2 19/0) | 6,101-6,482 (S1), 7,146-11,266 (S2) | -41.7% / -50.6% S2 prompt tokens vs Control; IDE server refresh pending for live 0.5.3. |
| `local-27b-35b-haiku-class` (`local-27b-35b`) | `sub0squad-native-harness` | `native-bridge / 0.5.3+` | S1-pipeline, S2-order-ledger | queued-follow-up | pending | pending | Requires host with local runtime on port 8092 (e.g. Qwen/Basalt 27B-35B); unavailable on 2026-12-11 dev host. |
| `local-or-cloud-models` (`variable`) | `vscode-vsix` | `0.1.0-alpha.1 + 0.5.3` | S1-pipeline, S2-order-ledger | queued-follow-up | pending | pending | Run S1/S2 via Sub0Canvas VS Code VSIX extension to test non-Antigravity local and cloud IDE runners. |
| `local-9b-14b-small` (`local-9b-14b`) | `sub0squad-native-harness` | `native-bridge / 0.5.3+` | S1-pipeline | queued-follow-up | pending | pending | Measure minimum viable local model size/version before schema-alias or indentation failures rise. |
| `multi-model-suite` (`cloud + local`) | `antigravity-mcp + vscode-vsix + sub0squad` | `0.5.3+` | S3+ (multi-module) | queued-follow-up | pending | pending | Larger multi-module projects where Control exceeds 16k ctx and Canvas zoom/claims are load-bearing. |

### Visual Shootout Charts (`shootout.py charts --format full`)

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

## Design & Open Steps

1. **Codified platform & ergonomics (done in CTest, remaining below):**
   - Optional future extension: also cross-check `docs/tooling/tool-surface.md` ops if `tool-surface.md` changes dynamically.
   - Move `sub0canvas_mcp.py` section locking & claims onto `Sub0Canvas`'s native C++ `DocumentEditor` / `ClaimPolicy` store when the backbone lands ([many-writers-after-backbone.md](many-writers-after-backbone.md)).
2. **Worker delivery & progressive-disclosure arm (`validation/tiers/`):**
   - Expose folded API docs in `canvas_agent` / CLI roles behind an opt-in switch (`docReads` in `agent.json`/`bench`).
   - Add Arm A (flat `cli-card.md`) vs Arm B (folded `cli-reference.md` + `READ`/`canvas_zoom`) to `t0_tools.py` / `run_t0_contract.py`.
3. **Open VSX Alpha publish (owner credentials):** claim `craighutchinson` on https://open-vsx.org/publish and run `vsce package --pre-release` + `ovsx publish --pre-release` per `Sub0Canvas/vscode-extension/PUBLISH_OPENVSX.md`.
4. **Cross-runner & local-model follow-up (`vscode-vsix`, `sub0squad` native harness, port 8092):**
   - **Why model × runner tracking matters:** adherence (`0`-fail tool calls) and token profiles vary materially by model size, version, and MCP client wrapper. All empirical `R0`–`R5` and `S2` data above came from `gemini-3.5-flash-lite` via Antigravity MCP (`0.5.0` live; `0.5.3` verified in `replay` & `selftest`).
   - **Follow-up targets (queued on a host with a local model runtime on port 8092):**
     1. Refresh the live Antigravity MCP server to `0.5.3` and re-score `S1`/`S2` with `shootout.py ingest --update-catalogue` (model/runner provenance auto-recorded).
     2. Run `S1`/`S2` through the **Sub0Canvas VS Code VSIX** (`Sub0Canvas/vscode-extension/`) to compare non-Antigravity local and cloud IDE runners.
     3. Run `S1`/`S2` through the **`sub0squad` native harness** against **local 27B–35B Haiku-class** and **local 9B–14B** models (port 8092, unavailable on the 2026-12-11 dev host) + larger `S3+` multi-module scenarios; record paired seeds and 95% Wilson intervals in [../proving/experiments.md](../proving/experiments.md).

## Done Means

A 16k worker receives a ≤600-token folded API summary from Sub0Canvas, zooms and edits sections safely in parallel across physical files or virtual blocks, passes the codified-platform CTest drift guard, and has paired 27B–35B local-model tool-calling validation results recorded.
