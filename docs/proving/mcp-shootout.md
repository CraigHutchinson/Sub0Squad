# Sub0Canvas MCP & Multi-Agent Shootout Evidence

For the separately measured first Codex Terra Low pair, including its higher
Canvas token use and reproduction command, see [Codex Terra Low proof](codex-terra-low-proof.md).

**Baseline vs. Current** metrics, visual plots, and compatibility matrix comparing Sub0Canvas folded/section-edit views against standard whole-file reading/editing across concurrent multi-agent sandboxes.

- **Historical rounds (`R0`–`R5`, `M1`–`M7`) & full failure analysis (`F01`–`F19`):** [mcp-shootout-history.md](mcp-shootout-history.md)
- **Active follow-ups:** [../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md) and [../sessions/canvas-multi-action-and-dogfood.md](../sessions/canvas-multi-action-and-dogfood.md)

## Reproducibility & Failure Catalogue

- **Catalogue & scorer:** [../../validation/antigravity_sandbox/failure_catalogue.json](../../validation/antigravity_sandbox/failure_catalogue.json) (`schema: "sub0squad-mcp-failure-catalogue-2"`, entries `F01`–`F19`), [../../validation/antigravity_sandbox/canvas_prompts.py](../../validation/antigravity_sandbox/canvas_prompts.py) (modular cross-engine prompt/pre-fold helper), and [../../validation/antigravity_sandbox/shootout.py](../../validation/antigravity_sandbox/shootout.py).
- **Commands:**
  ```sh
  python3 validation/antigravity_sandbox/shootout.py plan                      # smoke default: S2 Canvas single-file (3w) to conserve quota
  python3 validation/antigravity_sandbox/shootout.py plan --tier full          # release gate: all 8 S1/S2 Control+Canvas arms (24w)
  python3 validation/antigravity_sandbox/multi_agent_harness.py selftest       # smoke default (--tier single-file | --tier full for CI gate)
  python3 validation/antigravity_sandbox/shootout.py replay [--filter TAG]     # 17/17 failure=>pass vectors against sub0canvas_mcp.py (a65ed8c)
  python3 validation/antigravity_sandbox/shootout.py report                    # failure catalogue summary (F01-F19)
  python3 validation/antigravity_sandbox/shootout.py summary --format current  # regenerate Baseline vs Current tables below
  python3 validation/antigravity_sandbox/shootout.py charts --format current   # regenerate Baseline vs Current Mermaid charts below
  python3 validation/antigravity_sandbox/shootout.py summary --format history  # regenerate historical progression in mcp-shootout-history.md
  python3 validation/antigravity_sandbox/shootout.py charts --format history   # regenerate historical charts in mcp-shootout-history.md
  ```
- **Deterministic release gates:** CTest `test_cli_docs` ([check_cli_docs.py](../../validation/antigravity_sandbox/check_cli_docs.py)), `test_agent_sandbox` ([harness.py](../../validation/antigravity_sandbox/harness.py)), and `test_agent_multi_sandbox` ([multi_agent_harness.py](../../validation/antigravity_sandbox/multi_agent_harness.py) + [ledger_harness.py](../../validation/antigravity_sandbox/ledger_harness.py)).

## Folded API Reference Token Budgets

Measured on [../tooling/cli-reference.md](../tooling/cli-reference.md) (`10,234 B` / `~2,558` tokens raw) via `sub0canvas_canvas`:

| Fold / Zoom View | Payload | Token Reduction vs Raw |
|---|---:|---:|
| `level: "context"` | 234 B (~58 tok) | -97.7% |
| `level: "declarations"` | 757 B (~189 tok) | -92.6% |
| `canvas_zoom` (`Engine Spec Format`) | 1,708 B (~427 tok) | -83.3% |

## Key Findings, Bias Audit & Live Failure Summary

1. **Lower Turn-1 & Peak Context:** Dropping write-tool schemas cuts Turn-1 context by ~1,050 tokens (`4,819–4,886` Canvas vs `5,889–5,904` Control). On the 43-line Scenario 1 fixture, hardened Canvas arms save **10%–18% prompt tokens** and **14%–17% peak context** with byte-identical outputs across multi-file and single-file layouts.
2. **Scaling & Neutral-Prompt Proof (Scenario 2 — Inventory & Order Ledger):** With zero prompt hints (`neutral-control` vs `neutral-canvas`) across an ~8.3 KB spec and ~160+ LOC `ledger.py`, Canvas delivered **0/19 tool failures** and **-41.7% / -50.6% total prompt tokens** (`M1` reached **-56.9%**), while Control-B Worker 3 neared the 16k cap (`14,329` peak context).
3. **Live `0.6.2` View Parity & `M7` Pre-Fold Breakthrough:** Reloaded live Antigravity MCP (`0.6.2`: `isolated: true` + `returnFold: false` default) brought clean `W2` single-file vs multi-file parity within **14 peak tokens** (`8,530` vs `8,516`, `4` turns each). Follow-up **`M7-Prefold`** used the shared [canvas_prompts.py](../../validation/antigravity_sandbox/canvas_prompts.py) helper (`Sub0Canvas a65ed8c`: `*#TARGET` cross-file isolated fold, read-only `.md` claim filter, `compact=text`, `SUB0CANVAS_WORKSPACE`, `F18` hint, `17/17` replay) to inject Turn-1 context directly, cutting S2 to **`63,194` prompt tokens (`-67.7%` vs `Control B`, `-34.6%` vs `Canvas B` baseline)** and **`7,245` max peak ctx** (`W1`: `17,495` tok / `6,068` peak; `W2`: `19,254` tok / `6,749` peak, `3` turns / `0` fails each; `W3` hit `F19` wrapper `{}` once before passing `7/7`); see [mcp-shootout-history.md](mcp-shootout-history.md#failure-analysis-f01f19-live-062-triage).

## Baseline vs. Current Tables (`shootout.py summary --format current`)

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

### Scenario 2 — Baseline vs. Current (~8.3 KB spec, ~160+ LOC, neutral prompts)

**Scenario 2 Provenance:** model `gemini-3.5-flash-lite` | runners `antigravity-subagent-builtin`, `antigravity-subagent-mcp` | live MCP `0.5.0`, `0.6.2`, `0.6.2-a65ed8c` (`0.6.2` verified in `replay` & `selftest`)

| Arm (`3 × flash_lite`, `7/7` unit tests) | Turns | Calls / Fails | Turn-1 Ctx | Peak Ctx | Prompt Tok (sum) | vs Ctrl Prompt | vs Ctrl Peak | Outcome |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| Control A (`multi-file`, `read_file`/`edit_file`) | 14 | 12 / 0 | 5,904 | 10,474 | 123,839 | baseline | baseline | PASS |
| Control B (`single-file`, `read_file`/`edit_file`) | 18 | 15 / 0 | 5,898 | 14,329 | 195,730 | baseline | baseline | PASS |
| Canvas A (`multi-file`, `0.5.0` neutral) | 12 | 9 / 0 | 4,840 | 7,146 | 72,147 | -41.7% | -31.8% | PASS |
| Canvas B (`single-file`, `0.5.0` neutral) | 13 | 10 / 0 | 4,844 | 11,266 | 96,685 | -50.6% | -21.4% | PASS |
| Canvas B Best Autonomous (`M1`, `S2-Canvas-B-M1`, `0.5.0`) | 12 | 9 / 0 | 4,926 | 9,042 | 84,354 | -56.9% | -36.9% | PASS |
| Canvas A Current (`M6`, `S2-Canvas-A-M6`, `0.6.2`) | 14 | 11 / 2 | 4,914 | 8,766 | 102,789 | -17.0% | -16.3% | FAIL |
| Canvas B Current (`M6`, `S2-Canvas-B-M6`, `0.6.2`) | 13 | 10 / 1 | 4,913 | 9,494 | 96,499 | -50.7% | -33.7% | PASS |
| Canvas B Pre-Folded (`M7`, `S2-Canvas-B-M7-Prefold`, `0.6.2-a65ed8c`) | 10 | 7 / 1 | 5,671 | 7,245 | 63,194 | -67.7% | -49.4% | PASS |

*(Round-by-round `R0`–`R5` and `M1`–`M7` history: [mcp-shootout-history.md](mcp-shootout-history.md).)*

### Model × Runner Compatibility & Follow-Up Matrix

| Model (`Class`) | Runner | MCP / Ext Version | Scenarios | Status | Calls / Fails | Peak Ctx | Notes |
|---|---|---|---|---|---|---|---|
| `gemini-3.5-flash-lite` (`cloud-flash-lite`) | `antigravity-subagent-builtin` | `none` | S1-pipeline, S2-order-ledger | verified-control | 24 / 0 (S1), 27 / 0 (S2) | 7,356-7,571 (S1), 10,474-14,329 (S2) | Baseline read_file/edit_file arms; S2 Control-B-W3 approached 16k limit (14,329). |
| `gemini-3.5-flash-lite` (`cloud-flash-lite`) | `antigravity-subagent-mcp` | `0.5.0, 0.6.2 (live) / 0.6.2 (replay & selftest)` | S1-pipeline, S2-order-ledger | verified-pass | 0 fails (B-R4, A-R4, S2 19/0, M1 9/0); M6-B 10/1 PASS; M7-Prefold 7/1 PASS | 6,101-6,482 (S1), 7,146-11,266 (S2), 8,530-9,494 (M6), 6,068-7,245 (M7) | -41.7% / -50.6% S2 prompt tokens vs Control (M1 -56.9%; M7 pre-folded -67.7% at 63,194); live 0.6.2 isolated=true + returnFold=false gave W2 14-peak-token parity (8,530 vs 8,516); a65ed8c adds compact=text, SUB0CANVAS_WORKSPACE, *#TARGET, and F18 hint (17/17 replay). |
| `local-27b-35b-haiku-class` (`local-27b-35b`) | `sub0squad-native-harness` | `native-bridge / 0.6.2+` | S1-pipeline, S2-order-ledger | queued-follow-up | pending | pending | Requires host with local runtime on port 8092 (e.g. Qwen/Basalt 27B-35B); unavailable on 2026-12-11 dev host. |
| `local-or-cloud-models` (`variable`) | `vscode-vsix` | `0.1.0-alpha.1 + 0.6.2` | S1-pipeline, S2-order-ledger | queued-follow-up | pending | pending | Run S1/S2 via Sub0Canvas VS Code VSIX extension to test non-Antigravity local and cloud IDE runners. |
| `local-9b-14b-small` (`local-9b-14b`) | `sub0squad-native-harness` | `native-bridge / 0.6.2+` | S1-pipeline | queued-follow-up | pending | pending | Measure minimum viable local model size/version before schema-alias or indentation failures rise. |
| `multi-model-suite` (`cloud + local`) | `antigravity-mcp + vscode-vsix + sub0squad` | `0.6.2+` | S3+ (multi-module) | queued-follow-up | pending | pending | Larger multi-module projects where Control exceeds 16k ctx and Canvas zoom/claims are load-bearing. |

## Visual Shootout Charts (`shootout.py charts --format current`)

*(Historical `R0`–`R5` and `M1`–`M7` progression charts: [mcp-shootout-history.md](mcp-shootout-history.md#historical-progression-charts-shootoutpy-charts---format-history).)*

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

## Claude Haiku 5.5, S2 single-file pair (2026-12-14)

Model `claude-haiku-5-5`, effort `low`, Claude Code 2.1.312, three concurrent workers per arm, Control then Canvas, fresh sandbox per pair, Sub0Canvas
`5507ce0` (`0.6.3` plus the Codex marketplace staging). Runner: [claude_ledger_shootout.py](../../validation/antigravity_sandbox/claude_ledger_shootout.py)
(same fixture, integrity checks and verifier as the Codex runner). Both arms run with no user settings, skills or auto-memory, `--strict-mcp-config`
and the same `acceptEdits` policy; Control has `Read` and `Edit` only, Canvas has no built-in tool, only `mcp__sub0canvas__*`. Every pair below passed
7/7 tests with identical manifests and no protected-file change.

| Profile (median of pairs) | Pairs | Input incl. cache | Uncached input | Output | Requests | Peak request | Cost |
|---|---:|---:|---:|---:|---:|---:|---:|
| `neutral` Canvas vs Control | 5 | +49.0% (0/5 lower) | -5.6% (4/5 lower) | +48.1% | +30.0% | +27.5% | +13.2% |
| `targeted-text` Canvas vs Control | 5 | -14.0% (5/5 lower) | -63.3% (5/5 lower) | +0.8% | 0.0% | -24.2% | -39.9% |

Median absolute figures, `neutral`: Control 86,740 input / 27,120 uncached / 3,655 output; Canvas 132,700 / 25,590 / 5,367. `targeted-text`: Control 86,880 /
27,220 / 3,823; Canvas 74,710 / 9,973 / 3,874. Control's median is 9 requests and 11.3 s per arm; the Canvas arm is 12 requests and 15.5 s
(`neutral`) or 9 requests and 11.3 s (`targeted-text`). Zero Canvas tool failures in all ten counted pairs.

What this shows: Control here is a tight baseline (`Read` and `Edit` only, one read and one edit per function, about 3 requests per worker), so Canvas cannot
save on tool schema or on re-sent context. Per worker, summed input (the Antigravity tables' own metric) is Control 29k, Canvas `neutral` 44k, Canvas `targeted-text`
25k; the Antigravity S2 single-file arms were Control about 65k (about 6 turns, context growing to 14k and re-sent each turn) and Canvas about 32k. The Canvas arms
are close across the two runners; the Controls are not. So the Antigravity saving is mostly a weak Control, not folding savings that fail to transfer (inferred
from the tables; Gemini's Control transcripts were not read). Two further offline findings from the saved streams: the current MCP schema is 5 tools, about 2.1k
tokens, against 4 tools and about 1.3k tokens at `0.5.x`, resent on every request; and under `neutral` workers call `canvas_fold` and then `canvas_zoom` about
twice more, one extra request per worker, while tool-result size is no larger than Control's file reads (13.6k vs 14.9k characters). `targeted-text` removes the
zoom and shrinks results to 2.3k characters, which is why it wins. On a 160-line fixture the measurement is therefore tooling overhead against a tight baseline,
not the folding saving.

Limits: one model, one effort, one scenario (the ~160 LOC ledger, below the size where Control nears a context cap), five pairs per profile, so
medians and win counts, not a failure rate. Provider-side model identity is not attested. A first neutral pair was discarded: the Canvas CLI could not start under the
MCP server's default `PATH` (Windows exit `0xC0000139`, the MSYS2 runtime DLLs not first), which failed every fold, zoom and info call; the runner now takes
`--runtime-dir`. Raw prompts, streams and per-worker results are retained locally outside this repository (`shootout-runs/haiku55-*`).

Repeat (from the Sub0Squad root, Windows paths as an example):

```sh
python validation/antigravity_sandbox/claude_ledger_shootout.py run --out D:/shootout-runs/new-run \
  --model claude-haiku-5-5 --effort low --canvas-profile targeted-text \
  --mcp-script D:/Sub0Canvas/antigravity/bin/sub0canvas_mcp.py \
  --canvas-exe D:/Sub0Canvas/build/default/sub0canvas.exe --runtime-dir C:/msys64/ucrt64/bin
```

## Frontier axes

A token delta alone hides which axis moved. Each result in this document is a point in the space below, and a claim ("Canvas saves N%") holds only at the
point it was measured. Report the point, and call Canvas ahead only where it is not dominated on the axes the reader cares about.

| Axis | Values seen so far | Why it moves the result |
|---|---|---|
| Foldable headroom (code the worker need not read) | S2 about 160 lines; S3 `scale` 1 to 16 is 4.5k to 63k tokens, 21x to 292x the minimum read | A fold saves only what a worker would otherwise read. On S2 there is little. |
| Control strength | Gemini Control: about 6 turns per worker, context re-sent to 14k; Haiku Control: about 3 requests, `Read` and `Edit` only | The Antigravity saving is mostly a weak Control. A tight Control leaves tooling overhead to measure. |
| Tool surface | MCP schema 4 tools, about 1.3k tokens (`0.5.x`); 5 tools, about 2.1k tokens (`0.6.x`); built-in write-tool schemas on Antigravity | Resent on every request: a fixed cost per request, or a saving if Canvas replaces larger built-ins. |
| Prompt profile | `neutral`, `targeted-text`, `prefold` | Decides zoom round trips and result size (neutral: extra `canvas_zoom` calls; targeted: one fold, one edit). |
| Model tier and effort | `gemini-3.5-flash-lite`, Codex Terra low, Claude Haiku 5.5 low; local 27B and 9B queued | Weaker models explore more, so waste in Control and in Canvas both grow. |
| Runner and host | Antigravity subagents, Codex CLI, Claude Code | System-prompt floor, caching, approval reviews and schema delivery differ. |
| Metric | input including cache, uncached input, output, requests, peak request, cost, wall time | They can disagree: Haiku `targeted-text` is -14% input including cache but -63% uncached and -40% cost. |
| Correctness and safety | pass count, manifest or oracle parity, unrelated-byte preservation, tool failures | A cheaper run that breaks other bytes is not a win. |
| Concurrency | three workers, one module or several | Contention and claim handling only show when workers share a file. |

Points so far: S2 on Antigravity (weak Control, small schema, `0.5.0`) -42% to -51%; S2 on Codex Terra low (neutral) +106% input; S2 on Haiku 5.5 low
(tight Control) +49% neutral and -14% `targeted-text`. They are not one curve: runner, Control strength and schema size all differ between them. The next
points should vary one axis at a time from the Haiku 5.5 baseline, starting with foldable headroom (S3 below), then tool surface, then model tier.

## S3: a synthetic codebase that scales

[scale_scenario.py](../../validation/antigravity_sandbox/scale_scenario.py) generates a Python library whose size is one parameter, `scale`: `4 * scale` modules
of ten helpers each, plus a `design.md` indexing them. The assigned work is constant: three workers each implement one function that composes four helpers living
in other modules, so a worker must locate the helpers by name through the design index and the tree. The generator, sandbox, verdict and reference solution are
byte-deterministic from `(scale, seed, layout)` and need no model, runner or host; `layout` is `spread` (three modules) or `shared` (one module, the concurrency
shape). Verification runs a hidden-style oracle over a grid and checks that everything outside the assigned definitions is byte-identical, with no stray file.

| `scale` | Modules | Code lines | Total tokens (approx.) | Minimum read per worker | Headroom |
|---:|---:|---:|---:|---:|---:|
| 1 | 4 | 387 | 4.5k | 0.9 KB | 21x |
| 2 | 8 | 759 | 8.4k | 0.9 KB | 39x |
| 4 | 16 | 1,503 | 16.2k | 0.9 KB | 76x |
| 8 | 32 | 2,991 | 31.8k | 0.9 KB | 149x |
| 16 | 64 | 5,967 | 63.0k | 0.9 KB | 292x |

`scale` 4 is about the 16k context cap of the Antigravity arms, so Control has to navigate rather than read everything. The minimum read is the target stub, its
design entry and the signatures of the helpers it calls; real workers read more, and the gap to it is the saving a fold can claim. Model-free checks:

```sh
python3 validation/antigravity_sandbox/scale_scenario.py selftest
python3 validation/antigravity_sandbox/scale_scenario.py describe --scale 4
python3 validation/antigravity_sandbox/test_claude_ledger_shootout.py
```

A live pair (hosted model, needs an explicit owner request per run) uses the Claude runner:
`claude_ledger_shootout.py run --scenario scale --scale 4 --layout spread ...`. In S3 Control gets `Read`, `Edit`, `Grep` and `Glob` by default (`--control-tools`), because a Control that cannot search cannot navigate the tree and the comparison would be void. No S3 pair has been run.

## M5 calculator connectivity check (2026-12-14)

The owner approved one synthetic Codex call. The installed CLI was 0.177.4.
The catalog describes Luna as a lightweight option without publishing model
sizes. The requested model was `gpt-6-luna` with low reasoning effort.
The worker ran under `cli-agent --supervise` with a 60-second limit in an
empty temporary directory. Codex ran ephemeral and read-only with user
configuration ignored, apps, plugins, web search and shell execution disabled.
The prompt contained only an arithmetic task and response instructions.

| Check | Observed |
|---|---|
| Expression | `(17 + 25) * 3 - 6` |
| Exact integer answer | `120` |
| Worker events | One assistant message, zero tool events, one completed turn |
| Native usage | 10,782 input tokens including 7,168 cached, 5 output, 0 reasoning |
| Supervisor wall time | 4,251 ms |
| Reviewer tokens and cost | Unknown |

This verifies CLI connectivity and outcome parsing. The single call did not
exercise MCP, a second vendor, the daemon, provider failover or run coverage.
The approval is spent. Any additional hosted run needs separate approval.
