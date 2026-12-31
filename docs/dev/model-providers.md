# Model Providers & Bridges

Single runbook for every model engine Sub0Squad talks to: the shared local engine and the owner-approved hosted bridges (Qwen, Claude, Gemini). Historical probes and proving results stay in their session reviews ([Claude](../sessions/claude-endpoint-review-2026-12-24.md), [Gemini](../sessions/gemini-endpoint-review-2026-12-26.md), [Qwen smoke](../proving/qwen-smoke.md)).

## Provider Matrix & Priority

Local models are always the default (`frontier off`, nothing leaves the machine). Hosted bridges require explicit owner approval for the run.

**Standing Qwen priority *(owner, 2026-12-30)*:** for all owner-approved Qwen runs across every session, implicitly prioritise the **Token Plan bridge (`:8096`, `qwen_token_plan_adapter.py`)** before PAYG API calls (`:8095`, `squad_adapter.py`). Fall back to PAYG (`:8095`) only when Token Plan is unavailable or exhausted, or when a task explicitly requires PAYG.

| Provider | Priority / Role | Loopback URL | Default slots | Worker adapter (`cli-adapter`) | Bridge script & zero-model test |
|---|---|---|---:|---|---|
| **Local (Basalt)** | Default (on-machine, shared) | `http://127.0.0.1:8092/v1` | from `/props` | native / URL | shared server — query `/props`, never stop/restart/retune |
| **Qwen Token Plan** | **Primary hosted Qwen** | `http://127.0.0.1:8096/v1` | 2 | `validation/antigravity_sandbox/qwen_token_plan_adapter.py` | `validation/antigravity_sandbox/qwen_bridge.py --profile token-plan` · `test_qwen_smoke.py` |
| **Qwen PAYG** | Fallback hosted Qwen | `http://127.0.0.1:8095/v1` | 4 | `validation/antigravity_sandbox/squad_adapter.py` | `validation/antigravity_sandbox/qwen_bridge.py --profile payg` · `test_qwen_smoke.py` |
| **Claude (`claude -p`)** | Hosted frontier | `http://127.0.0.1:8193/v1` (`8194`) | 4 | `squad_adapter.py` (`SUB0SQUAD_CLAUDE_BRIDGE`) | `validation/engines/claude_bridge.py` · `test_claude_bridge.py` |
| **Gemini (`agy`)** | Hosted frontier | `http://127.0.0.1:8195/v1` (`8196`) | 4 | `squad_adapter.py` (`SUB0SQUAD_GEMINI_BRIDGE`) | `validation/engines/gemini_bridge.py` · `test_gemini_bridge.py` |

## Shared Hosted Rules

Every hosted bridge shares `validation/engines/bridge_core.py`, the single price table (`validation/engines/prices.json`), persistent SQLite budget accounting, and the same daemon safety gates:

- **Launch lock:** arm the daemon with `--frontier owner_approved_run --approve-workflow w-000001 --approve-data public --approve-calls N --approve-engine <worker>=<adapter> --approve-engine plan=<url>`, and submit with `--allow-off-machine --data-class public`. Every prompt and source file leaves the machine; use synthetic/public requests only.
- **Role routing:** workers use `kind=cli-adapter` (one hosted request per job); completion roles (`designer`, `planner`, `reviewer`, `validator`, `architect`, `arbitrator`, `enhancer`) route to the bridge URL via `--engine-for planner=plan` (or `ladder-1` `roles.planner`). `src/shim.cpp` forwards `SUB0SQUAD_CLAUDE_BRIDGE` and `SUB0SQUAD_GEMINI_BRIDGE` to spawned worker jobs on non-default ports.
- **Readiness probes (no model call):** `GET /props`, `GET /ready` (200 ready, 402 budget exhausted, 429 all slots busy), `GET /slots`, and `GET /usage`. Run `sub0squad preflight --engine <worker> --engine <plan>` before launching a workflow.
- **Stops & caching:** `providerStop()` (`src/failure_class.cpp`) halts immediately without retrying on HTTP `401`/`402`/`403`, quota / 5-hour / weekly limits, and provider policy refusals; HTTP `429` slot-busy waits cleanly. Paid replies are cached per request in `replies/` so interrupted jobs do not pay twice. Compare runs with `python3 validation/run_kpis.py <run-dir>...`.

## Local Engine (`:8092`)

Shared across sessions (`docs/core/status.md` §5). Query `/props` for the active model, slot count and context window; never stop, restart or retune it.

```powershell
<basalt>/Basalt.exe serve --config "<repo>\Basalt-Inkling2.config"
```

Benchmarked Basalt 0.6.2 + Inkling 2 Mini profiles (`--max-context` / `--parallel`): `32768/4` (6.9 GB VRAM, 37 tok/s solo / 49 tok/s ×4), `24576/6`, `49152/2`, `98304/1`. Legacy Windows CUDA setup: `python -m sub0llmengine start|status|serve` from sibling `Sub0LlmEngine`.

## Qwen: Token Plan and PAYG

Both profiles serve `qwen4-35b-a3b` with automatic KV prefix reuse (~95–99% on repeated prefixes) and separate credentials, endpoints, ports and ledgers (`validation/antigravity_sandbox/qwen_profiles.py`):

| Profile | Priority | Port | Slots | Key type & GNOME Keyring label | Upstream base URL | Ledger (`~/.local/state/sub0squad/`) |
|---|---|---:|---:|---|---|---|
| `token-plan` | **Primary** | 8096 | 2 | `sk-sp-` · `Sub0Squad QwenCloud Singapore Token Plan` | `https://token-plan.maas.qwencloudapi.com/compatible-mode/v1` | `qwen-token-plan.sqlite3` |
| `payg` | Fallback | 8095 | 4 | `sk-ws-` / `sk-` · `Sub0Squad QwenCloud Singapore shootout` | `https://ap-southeast-1.maas.qwencloudapi.com/compatible-mode/v1` | `qwen-smoke.sqlite3` |

Store keys once in the masked desktop dialog (never in chat, shell history or repo files):

```sh
python3 -E -s -B validation/antigravity_sandbox/qwen_keyring.py --profile token-plan
python3 -E -s -B validation/antigravity_sandbox/qwen_keyring.py --profile payg
```

### Detached Linux services

Both bridges run as detached transient systemd user services (`sub0squad-qwen-bridge-8096.service` and `sub0squad-qwen-bridge-8095.service`). Never stop or restart an active bridge service; start only a missing one from the repository root:

```sh
systemd-run --user --collect --unit=sub0squad-qwen-bridge-8096 \
  --working-directory="$PWD" /usr/bin/python3 -E -s -B \
  validation/antigravity_sandbox/qwen_bridge.py --profile token-plan --port 8096 --send --slots 2
systemd-run --user --collect --unit=sub0squad-qwen-bridge-8095 \
  --working-directory="$PWD" /usr/bin/python3 -E -s -B \
  validation/antigravity_sandbox/qwen_bridge.py --profile payg --port 8095 --send --slots 4
```

Check status without sending a model call:

```sh
systemctl --user status sub0squad-qwen-bridge-8096.service sub0squad-qwen-bridge-8095.service
for p in 8096 8095; do curl -s --max-time 5 "http://127.0.0.1:$p/ready" "http://127.0.0.1:$p/usage"; echo; done
```

### Workflow engine specs (Token Plan primary)

```sh
adapter="$PWD/validation/antigravity_sandbox/qwen_token_plan_adapter.py"
worker="qwen-token-plan=$adapter,kind=cli-adapter,model=qwen4-35b-a3b,ctx=65536,slots=2,offmachine=1"
plan="plan-token-plan=http://127.0.0.1:8096/v1,model=qwen4-35b-a3b,ctx=131072,slots=2,offmachine=1"
sub0squad preflight --engine "$worker" --engine "$plan"
```

The Token Plan adapter verifies `billing_profile == "token-plan"` on `/props` and sends `X-Sub0Squad-Qwen-Profile: token-plan`; the bridge refuses mismatched profiles before reserving a call. Token Plan's list-price USD cap is for local comparability and runaway protection and never charges the PAYG dollar bucket. For PAYG fallback (`:8095`), pair `squad_adapter.py` with `http://127.0.0.1:8095/v1` and `slots=4`.

### Budget and readiness administration

Budget windows persist per port in SQLite across restarts; the HTTP API is read-only. Administer live without stopping a bridge (add `--profile token-plan` for `:8096`, or `--port 8095` for PAYG):

```sh
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_bridge.py --profile token-plan --budget-status
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_bridge.py --profile token-plan --adjust-budget --cap 5.00 --max-calls 2000
/usr/bin/python3 -E -s -B validation/antigravity_sandbox/qwen_bridge.py --profile token-plan --reset-budget --cap 5.00 --max-calls 2000
```

`--adjust-budget` raises or lowers the active window ceiling; `--reset-budget` opens a new epoch when slots are idle while keeping lifetime totals and the PAYG account bucket intact. For PAYG billing reconciliation and synthetic smoke limits, see [../proving/qwen-smoke.md](../proving/qwen-smoke.md).

## Claude (`claude -p` Bridge)

`validation/engines/claude_bridge.py` wraps headless `claude -p` (`claude_cli.py`, stdin prompt, no tools, no session). `Prefixes` moves repeated prefix lines into the cached system prompt; omit sampling flags (refused by current Claude models) and pass `--max-tokens 16000` to `sub0squad` (thinking counts toward completion tokens).

```sh
python3 validation/engines/claude_bridge.py --send-off-machine --port 8193 --model claude-haiku-5-5 \
  --effort medium --slots 4 --cap 5 --max-calls 1500 --log out/proving/e2e/calc-haiku-1/bridge
export SUB0SQUAD_CLAUDE_BRIDGE=http://127.0.0.1:8193/v1
```

Use `--port 8194 --model claude-sonnet-5-6` for Sonnet alongside Haiku, and pass `step=100000` on Haiku 5.5 engine profiles to stay below its 100k input price step. Set `SUB0SQUAD_CLAUDE_CACHE_1H=1` only if reverting from the default 5-minute cache TTL. Budget check/adjust: `claude_bridge.py --port 8193 --budget-status` / `--adjust-budget --cap N`.

## Gemini (`agy` Bridge)

`validation/engines/gemini_bridge.py` wraps headless `agy` (`gemini_cli.py`, stream-JSON on stdin/stdout). Available ladder slugs: `gemini-4-hydrogen-{low,medium,high,xhigh}`, `gemini-helium-{low,medium,high,xhigh}`, `gemini-4-neon-{low,medium,high,xhigh}`, and `gemini-4-carbon-{low,medium,high}`.

```sh
python3 validation/engines/gemini_bridge.py --send-off-machine --port 8195 --model gemini-4-hydrogen --effort low \
  --slots 4 --cap 5 --max-calls 1500 --log out/proving/e2e/calc-gemini-1/bridge
export SUB0SQUAD_GEMINI_BRIDGE=http://127.0.0.1:8195/v1
```

The bridge isolates each call with minimal workspace-local custom agents (`squad-text.md` / `squad-vision.md` with absolute image paths), pools exact multi-turn extensions via `SessionPool` (`--session-ttl 240`, `--max-sessions 16`), converts cumulative `agy` usage to per-turn deltas, and cleans transient `agy` conversations automatically unless `--keep-conversations` is set.
