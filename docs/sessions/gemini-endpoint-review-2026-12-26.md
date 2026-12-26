# Gemini (`agy`) Endpoint Review & Hydrogen Smoke Run (2026-12-26)

Status: open (2026-12-26). Backlog: [../core/backlog.md](../core/backlog.md). Companion: [claude-endpoint-review-2026-12-24.md](claude-endpoint-review-2026-12-24.md).

This session integrates Gemini models through the installed Antigravity CLI (`agy` 1.5.29) alongside the existing Claude and Qwen bridges, verifies zero-model integration and safety guards, runs a 3-part live bridge probe, and completes a calculator smoke run on the smallest Gemini model (`gemini-4-hydrogen-low`). Larger runs (`gemini-helium`, `gemini-4-neon`, and multi-rung `ladder-1` runs) are ready below and await the next step.

## Synced revisions (2026-12-26)

All six active repositories were fetched against `origin/main` and verified at `behind=0`:

- `Sub0Squad`: `5dace850`
- `Sub0Canvas`: `80956b6`
- `Sub0Perf`: `a45a006`
- `Sub0Pipeline`: `3d11ffe` (filemode-only working-tree noise left untouched)
- `Sub0Platform`: `c33b9ff`
- `Sub0Pub`: `e7e8fc3` (filemode-only working-tree noise left untouched)

Active processes from the ongoing Haiku proving work (`qwen_bridge.py` on port 8095, `claude_bridge.py` on port 8193, and `calc-haiku-full-6`'s `sub0squad serve` from `out/build/dev`) were left untouched. All builds and tests ran under the machine lease into `out/build/default`, and the Gemini bridge bound port `8195`.

## Model ladder review & `agy` 1.5.29 findings (P1–P5)

Available Gemini slugs reported by `agy models`:

| Base model | Slugs / thinking levels | List price (USD / 1M, in / cache read / out) | Role in ladder |
|---|---|---|---|
| `gemini-4-hydrogen` | `low`, `medium`, `high`, `xhigh` | $1.50 / $0.075 / $7.50 | Smallest / baseline smoke tier |
| `gemini-helium` | `low`, `medium`, `high`, `xhigh` | $1.50 / $0.075 / $7.50 | High-efficiency tier (Hydrogen successor) |
| `gemini-4-neon` | `low`, `medium`, `high`, `xhigh` | $3.00 / $0.15 / $15.00 | Flagship coding / reasoning tier |
| `gemini-4-carbon` | `low`, `medium`, `high` *(no `xhigh`)* | $4.00 / $0.20 / $20.00 | Heavyweight frontier tier |

Key empirical findings from live `agy` probing:

1. **Effort-suffixed slug conflict (P1):** Passing `--model gemini-4-hydrogen-medium --effort low` exits `1` (`conflicts with --effort=low`). `gemini_cli.normalize_model()` resolves `(model, effort)` to the exact `agy models` slug (`<base>-<effort>`) and omits `--effort`, clamping `xhigh`/`max` to `high` on `gemini-4-carbon` and `max` to `xhigh` on the other three models.
2. **Headless stdin/stdout protocol (P1):** `--input-format stream-json --output-format stream-json --disable-slash-commands --model <slug> --settings <file> --print-timeout <N>s` accepts one NDJSON `user` message on `stdin`, avoids argv length limits, and terminates cleanly after one turn.
3. **Tool containment & images (P2):** Text-only calls run in an empty temporary `cwd` with `toolPermission: "strict"`, `allowNonWorkspaceAccess: false`, `enableTerminalSandbox: true`, and deny rules covering `command(*)`, `write_file(*)`, `read_file(*)`, `read_url(*)`, `execute_url(*)`, and `mcp(*)`. Because `agy --input-format stream-json` accepts `text` blocks only, data-URI images are decoded into `image-1.<ext>`, ... inside the isolated `cwd`, `read_file` is left permitted under `request-review` (with `command`, `write_file`, URL, and MCP still denied), and the prompt directs the model to call `read_file` first. Remote or non-data-URI images are refused with HTTP 400 before charging.
4. **Usage accounting & caching (P4):** In `agy` `result.usage`, `input_tokens` is fresh uncached input only, `cache_read_tokens` is cached input, and `output_tokens` already includes `thinking_tokens`. Gemini implicit caching has no separate cache-write fee (`cacheWrite = 0`). Total OpenAI `prompt_tokens = input_tokens + cache_read_tokens`. Each call carries ~13.5k tokens of `agy` built-in tool/system preamble.
5. **Quota & provider faults (P3):** `RESOURCE_EXHAUSTED` and `"five hour limit"` / `"weekly limit"` messages classify as `quota_exhausted` in both `src/failure_class.cpp` and `validation/engines/gemini_cli.py`, pausing cleanly via HTTP 402 rather than burning task attempts.
6. **Off-machine safety & budget (P5):** `EngineProfile::leavesMachine()` returns `true` for `gemini*` models even on loopback bridges or `cli-adapter` profiles without `offmachine=1`. `gemini_bridge.py` requires `--send-off-machine`, `--cap`, and `--max-calls`, refuses `Origin` headers and non-loopback `Host` names with HTTP 403, charges the budget before responding, and never writes prompt text to `calls.jsonl`.
7. **Transient conversation cleanup:** Each `agy` call creates ~544 KB of saved conversation state. The bridge deletes it best-effort via `agy conversations clean --yes <conversation_id>` in `finally` unless `--keep-conversations` is set.

## Changes landed (working tree, unpushed)

- **C++23 & tests:**
  - [engine.hpp](../../include/sub0squad/engine.hpp), [engine.cpp](../../src/engine.cpp): treat `model.starts_with("gemini")` as off-machine in `EngineProfile::leavesMachine()`.
  - [failure_class.cpp](../../src/failure_class.cpp): classify `resource_exhausted` and `"five hour limit"` as `FailureClass::quotaExhausted` in `spentLimit()`, `classifyProviderError()`, and `providerStop()`.
  - [test_plan.cpp](../../tests/test_plan.cpp), [test_failure_class.cpp](../../tests/test_failure_class.cpp), [test_engine_ladder.cpp](../../tests/test_engine_ladder.cpp): coverage for Gemini off-machine detection, Gemini quota fault classification, and a multi-rung `hydrogen -> helium -> neon` `ladder-1` configuration.
- **Pricing, bridge, adapter & tests:**
  - [prices.json](../../validation/engines/prices.json), [prices.py](../../validation/engines/prices.py): added Gemini 4 Hydrogen, Helium, Neon, and Carbon list prices (`checked: 2026-12-26`) and effort-suffix fallback lookup.
  - [gemini_cli.py](../../validation/engines/gemini_cli.py), [gemini_bridge.py](../../validation/engines/gemini_bridge.py), [test_gemini_bridge.py](../../validation/engines/test_gemini_bridge.py): loopback OpenAI-compatible bridge over headless `agy` sharing `bridge_core.py`, plus 19 zero-model unittest cases registered as `test_gemini_bridge` in [CMakeLists.txt](../../CMakeLists.txt) and [TestTiers.cmake](../../cmake/TestTiers.cmake).
  - [squad_adapter.py](../../validation/antigravity_sandbox/squad_adapter.py): added `gemini` bridge route (`SUB0SQUAD_GEMINI_BRIDGE`, default `http://127.0.0.1:8195/v1`), `ask_gemini()`, and `need-tool` system extra.

## Zero-model verification

- `PATH="/snap/bin:$PATH" bash scripts/verify.sh --build-dir out/build/default quick`: **passed** (smoke tier, 90.89 s; `out/build/default` was rebuilt cleanly with Ninja after clearing a stale 2026-12-11 Unix Makefiles cache).
- Targeted full-tier suite (`build_current`, `layering`, `test_gemini_bridge`, `test_claude_bridge`, `test_qwen_smoke`, `test_run_kpis`, `test_engine_ladder`, `test_ladder_failover`, `test_failure_class`, `test_plan`, `test_cli_backend`, `test_cli_docs`, `test_topic`): **13/13 passed** (`14.51 s`), including `test_gemini_bridge` (19 tests, 6.19 s) and `test_claude_bridge` (24 tests, 7.03 s).

## Live bridge probe (port 8195, `gemini-4-hydrogen-low`)

- Status endpoints `/health`, `/props`, `/slots`, `/ready`: all HTTP 200 with expected schema.
- Probe 1 (simple text): `"OK\n"`, `prompt_tokens: 13,586`, `completion_tokens: 29`, `cached_tokens: 0`, notional list `US$0.0206`.
- Probe 2A / 2B (repeated ~4,640-char system prefix across two separate `agy` processes): `"A\n"` / `"B\n"`, `prompt_tokens: 14,554` / `14,550`, `cached_tokens: 0` on both. Across separate single-turn `agy` processes, implicit prefix caching did not hit; within multi-step conversations (Probe 3 and visual reviewer calls), it did hit.
- Probe 3 (16×16 red PNG data URI): `"red\n"`, `prompt_tokens: 28,565`, `cached_tokens: 11,370`, `completion_tokens: 150`, notional list `US$0.0278`.
- Conversation cleanup: `agy conversations list` showed only the 2 pre-existing 2026-12-11 entries afterwards (all 4 probe conversations removed).

## Smoke run: `calc-gemini-hydrogen-1` vs `calc-haiku-14`

Both runs used `docs/proving/element-runs/request-calculator-tiny.txt` with `--process full-polish --scope asked --max-tokens 16000 --repair-turns 2 --harness-diagnostics`.

| Metric | `calc-haiku-14` (`claude-haiku-5-5`) | `calc-gemini-hydrogen-1` (`gemini-4-hydrogen-low`) |
|---|---|---|
| Workflow outcome | `succeeded` | `succeeded` (2 m 47 s) |
| Items accepted / first pass / passes | 6 / 5 / 7 | **4 / 4 / 4** |
| Rework share | 0.143 | **0.0** |
| Bridge calls (worker + chat) | 37 (7 + 30) | **19 (4 + 15)** |
| Input tokens (incl. `agy` preamble) | 453,762 | 458,196 *(~256k `agy` preamble)* |
| Output tokens (incl. thinking) | 89,597 | **21,620** |
| Cache read share | 28%–29% | 0% worker / 23% chat |
| Notional list USD *(subscription quota)* | US$0.1109 | US$0.7218 |
| Cut-offs / refusals / replays | 0 / 0 / 0 | 0 / 0 / 0 |
| Blind failures | 0 | 0 |
| Review findings registered / declined | 9 / 0 | 0 / 0 |
| Harness diagnostics | 3 report(s) in 3 group(s) | **0 report(s) in 0 group(s)** |
| `project check-record w-000001` | — | `the run's files and its record agree` |

Product verification (`out/proving/e2e/calc-gemini-hydrogen-1/sandbox/validation-report.md`):
- 13/13 tests passed (5 `app.arithmetic`, 4 `app.ui`, plus `sys-e2e-r1.test.mjs`).
- Chrome drive (`standalone.html`, `drive: errors: 0`) passed all 4 journeys (`render-controls`, `arithmetic-operations`, `divide-by-zero`, `empty-input-safe`).
- All 4 visual reviewer calls returned `VISUAL_VERDICT: pass`, and `product/drive.png` rendered a clean calculator layout.
- All 23 transient `agy` conversations (4 probes + 19 run calls) were automatically deleted.
- Quota usage (`agy usage`): before probes + smoke run = Weekly 99%, Five Hour 97%; after = **Weekly 95% (-4%), Five Hour 83% (-14%)**.

### Open observations before larger Gemini runs

1. **Tool errors on 2 visual reviewer calls (`denied: 5`):** Calls 18 and 22 in `bridge/calls.jsonl` (both 5-image visual reviewer calls; `tokensIn` ~53k, `cacheRead` ~29k) recorded `denied: 5` even though both returned `VISUAL_VERDICT: pass`. Root cause: `IMAGE_HEADER` gave relative filenames (`image-1.png`), whereas `agy`'s `read_file` expects absolute paths, triggering retries (+16.3k wasted tokens). Fixed in `gemini_cli.py` (absolute paths in `IMAGE_HEADER`) and `gemini_bridge.py` (record `toolErrors` `name:type` in `calls.jsonl`); to be verified on the Helium and Neon runs below.
2. **`agy` per-call preamble & quota burn:** Every fresh `agy` process sends ~13.5k tokens of built-in tool/system preamble, inflating both list-price USD and 5-hour quota consumption (~14% for 23 calls on `gemini-4-hydrogen-low`). For multi-turn chat roles or larger runs, reusing a warmed `--input-format stream-json` worker or keeping `--slots` modest could cut overhead substantially (not yet implemented).
3. **Not yet tested on Gemini:** `gemini-helium`, `gemini-4-neon`, `gemini-4-carbon`, multi-rung `ladder-1` escalation (`hydrogen -> helium -> neon`), `--scope ambitious`, and `--slots 4` saturation under large parallel builds.

## Next runs (awaiting owner go-ahead)

Use port `8195` (or one port per run) and stop after inspecting each run's `run_kpis.py` report and `agy usage`:

```bash
# 1. Helium calculator check (port 8195, fresh run dir)
python3 -B validation/engines/gemini_bridge.py --send-off-machine --port 8195 --model gemini-helium --effort low \
  --slots 4 --cap 10 --max-calls 500 --log out/proving/e2e/calc-gemini-helium-1/bridge
export SUB0SQUAD_HOME="$PWD/out/proving/e2e/calc-gemini-helium-1/home" SUB0SQUAD_GEMINI_BRIDGE=http://127.0.0.1:8195/v1
mkdir -p "$SUB0SQUAD_HOME"
S="$PWD/out/build/default/sub0squad"; ADAPTER="$PWD/validation/antigravity_sandbox/squad_adapter.py"; URL=http://127.0.0.1:8195/v1
"$S" up --no-portal --frontier owner_approved_run --approve-workflow w-000001 --approve-data public --approve-calls 400 \
  --approve-engine "gemini=$ADAPTER" --approve-engine "plan=$URL"
"$S" do "$(cat docs/proving/element-runs/request-calculator-tiny.txt)" --agent llm --process full-polish --scope asked \
  --sandbox "$SUB0SQUAD_HOME/../sandbox" \
  --engine "gemini=$ADAPTER,kind=cli-adapter,model=gemini-helium-low,ctx=200000,slots=4,offmachine=1" \
  --engine "plan=$URL,model=gemini-helium-low,ctx=200000,slots=4,offmachine=1" \
  --engine-for planner=plan --allow-off-machine --data-class public --max-tokens 16000 --repair-turns 2 --harness-diagnostics

# 2. Neon calculator check (swap model to gemini-4-neon-medium, cap $20, run dir calc-gemini-neon-1, port 8196)
```

For a multi-rung `ladder-1` run on one Gemini bridge (port `8195`), register `hydrogen`, `helium`, `neon`, `plan-hydrogen`, and `plan-neon` with matching `--approve-engine` flags and pass:

```json
{"schema": "ladder-1", "roles": {
  "default": [{"level": 0, "name": "hydrogen", "requiresOffMachine": true, "candidates": ["hydrogen"], "maxTaskAttempts": 2},
              {"level": 1, "name": "helium", "requiresOffMachine": true, "candidates": ["helium"], "maxTaskAttempts": 2},
              {"level": 2, "name": "neon", "requiresOffMachine": true, "candidates": ["neon"]}],
  "planner": [{"level": 0, "name": "hydrogen", "requiresOffMachine": true, "candidates": ["plan-hydrogen"], "maxTaskAttempts": 1},
              {"level": 1, "name": "neon", "requiresOffMachine": true, "candidates": ["plan-neon"]}]}}
```

Note on budget caps: `gemini_bridge.py` tracks notional API list price from `prices.json` because `agy` reports tokens rather than billed USD on subscription accounts. Adjust caps accordingly (or watch `agy usage` between runs).
