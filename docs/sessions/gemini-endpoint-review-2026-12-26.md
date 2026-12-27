# Gemini (`agy`) Endpoint Review & Ladder Runs (2026-12-26)

Status: rung 1 proven across Hydrogen (`asked` and `ambitious`, including prompt-cache & preamble fix), Helium, and Neon (2026-12-26). Backlog: [../core/backlog.md](../core/backlog.md). Companion: [claude-endpoint-review-2026-12-24.md](claude-endpoint-review-2026-12-24.md).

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

1. ~~**`project wait` when `Action::pause` raises a blocking request with 0 active jobs**~~ *(fixed 2026-12-26)*: `src/cli_project.cpp` now displays open blocking requests in `project status` / `project wait` output and detects `running` + `jobsActive == 0` + open blocking request (debounced over 2 polls), exiting `4` instead of hanging until `--timeout`. `Action::pause` itself still keeps `WorkflowState::running` by design so unblocked branches keep executing and `request answer` resumes immediately. Covered in `tests/test_project.cpp`.
2. **Cross-call prefix caching in `agy` vs direct Gemini API:** See the prompt-caching section below. Under `agy`, separate `[system, user]` calls sharing 10–37 KB prefixes cannot share Gemini's implicit cache across processes without leaking history. Only a direct Gemini Developer API backend (with an owner-supplied API key, 0 preamble overhead, and clean token-0 prefix matching) would unlock cross-call caching matching Qwen/Claude.
3. **Not yet tested on Gemini:** multi-rung `ladder-1` live escalation (`hydrogen -> helium -> neon`), `gemini-4-carbon`, and rung 2 (Lylat Wars).

## Prompt-cache & preamble investigation and fix (2026-12-26)

### Root cause comparison (Qwen vs Claude vs Gemini/`agy`)

| Backend | How implicit/prefix caching works | Cross-call cache hit (shared `[system, user]` prefix) | Preamble overhead / call |
|---|---|---|---|
| **Qwen** (`llama-server` on `8095`) | Direct HTTP, clean KV prefix reuse from token 0 | Works automatically (~43% chat / ~24% worker cache read) | ~0 tokens |
| **Claude** (`claude -p` on `8193`) | `claude_bridge.py` `Prefixes` moves shared prefix lines into `--system-prompt-file`, which the CLI marks for caching | Works (~29% chat / ~28% worker / ~47% visual reviewer) | ~250 tokens |
| **Gemini** (`agy` 1.5.29 on `8195`, before fix) | Per-conversation cache affinity only (`conversation_id` metadata injected per process) | **0%** across separate `agy` processes (82/82 single-turn calls returned `cacheRead = 0`, even with fixed `cwd` and identical >5.5k–21k prefixes) | **~13,568 tokens** (built-in tool declarations) |

Probing also established two positive levers inside `agy` 1.5.29:

1. **Minimal workspace-local custom agents** (`.agents/agents/squad-text.md` with `tools: []`, `skills: []`, `commandExecutionPolicy: off`; `.agents/agents/squad-vision.md` with `tools: [read_file]`, `skills: []`) cut the text preamble from **13,568 → 3,093 tokens (-77%)** and the vision preamble from **13,568 → 5,525 tokens (-59%)**, while keeping `read_file` working cleanly on attached PNGs (`errs=[]`).
2. **Intra-conversation resume (`--conversation <id>`)** hits Gemini's implicit cache at **65%–90%** (`4,248 / 6,546` in the live bridge micro-probe; `7,570 / 9,762` = **77.5%** on a real planner retry turn in `calc-gemini-hydrogen-3`). Because `agy` reports **cumulative** `result.usage` (`input_tokens`, `cache_read_tokens`, `output_tokens`, `thinking_tokens`, `num_turns`) across resumed turns, per-turn billing must subtract the previous cumulative totals.

### Fix implemented

- [gemini_cli.py](../../validation/engines/gemini_cli.py):
  - `write_agent()` writes `squad-text.md` (`tools: []`, `skills: []`) or `squad-vision.md` (`tools: [read_file]`, `skills: []`) into the isolated `cwd/.agents/agents/`, placing the system prompt inside the agent file body. Existing `settings_for()` deny lists remain as defence-in-depth.
  - `delta_usage()` converts `agy`'s cumulative totals to per-turn deltas (with error-path subtraction and a defensive fallback if counters decrease).
  - `Session` owns one isolated `cwd`, custom agent, monotonically numbered images across turns, and `conversation_id`, cleaning the transient saved conversation on `close()`. `call()` delegates to `Session`.
- [gemini_bridge.py](../../validation/engines/gemini_bridge.py):
  - `SessionPool` (`--session-ttl` default `240` s, `--max-sessions` default `16`) reuses idle sessions **only** for exact multi-turn transcript extensions (user follow-up or assistant-last continuation), keyed by `(slug, has_images, transcript_digest)` with per-image SHA-256 digests so distinct screenshots never collide. Unrelated single-turn calls never share a conversation.
  - Dead/evicted pooled conversations that fail with zero usage transparently retry on a fresh session; `SIGTERM` and shutdown drain and clean every pooled conversation.
  - `calls.jsonl` records `reused: true|false` per call.
- [test_gemini_bridge.py](../../validation/engines/test_gemini_bridge.py): expanded from 19 to **28 zero-model tests** covering custom agent generation, cumulative-to-delta accounting, multi-turn chains, assistant continuations, unrelated-call isolation, image-hash isolation, dead-session fallback, resumed-turn error delta charging, TTL eviction, and `--session-ttl 0`.

### Live bridge micro-probe (`gemini-4-hydrogen-low`, port `8195`)

- Call 1 (`[sys 2 KB, u1 16 KB]`): `"OK"`, `prompt_tokens: 6,305` (down from ~18k), `cached_tokens: 0`, `reused: false`, notional `US$0.009683`.
- Call 2 (`[sys, u1, a1, u2]`): `"QUARTZ"` (recalled Turn 1's codeword), `prompt_tokens: 6,546`, **`cached_tokens: 4,248` (64.9%)**, fresh input `2,298`, `reused: true`, notional `US$0.003908` (**-59.6%** vs Call 1).
- Call 3 (`[sys, u_unrelated]`): `"ISOLATED"`, `prompt_tokens: 3,431`, `cached_tokens: 0`, `reused: false`, notional `US$0.005341`.
- Teardown via `SIGTERM` removed all 3 probe conversations.

### Before / after calculator results (`gemini-4-hydrogen-low`, `full-polish`)

Both post-fix runs passed `project check-record w-000001` (`"the run's files and its record agree"`), produced `0` harness diagnostics, `0` blind failures, `0` errors, `0` tool denials, and left `0` saved `agy` conversations.

| Run | Scope | Calls (`reused`) | Input tokens (fresh + cached) | Fresh uncached | Cache read | Single-call avg fresh | Vision avg (fresh + cached) | Notional USD | 5-hour quota used | Tests |
|---|---|---|---|---|---|---|---|---|---|---|
| `calc-gemini-hydrogen-2` *(before)* | `asked` | 19 (`0`) | 425,926 | 363,882 | 14.6% | 18,556 (15 calls) | 21,385 + 15,511 (4 calls) | US$0.7179 | ~13% | 13/13 |
| `calc-gemini-hydrogen-3` *(after)* | `asked` | 20 (`1`) | **214,982 (-49.5%)** | **177,490 (-51.2%)** | **17.4%** *(reused: 77.5%)* | **8,126 (-56.2%)** | **13,349 + 7,480 (-43.5% total)** | **US$0.4400 (-38.7%)** | **~2%** *(98% left)* | 14/14 |
| `calc-gemini-hydrogen-full-1` *(before)* | `ambitious` | 29 (`0`) | 685,459 | 615,005 | 10.3% | 20,084 (25 calls) | 28,226 + 17,613 (4 calls) | US$1.3571 | ~6% | 22/22 |
| `calc-gemini-hydrogen-full-2` *(after)* | `ambitious` | 27 (`0`)\* | **308,458 (-55.0%)** | **273,785 (-55.5%)** | **11.2%** | **9,171 (-54.3%)** | **15,709 + 8,668 (-46.8% total)** | **US$0.7778 (-42.7%)** | **~4%** *(94% left)* | 15/15 |

\*In `calc-gemini-hydrogen-full-2`, `dev-app-page` / `test-app-page` hit a genuine `reviseTests` + `retry` loop (`7` worker calls vs `4` in `full-1`) and still used fewer total worker input tokens (`71,029` vs `76,464`, **-46.9% per worker call**); the planner had no card-refusal multi-turn retries (`reused=0`).

Quota (`agy usage`): after the 15:30 GMT reset, `calc-gemini-hydrogen-3` + `calc-gemini-hydrogen-full-2` combined consumed only **6% of the 5-hour limit** (94% remaining) and **2% of the weekly limit** (79% → 77% remaining).

### Remaining trade-off: `agy` vs direct Gemini API

Minimal custom agents eliminate ~10.4k/call of preamble bloat and `--conversation` pooling caches exact multi-turn extensions cleanly at ~65%–78% hit rates. However, Squad's planner/designer also issue many independent `[system, user]` calls sharing 10–37 KB prefixes; under `agy`, those cannot safely share a conversation without leaking prior replies across tasks. Matching Qwen's/Claude's cross-call prefix caching would require an optional direct Gemini Developer API backend (owner-provided `GEMINI_API_KEY`, not enabled without owner approval).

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

## Rung 2 Proving & Polish Cycle Addendum (2026-12-27)

After four codebase hardening/DRY audit passes (`d09b43f0`, `acfb91c9`, `c4eabda4` — fixing `openMeasured()` Chrome leak on stub timeout, adding shared `withPage`/`withMeasured`, terminal-workflow store eviction, `onShimStart` cancellation guard, shared `bridge_core.py` helpers, and `removeTree` across NTFS/fuseblk):

| Run | Model | Process / Flags | Result | Key Metrics | Notes |
|---|---|---|---|---|---|
| `calc-gemini-hydrogen-4` | `gemini-4-hydrogen-low` | `planned --scope asked` | **PASS** (3m 1s) | 4/4 first-pass (rework 0.0), 19 calls, \$0.43 notional, 0 diagnostics | Hardened-build smoke check on `c4eabda4` |
| `lylat-gemini-hydrogen-1` | `gemini-4-hydrogen-low` | `planned --scope asked` | **PASS** | 22/22 accepted (20 first-pass), 68/68 tests, 3/3 journeys, 98 calls, \$4.77 notional, 0 diagnostics | Exposed `openMeasured` Chrome leak on `test-app-main` stub run (`d09b43f0`); retry passed cleanly |
| `lylat-gemini-hydrogen-full-1` | `gemini-4-hydrogen-low` | `full-polish --scope ambitious` | **PASS** (17m 26s, one-shot) | 20/20 accepted (18 first-pass, rework 0.13), 61/61 tests, 5/5 journeys, 77 calls, \$3.10 notional, 0 diagnostics | Control baseline for Polish Cycle A/B; exposed passive `enhance` stub, diagonal starline, smooth icosahedrons |
| `lylat-gemini-hydrogen-polish-1` | `gemini-4-hydrogen-low` | `full-polish --scope ambitious --polish high` (`28b474dc`) | **Paused in `validate`** (to preserve last 4% weekly quota) | 18/18 accepted, 12 screenshots incl. 3-frame `burst` contact sheets, `measure.json` `craft: {totalMeshes: 94, unsculptedPrimitives: 78, starCollinearity: 0}` | Proved Phase 3 `burst` contact sheets & 3D `craft` telemetry live; resume `w-000001` after quota reset to complete active `enhance` rounds |
| `lylat-gemini-neon-1` | `gemini-4-neon-medium` | `full-polish --scope ambitious` | **Paused in `plan`** (`design` accepted) | `design.md` 85 KB, `design-vision.md` 11.5 KB, `design-brief.md` 15.4 KB, 0 diagnostics | Preserved cleanly in `out/proving/e2e/lylat-gemini-neon-1`; resume `w-000001` after weekly quota reset (`2027-01-02`) |

Operational note: when starting `gemini_bridge.py` on hosts that have both `/snap/bin/agy` and `~/.local/bin/agy`, pass `--cli ~/.local/bin/agy` (or put `~/.local/bin` first on `PATH`) because snap-confined `/snap/bin/agy` uses a private `/tmp` mount namespace and cannot read `/tmp/s0q-gemini-*/settings.json`.
