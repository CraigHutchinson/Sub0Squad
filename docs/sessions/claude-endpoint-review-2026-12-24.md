# Claude Endpoint Review (2026-12-24)

Status: open (2026-12-24). Backlog: [../core/backlog.md](../core/backlog.md). Goal state: the [proving ladder](../core/backlog.md#proving-ladder-goal-state).

The review asked whether a Squad run can use Claude models the way it uses qwen, and whether it can measure what such a run costs and achieves. It
was done with no model call. What it fixed is on branch `review/claude-endpoint`. The Haiku and Sonnet runs below each need the owner's go-ahead.

## Findings

| # | Severity | Finding | Now |
|---|---|---|---|
| 1 | Critical | `kind=cli-claude` (the in-C++ `ClaudeCliBackend`) could not run a worker. `--bare` reads only `ANTHROPIC_API_KEY`, so a machine with only a sign-in could not use it. Headless `-p` gives no permission for writes. The prompt went in argv, which fails beyond about 128 KiB. Cache writes were dropped and `promptTokens` counted only fresh input. | Fixed: the prompt goes on stdin; `--setting-sources ""` replaces `--bare`; the allowed tools are named (canvas MCP tools when a configuration is given, otherwise `Read,Write,Edit,Glob,Grep` under `--restricted`) with `--permission-prompts none`; usage is fresh + written + read. Not yet run against a real `claude`. |
| 2 | High | The adapter's `claude` worker path ran `claude -p` directly. It had no spend cap, no effort setting and no cache-write record, and it bypassed every budget. | Fixed: a `claude*` worker goes through the Claude bridge, the same as a `qwen*` worker goes through the qwen bridge, so one cap covers a run's workers and every other role. |
| 3 | High | No Claude engine for the URL roles (designer, planner, reviewers, validator, referee and others). Those carry most of a run's tokens: about 83 % on calc-8. | Fixed: `validation/engines/claude_bridge.py` serves the OpenAI shape the squad speaks, from headless `claude -p`, and uses the same budget code as the qwen bridge (`bridge_core.py`). |
| 4 | High | qwen reuses a shared prompt prefix by itself (48 % to 84 % of prompt tokens per role on calc-8). Claude caches only up to a marked point. The squad's system messages are only about 7 % of what it sends; the shared part of a role's calls is mostly inside the user message. | Fixed in the bridge (`Prefixes`): the prefix a role's calls share is moved to the end of the system prompt and stays put while calls keep it. Later turns of a conversation extend the first message, so they share its prefix. Unproven: whether the command line places a cache breakpoint at the end of the system prompt needs a probe (below). |
| 5 | High | Cache reads, cache writes, US dollars, calls, cut-off replies, refused replies and replayed replies were not in the ledger for any engine, qwen included. A run could not be priced or compared across models. | Fixed: `call_usage.hpp` names these figures once. Completion jobs (`ModelCalls`) and command-line workers report them, the ledger keeps them, status shows them per engine, and `validation/run_kpis.py` reports them for one or more runs. |
| 6 | Medium | The effort that the squad sends inside `chat_template_kwargs` (profile `effort=`) had no effect on Claude. | Fixed: the bridge reads it there or at the top level; anything unknown falls back to `--effort`. |
| 7 | Medium | A provider refusal (`stop_reason: refusal`) had no class of its own and could look like a format fault. | The bridge maps it to finish `content_filter`. The adapter fails the pass with "(refusal)", and it is counted as `calls.refused`. There is no fallback model: Haiku 5.5 has no server-side fallback, and the command line's `--fallback-model` is not used. |
| 8 | Medium | Hosted workers had no way to say what tooling they lacked. | A `claude*` worker's system prompt adds one line: it may raise `=== CONCERN: need-tool ===`. qwen's prompt is unchanged. `run_kpis.py` counts these concerns. |
| 9 | Low | `context_report.py` crashed on a message whose content was a list of parts (images). | Fixed (`text_of`). |
| 10 | Low | The qwen bridge sends its reply before it records the charge, so a client that reads the budget at once can see the earlier figure. | Open. The Claude bridge records the charge first. |
| 11 | Low | `squad_adapter.py` sends qwen `temperature 0.2` and Claude no sampling settings (current Claude models refuse them). A paired run therefore differs in sampling. | By design; noted for comparisons. |
| 12 | Low | A reply comes from the command line whole, so streaming and early abort save nothing on Claude. | Accepted for the CLI transport. A Messages API transport would stream (owner decision 3). |

Each request still goes through the gate's own rules, and these are unchanged. `owner_approved_run` needs `--approve-workflow`, `--approve-engine`,
`--approve-data public|synthetic` and `--approve-calls`. Calls are reserved for command-line workers only. A URL engine's calls are capped by its
bridge, which now holds one budget per port: a USD cap and a call ceiling. At either limit it answers 402, the workflow pauses, and after
`--adjust-budget` a `project resume` continues from where it stopped. Paid replies are kept per request (`replies/`), so a job that runs again after
a cap or a fault is not charged twice.

What leaves the machine: every prompt a role sends. That is the request, the design, the plan, the cards and the project's code, so `--data-class
public` with a public request only. The bridge's `calls.jsonl` holds counts, cost and time, and no text.

## Fixed (branch `review/claude-endpoint`)

- `validation/engines/`: `prices.json` and `prices.py` (one price table, used by both bridges, `qwen_smoke.py` and `run_kpis.py`); `bridge_core.py`
  (server, persistent budget with cache-write column, meter, budget command line, shared by both bridges); `claude_cli.py` (one headless call:
  prompt on stdin, system prompt from a file, no tools, no settings, no session, effort, reply limit, per-call `--max-budget-usd`); `claude_bridge.py`
  (the engine); `test_claude_bridge.py` (a stand-in `claude`, no model call).
- `squad_adapter.py`: both providers go through their bridge (`SUB0SQUAD_CLAUDE_BRIDGE`, default `http://127.0.0.1:8193/v1`); cache write and
  cost in the outcome; refusals said; the `need-tool` line for Claude.
- C++: `UsageTelemetry::cacheWriteTokens`; `ChatResult::cacheWriteTokens` and `costUsd` (`prompt_tokens_details.cache_write_tokens`, `cost_usd`);
  `call_usage.hpp` with `CallUsage`; ledger fields `tokensCached`, `tokensCacheWrite`, `costUsd`, `calls`, `cutOff`, `refused`, `replayed`; the
  engine totals and `project status` line show them; `ClaudeCliBackend` as in finding 1.
- `validation/run_kpis.py`: per run and engine, the spend (said, or at list price where a run said none), the outcome (accepted items, first-pass
  acceptance, rework share, US dollars and hours per accepted item, blind failures) and the harness's activity (decisions taken, concerns by kind,
  review findings). On calc-8: 10 items accepted, 1 at its first pass, rework share 0.84, 24 blind failures, about US$0.46 at qwen's list price.

## Runs

Both use the calculator request the qwen gate uses (`docs/proving/element-runs/request-calculator-tiny.txt`). Each run gets its own bridge port
and so its own budget. The approval flags and the run shape stay as for qwen. `--max-tokens` is 16000, not 8000, because Claude's thinking counts
toward the reply limit; the cut-off count will show whether this matters.

**Probe first (about US$0.01, 3 calls).** This checks the sign-in, the usage fields and whether the end of the system prompt is cached. With the
Haiku bridge running (below), post the same long system prompt three times with different short user messages. The second and third calls must
show `cached_tokens > 0` in `usage.prompt_tokens_details`. If they do not, Claude caching through the command line is limited to what Claude Code
caches by itself, and a Messages API transport (decision 3) is the fix.

**Haiku 5.5** (start the bridge in its own terminal, then the run from the main checkout once this branch is merged and built):

```bash
python3 validation/engines/claude_bridge.py --send-off-machine --port 8193 --model claude-haiku-5-5 --effort medium \
  --slots 4 --cap 5 --max-calls 1500 --log out/proving/e2e/calc-haiku-1/bridge
export SUB0SQUAD_HOME="$PWD/out/proving/e2e/calc-haiku-1/home" SUB0SQUAD_CLAUDE_BRIDGE=http://127.0.0.1:8193/v1
S="$PWD/out/build/dev/sub0squad"; ADAPTER="$PWD/validation/antigravity_sandbox/squad_adapter.py"; URL=http://127.0.0.1:8193/v1
"$S" up --no-portal --frontier owner_approved_run --approve-workflow w-000001 --approve-data public --approve-calls 400 \
  --approve-engine "claude=$ADAPTER" --approve-engine "plan=$URL"
"$S" do "$(cat docs/proving/element-runs/request-calculator-tiny.txt)" --agent llm --sandbox "$SUB0SQUAD_HOME/../sandbox" \
  --engine "claude=$ADAPTER,kind=cli-adapter,model=claude-haiku-5-5,ctx=200000,slots=4,offmachine=1" \
  --engine "plan=$URL,model=claude-haiku-5-5,ctx=200000,slots=4,offmachine=1" \
  --engine-for planner=plan --allow-off-machine --data-class public --max-tokens 16000 --repair-turns 2
python3 validation/run_kpis.py out/proving/e2e/calc-8 out/proving/e2e/calc-haiku-1
```

**Sonnet 5.6**: the same, with `--port 8194 --model claude-sonnet-5-6 --cap 40 --max-calls 1500`, run directory `calc-sonnet-1`,
`SUB0SQUAD_CLAUDE_BRIDGE` and `URL` on port 8194, and `model=claude-sonnet-5-6` in both engines. Run it only after the Haiku run's report has been
read.

Budget: `claude_bridge.py --port 8193 --budget-status` (no call). At the cap, the workflow pauses; `--adjust-budget --cap N` then
`sub0squad project resume w-000001` continues.

## Probe (2026-12-24, Haiku 5.5, claude 2.1.358, claude.ai sign-in)

The system prompt and the message reach the model whole, with no tools, project instructions, memory or git status. Prompt caching works: the second
and third calls read 3,795 of about 4,700 prompt tokens from cache, so decision 3 is not needed for caching. The command line also adds a "You are a
Claude agent" line, a block about the call's machine and the account's e-mail, and no option tried removes the last two lines with this sign-in; an API
key (`--bare`, or the Messages API) is the likely way. Sonnet 5.6 answers on this version.

## Choosing Claude from the ladder

Name each model as an engine on the one bridge and put the names on rungs (`--ladder FILE`, `ladder-1`; every field is described in
[multi-engine-backbone.md](../architecture/multi-engine-backbone.md#52-engine-ladder-configuration-ladder-1)). Workers climb their rungs: each rung takes its
`maxTaskAttempts`, then the next attempt runs on the rung above. The designer, planner, validator, architect, arbitrator and reviewer take their own
rungs, else the planner's, else the default's, never a command-line worker. Every role, these included, runs only an engine the owner's consent
permits; with none, the workflow pauses. `--engine-for` names a role's engine, ladder or not. The bridge calls the model each engine names, under its one
spend cap, and refuses a model it cannot price or that is not a Claude model. An engine whose model is a Claude model is off-machine whatever its
address. The engines (`haiku`, `sonnet` adapters for workers; `plan` for the other roles) and the ladder:

```json
{"schema": "ladder-1", "roles": {
  "default": [{"level": 0, "name": "haiku", "candidates": ["haiku"], "maxTaskAttempts": 2},
              {"level": 1, "name": "sonnet", "candidates": ["sonnet"]}],
  "planner": [{"level": 0, "name": "haiku", "candidates": ["plan"]}]}}
```

A local engine can take level 0 in the same way, with Claude only above it. Each hosted engine still needs its `--approve-engine` on the daemon.

## Cost estimates

These use calc-8's recorded tokens (4.66 M in, 0.51 M out, over 166 jobs, all prompts under 100 K tokens) at the 2026-12-24 list prices in
`prices.json`. "Cached" assumes half the prompt tokens are read from the cache and a tenth written to it, as qwen's cache share by role suggests.
Thinking is billed as output, so the high figure doubles the output.

| Run | Uncached | Cached | Cached, output doubled | Cap |
|---|---|---|---|---|
| Haiku 5.5 ($0.10 / $0.50, read $0.01, write $0.125) | $0.72 | $0.52 | $0.78 | $5, 1500 calls |
| Sonnet 5.6 ($2 / $10, read $0.10, write $2.50) | $14.4 | $10.2 | $15.3 | $40, 1500 calls |

calc-8 needed 61 passes for 10 items, with a rework share of 0.84. A more capable model should need fewer passes, so these figures are an upper
estimate for the same shape of run. Claude's tokenizer does not count qwen's text the same way. The real figures are those in the run's `run_kpis.py`
report. The command line reports a `total_cost_usd`. When the sign-in is a subscription rather than an API account, that figure is notional. The
budget charges the higher of that figure and the list price, so the cap holds either way.

## Owner approvals needed

1. Enabling a live frontier tier for these runs (status decision 2), and the data leaving the machine: public request, `--data-class public`.
2. The probe, then each run with its cap: Haiku first; Sonnet only after the Haiku report.
3. Optional: a Messages API transport for exact `cache_control` (up to 4 breakpoints, 1-hour TTL), streaming and server-side fallbacks. This needs
   installing the `anthropic` SDK and credentials, which are stop-and-ask items.
4. Whether a Claude worker should run as `kind=cli-claude`, the full Claude Code harness with canvas MCP locked to its attempt (finding 1, untested on
   a real `claude`), instead of the single-reply adapter. That is the "more extensible tooling" lane; the `need-tool` concerns from the Haiku run say
   whether it is needed.

## Unproven

- Whether the end of the system prompt is cached through the command line, and the share `Prefixes` wins (the probe and the Haiku run's report).
- `ClaudeCliBackend`'s new arguments against a real `claude` (permission behaviour, tool names, stdin).
- That the `need-tool` channel is used, and to what end.
- The cost figures above; they are estimates from qwen's tokens.
