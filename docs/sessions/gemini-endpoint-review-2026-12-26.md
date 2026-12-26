# Gemini (`agy`) Endpoint Review & Ladder Runs (2026-12-26)

Status: rung 1 proven across Hydrogen (`asked` and `ambitious`), Helium, and Neon (2026-12-26). Backlog: [../core/backlog.md](../core/backlog.md). Companion: [claude-endpoint-review-2026-12-24.md](claude-endpoint-review-2026-12-24.md).

This session integrates Gemini models through the installed Antigravity CLI (`agy` 1.5.29) alongside the existing Claude and Qwen bridges, verifies zero-model integration and safety guards, probes the live bridge, resolves two harness defects found on smaller runs first, and proves the tiny calculator across `gemini-4-hydrogen-low` (`asked` + `ambitious`), `gemini-helium-low`, and `gemini-4-neon-medium`.

## Synced revisions (2026-12-26)

All six active repositories were fetched against `origin/main` and verified at `behind=0`:

- `Sub0Squad`: `5dace850` (base) → `a47cf5b9` (Gemini integration + absolute image paths) → `0ddbfde6` (shim bridge-env forwarding)
- `Sub0Canvas`: `80956b6`
- `Sub0Perf`: `a45a006`
- `Sub0Pipeline`: `3d11ffe` (filemode-only working-tree noise left untouched)
- `Sub0Platform`: `c33b9ff`
- `Sub0Pub`: `e7e8fc3` (filemode-only working-tree noise left untouched)

Active processes from the ongoing Haiku proving work (`qwen_bridge.py` on port 8095, `claude_bridge.py` on port 8193, and `calc-haiku-full-6`'s `sub0squad serve` from `out/build/dev`) were left untouched. All builds and tests ran under the machine lease into `out/build/default`, and Gemini bridges bound ports `8195` / `8196`.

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
3. **Tool containment & images (P2):** Text-only calls run in an empty temporary `cwd` with `toolPermission: "strict"`, `allowNonWorkspaceAccess: false`, `enableTerminalSandbox: true`, and deny rules covering `command(*)`, `write_file(*)`, `read_file(*)`, `read_url(*)`, `execute_url(*)`, and `mcp(*)`. Because `agy --input-format stream-json` accepts `text` blocks only, data-URI images are decoded into `image-1.<ext>`, ... inside the isolated `cwd`, `read_file` is left permitted under `request-review` (with `command`, `write_file`, URL, and MCP still denied), and the prompt provides their **exact absolute paths** so `read_file` succeeds on the first try. Remote or non-data-URI images are refused with HTTP 400 before charging.
4. **Usage accounting & caching (P4):** In `agy` `result.usage`, `input_tokens` is fresh uncached input only, `cache_read_tokens` is cached input, and `output_tokens` already includes `thinking_tokens`. Gemini implicit caching has no separate cache-write fee (`cacheWrite = 0`). Total OpenAI `prompt_tokens = input_tokens + cache_read_tokens`. Each call carries ~13.5k tokens of `agy` built-in tool/system preamble.
5. **Quota & provider faults (P3):** `RESOURCE_EXHAUSTED` and `"five hour limit"` / `"weekly limit"` messages classify as `quota_exhausted` in both `src/failure_class.cpp` and `validation/engines/gemini_cli.py`, pausing cleanly via HTTP 402 rather than burning task attempts.
6. **Off-machine safety & budget (P5):** `EngineProfile::leavesMachine()` returns `true` for `gemini*` models even on loopback bridges or `cli-adapter` profiles without `offmachine=1`. `gemini_bridge.py` requires `--send-off-machine`, `--cap`, and `--max-calls`, refuses `Origin` headers and non-loopback `Host` names with HTTP 403, charges the budget before responding, and never writes prompt text to `calls.jsonl`.
7. **Transient conversation cleanup:** Each `agy` call creates ~544 KB of saved conversation state. The bridge deletes it best-effort via `agy conversations clean --yes <conversation_id>` in `finally` unless `--keep-conversations` is set.

## Changes landed on `main`

- **`a47cf5b9` — Gemini integration + image path fix:**
  - [engine.hpp](../../include/sub0squad/engine.hpp), [engine.cpp](../../src/engine.cpp): treat `model.starts_with("gemini")` as off-machine in `EngineProfile::leavesMachine()`.
  - [failure_class.cpp](../../src/failure_class.cpp): classify `resource_exhausted` and `"five hour limit"` as `FailureClass::quotaExhausted` in `spentLimit()`, `classifyProviderError()`, and `providerStop()`.
  - [test_plan.cpp](../../tests/test_plan.cpp), [test_failure_class.cpp](../../tests/test_failure_class.cpp), [test_engine_ladder.cpp](../../tests/test_engine_ladder.cpp): coverage for Gemini off-machine detection, Gemini quota fault classification, and a multi-rung `hydrogen -> helium -> neon` `ladder-1` configuration.
  - [prices.json](../../validation/engines/prices.json), [prices.py](../../validation/engines/prices.py): Gemini 4 Hydrogen, Helium, Neon, and Carbon list prices (`checked: 2026-12-26`) and effort-suffix fallback lookup.
  - [gemini_cli.py](../../validation/engines/gemini_cli.py), [gemini_bridge.py](../../validation/engines/gemini_bridge.py), [test_gemini_bridge.py](../../validation/engines/test_gemini_bridge.py): loopback OpenAI-compatible bridge over headless `agy` sharing `bridge_core.py`, absolute paths in `IMAGE_HEADER`, `toolErrors` (`name:type`) logging in `calls.jsonl`, and 19 zero-model tests registered as `test_gemini_bridge` in [CMakeLists.txt](../../CMakeLists.txt) and [TestTiers.cmake](../../cmake/TestTiers.cmake).
  - [squad_adapter.py](../../validation/antigravity_sandbox/squad_adapter.py): `gemini` bridge route (`SUB0SQUAD_GEMINI_BRIDGE`, default `http://127.0.0.1:8195/v1`), `ask_gemini()`, and `need-tool` system extra.
- **`0ddbfde6` — Shim bridge-env forwarding fix:**
  - [shim.cpp](../../src/shim.cpp): added `SUB0SQUAD_CLAUDE_BRIDGE` and `SUB0SQUAD_GEMINI_BRIDGE` to the clean-environment allowlist (`inherit=false`) so hosted adapter jobs on non-default bridge ports (e.g. `8194` for Sonnet, `8196` for Neon) receive the daemon's configured bridge URL instead of falling back to defaults.
  - [test_shim.cpp](../../tests/test_shim.cpp): regression test confirming both bridge URL variables reach spawned jobs.

## Live bridge probe (port 8195, `gemini-4-hydrogen-low`)

- Status endpoints `/health`, `/props`, `/slots`, `/ready`: all HTTP 200.
- Probe 1 (simple text): `"OK\n"`, `prompt_tokens: 13,586`, `completion_tokens: 29`, `cached_tokens: 0`, notional list `US$0.0206`.
- Probe 2A / 2B (repeated ~4,640-char system prefix across two separate `agy` processes): `"A\n"` / `"B\n"`, `prompt_tokens: 14,554` / `14,550`, `cached_tokens: 0` on both. Implicit prefix caching did not hit across separate single-turn `agy` processes, only within multi-step conversations (Probe 3 and visual reviewer calls).
- Probe 3 (16×16 red PNG data URI): `"red\n"`, `prompt_tokens: 28,565`, `cached_tokens: 11,370`, `completion_tokens: 150`, notional list `US$0.0278`.
- Conversation cleanup: all 4 transient probe conversations were removed automatically.

## Calculator ladder results (`full-polish`, `--max-tokens 16000`, `--repair-turns 2`, `--harness-diagnostics`)

All runs used `docs/proving/element-runs/request-calculator-tiny.txt`. Every Gemini run passed `project check-record w-000001` (`"the run's files and its record agree"`), produced `0` blind failures, `0` harness diagnostics, and `0` leftover `agy` conversations.

| Run | Model / Scope | Outcome (wall) | Items / 1st pass / passes | Calls (worker + chat) | Input tokens | Output tokens (incl. think) | Cache read (chat) | Notional USD *(sub quota)* | `errors` / `denied` | Tests |
|---|---|---|---|---|---|---|---|---|---|---|
| `calc-haiku-14` | `claude-haiku-5-5` / `asked` | `succeeded` (0.1 h) | 6 / 5 / 7 (rework 0.143) | 37 (7 + 30) | 453,762 | 89,597 | 29% | US$0.1109 | — | — |
| `calc-haiku-full-6` | `claude-haiku-5-5` / `ambitious` | `paused` quota (0.5 h) | 14 / 12 / 28 (rework 0.5) | 89 (25 + 64) | 1,283,428 | 457,116 | 24% | US$0.4239 | — | — |
| `calc-gemini-hydrogen-1` | `gemini-4-hydrogen-low` / `asked` | `succeeded` (2 m 47 s) | 4 / 4 / 4 (rework 0.0) | 19 (4 + 15) | 458,196 | 21,620 | 23% | US$0.7218 | 0 / **2** *(pre-fix)* | 13/13 |
| `calc-gemini-hydrogen-2` | `gemini-4-hydrogen-low` / `asked` | `succeeded` (2 m 48 s) | 4 / 4 / 4 (rework 0.0) | 19 (4 + 15) | 425,926 | 22,326 | 18% | US$0.7179 | **0 / 0** | 13/13 |
| `calc-gemini-hydrogen-full-1` | `gemini-4-hydrogen-low` / `ambitious` | `succeeded` (5 m 0 s) | 4 / 4 / 4 (rework 0.0) | 29 (4 + 25) | 685,459 | 57,239 | 12% | US$1.3571 | **0 / 0** | 22/22 |
| `calc-gemini-helium-1` | `gemini-helium-low` / `asked` | `succeeded` (3 m 25 s) | 4 / 4 / 4 (rework 0.0) | 21 (4 + 17) | 477,978 | 33,098 | 15% | US$0.8784 | **0 / 0** | 24/24 |
| `calc-gemini-neon-1` | `gemini-4-neon-medium` / `asked` | `succeeded` (recovered, ~8.4 m active build) | 4 / 3\* / 5\* (rework 0.2\*) | 29 (4 + 25) | 720,035 | 147,174 | 10% | US$4.1842 | **0 / 0** | 30/30 |

\*In `calc-gemini-neon-1`, the single `pause` / retry on `test-app-arithmetic` was caused by the pre-fix `src/shim.cpp` bug (port `8196` not forwarded to adapter jobs). After pushing `0ddbfde6`, restarting with the fixed binary, running `project recheck-engine w-000001 gemini`, answering `r-1` with `--resolution retry`, and resuming, all 4 build items passed on their first actual model call, and Chrome drive (`drive: errors: 0`, 5/5 journeys) and visual review (`product/drive.png`) both passed.

### Fixes proven by iterating on smaller runs first

1. **Absolute image paths (`a47cf5b9`):** `calc-gemini-hydrogen-1` logged `denied: 5` on both 5-image visual reviewer calls because `IMAGE_HEADER` gave relative filenames. Changing `IMAGE_HEADER` to absolute paths eliminated **all** tool errors (`denied_calls=0` across `hydrogen-2`, `hydrogen-full-1`, `helium-1`, and `neon-1`) and saved ~32,400 wasted retry tokens on `asked` scope.
2. **Shim bridge URL forwarding (`0ddbfde6`):** `calc-gemini-neon-1` exposed that `src/shim.cpp` dropped `SUB0SQUAD_CLAUDE_BRIDGE` and `SUB0SQUAD_GEMINI_BRIDGE` from spawned jobs, breaking any non-default bridge port (`8194`, `8196`). Fixed and covered by `test_shim`.

### Quota usage (`agy usage`)

- Before live probes: Weekly **99%**, Five Hour **97%** remaining.
- After probes + `hydrogen-1` (23 calls): Weekly **95%**, Five Hour **83%**.
- After `hydrogen-2` (19 calls): Weekly **92%**, Five Hour **70%**.
- After `hydrogen-full-1` (29 calls): Weekly **91%**, Five Hour **64%**.
- After `helium-1` (21 calls): Weekly **89%**, Five Hour **59%**.
- After `neon-1` (29 calls): Weekly **82%**, Five Hour **31%** (resets 15:30 GMT).

### Open follow-ups

1. **`project wait` when `Action::pause` raises a blocking request with 0 active jobs:** When `test-app-arithmetic` paused via `Action::pause`, `w-000001` stayed `state == running` with `0 active` jobs while waiting on blocking request `r-1`, so `project wait` without `--timeout` waited indefinitely. Always pass `--timeout` or inspect `request list` — worth fixing `workflowTerminal` or `Action::pause` to transition/report cleanly.
2. **`agy` per-call preamble (~13.5k tokens):** Every fresh `agy` process sends ~13.5k tokens of built-in tool/system preamble, inflating notional list USD and 5-hour quota burn. Reusing a warmed `--input-format stream-json` process for chat roles is a future optimisation option.
3. **Not yet tested on Gemini:** multi-rung `ladder-1` live escalation (`hydrogen -> helium -> neon`), `gemini-4-carbon`, and rung 2 (Lylat Wars).

## Multi-rung `ladder-1` configuration (next proving step)

Register `hydrogen`, `helium`, `neon`, `plan-hydrogen`, and `plan-neon` against one Gemini bridge (port `8195`) with matching `--approve-engine` flags and pass:

```json
{"schema": "ladder-1", "roles": {
  "default": [{"level": 0, "name": "hydrogen", "requiresOffMachine": true, "candidates": ["hydrogen"], "maxTaskAttempts": 2},
              {"level": 1, "name": "helium", "requiresOffMachine": true, "candidates": ["helium"], "maxTaskAttempts": 2},
              {"level": 2, "name": "neon", "requiresOffMachine": true, "candidates": ["neon"]}],
  "planner": [{"level": 0, "name": "hydrogen", "requiresOffMachine": true, "candidates": ["plan-hydrogen"], "maxTaskAttempts": 1},
              {"level": 1, "name": "neon", "requiresOffMachine": true, "candidates": ["plan-neon"]}]}}
```

Note on budget caps: `gemini_bridge.py` tracks notional API list price from `prices.json` because `agy` reports tokens rather than billed USD on subscription accounts. Adjust caps accordingly and check `agy usage` between runs.
