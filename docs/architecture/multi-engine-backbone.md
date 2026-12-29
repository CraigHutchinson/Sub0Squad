# Multi-Engine & Ladder Backbone Architecture

**Status:** the owner-approved launch path is built (below). M5 evidence is per approved run. M6 owner-only portal mutations remain open.
**Related:** [project.md](../core/project.md) · [decisions.md](../core/decisions.md) · [components.md](components.md) · [process-design.md](process-design.md) · [ENGINE_ADAPTERS.md](../../validation/antigravity_sandbox/ENGINE_ADAPTERS.md) · [M0 Groundwork Brief](../sessions/multi-engine-backbone.md).

---

The [3D production and tennis workstream](../sessions/3d-production-tennis.md) proves role criteria and visual evidence on the existing ladder after the base Kit and organic assets are verified.

## 1. Purpose & Humble Engineering Stance

Sub0Squad's core direction is **"many small minds, one whole solution"** with **local engines as the default** and hosted/frontier models strictly opt-in ([project.md](../core/project.md)). Early prototyping assumed a binary world: one local OpenAI-compatible server (`Basalt` / `llama-server`) and a single notional frontier tier (originally prototyped around Claude, now represented by `OffMachinePolicy::stub`).

Recent multi-agent shootout work ([shootout](../proving/shootout/README.md), [ENGINE_ADAPTERS.md](../../validation/antigravity_sandbox/ENGINE_ADAPTERS.md)) demonstrated two things at once:
1. **Multi-vendor agentic engines are valuable** (e.g., local models, Claude Code, Codex/ChatGPT, Antigravity/Gemini, Copilot) when paired with Sub0Canvas folded views and deterministic harness gates.
2. **Every vendor CLI/engine has sharp, incompatible edges** — different tool schemas, auth models, hidden reviewer/guardian token usage, wrapper quirks (`F01`–`F19`), rate limits, and quota exhaustion modes.

This design proposes a **foundational simplification and unification** of Sub0Squad's execution and routing layer into a **Multi-Engine & Ladder Backbone** that:
- Treats **local and frontier engines uniformly** under one explicit capability, locality, and policy contract.
- Supports **configurable agent ladders** across engines and capability levels, with **horizontal fallback** (e.g. quota exhaustion, rate-limit, outage → sibling engine at the same level) and **vertical escalation** (e.g. repeated task failure or high complexity → stronger level, when permitted).
- **Unifies** the C++ `sub0squad` runtime and the Python MCP shootout harness (`validation/antigravity_sandbox/`) onto one adapter protocol, eliminating duplicated runner logic.

> [!IMPORTANT]
> **Humble Feasibility Principle:** Full multi-vendor automation may **not** be achievable for every target vendor (due to Terms of Service, interactive-only OAuth, lack of headless/MCP injection, or non-deterministic tool containment). This design therefore **refuses to assume viability**. Every vendor adapter is gated behind explicit **Prerequisite Checks (P1–P5)**; any vendor that fails a gate stays `unsupported` or `manual-only` rather than being hacked around.

---

## 2. Prerequisite & Gated Feasibility Checks (P1–P5)

Before writing production integration code for any external engine (Claude, Codex, Gemini/Antigravity, Copilot, or a new local backend), it must pass five objective gates. A failing gate is a **No-Go** for that adapter until the underlying vendor or platform gap is resolved.

| Gate | Question | Pass Criterion | Failure Outcome |
|---|---|---|---|
| **P1: Headless & Policy Viability** | Can it run non-interactively as a supervised child process under valid auth/licensing without UI popups or ToS violations? | Documented non-interactive CLI or API invocation; clean exit codes; explicit auth source check (never scraped or bypassed). | Mark vendor `manual-only` or `unsupported`; do not build an automated adapter. |
| **P2: Workspace & Canvas Containment** | Can the engine be scoped to the item's workspace/canvas write boundary and consume `sub0canvas_canvas` MCP (or native canvas turns) without mutating outside files? | Verified read/write containment in sandbox test; deterministic harness `gate` remains the sole judge of pass/fail. | Require read-only patch-proposal mode or reject for autonomous write rungs. |
| **P3: Fault & Quota Observability** | Can we deterministically distinguish **provider faults** (`quota_exhausted`, `rate_limited`, `auth_required`, `outage`, `timeout`) from **task failures** (bad code/tests)? | Adapter emits structured `FailureClass` from exit code + native JSON/rollout logs; replayable against recorded failure fixtures. | Engine cannot participate in automatic horizontal fallback (would misclassify task bugs as quota faults). |
| **P4: Honest Telemetry & Provenance** | Does the adapter report identity (`vendor`, `model`, `version`, `settings`) and usage without fabricating zeroes or mixing reviewer tokens? | Unavailable metrics explicitly reported as `unknown`/`null`; native artifacts preserved untouched in attempt dir; reviewer/guardian tokens separated. | Block from benchmark/ledger comparisons; allow only with `telemetry=partial` flag. |
| **P5: Owner-Gate & Safety Invariant** | Does the daemon enforce `offMachine` and `dataClass` boundaries so neither prompts, agents, nor MCP tools can silently send code off-machine? | Proven by L2/L5 unit tests: off-machine engines are rejected at admission unless owner-armed for that run; zero network calls in mock/local modes. | Hard blocker for the entire backbone milestone. |

### Initial Vendor Feasibility Matrix (Probed in M0, 2026-12-13)

| Engine / Family | Execution Mode | P1 Headless | P2 Containment / MCP | P3 Fault Signals | P4 Telemetry | M0 Probe Status |
|---|---|---|---|---|---|---|
| **Local OpenAI HTTP** (`Basalt`, `llama-server`) | `completion` (built-in C++23) | Proven | Proven (native canvas/fork) | HTTP status + `/slots` | Full tokens + timings | **Tier-0 Default (Proven)** |
| **Local Native** (`Sub0LlmEngine`) | `completion` (built-in C++23) | Planned | Native canvas/fork | Direct return codes | Full tokens + KV | **Planned** ([engine-registry-integration.md](../sessions/engine-registry-integration.md)) |
| **Claude Code CLI** (`claude 2.1.322`) | `cli-agent` (native C++23 target) | **P1 Pass (`--help`)**: `-p/--print` skips trust prompt; `--bare` isolates hooks/plugins/keychain; `--no-session-persistence`, `--max-budget-usd` | **P2 Pass (`--help`)**: `--strict-mcp-config --mcp-config`, `--tools ""`, `--allowedTools` / `--disallowedTools`, `--restricted`, `--permission-mode` | Needs fixture proof (stderr + `stream-json` error/rate-limit events) | Needs fixture proof (`--output-format stream-json` / `json` usage) | **Go for M3 C++23 Backend (Pending P3/P4 fixture replay)** |
| **Codex CLI** (`codex exec`) | `cli-agent` (native C++23 target) | Proven in shootout (#24); `not-installed` on current host | Partial (MCP + workspace sandbox; F01–F19 tracked) | JSONL rollout + stderr (needs structured fixture proofs) | Partial (`codex_rollout_metrics.py`; separates reviewer) | **Candidate #1 (Host absent; proven in PR #24)** |
| **Gemini CLI / Antigravity (`agy` 1.5.29)** | `gemini_bridge.py` (`agy --input-format stream-json`) / IDE subagent | **P1 Pass (`agy` 1.5.29)**: headless `stream-json` stdin/stdout; exact `<base>-<effort>` slug required (no `--effort` with suffixed `--model`). `gemini` CLI not installed. | **P2 Pass (bridge)**: text-only strict deny; image calls decode data-URIs into isolated `cwd` with `read_file` only. Antigravity MCP proven (`M7` -67.7%). | **P3 Pass**: `RESOURCE_EXHAUSTED`, five-hour/weekly limits, 429, auth, timeout mapped (`test_gemini_bridge`, `test_failure_class`). | **P4 Pass (tokens)**: `input` + `cache_read` + `output` (incl. thinking); USD notional from `prices.json` (no billed USD from `agy`). | **Bridge + `gemini-4-hydrogen-low` smoke run proven** ([review](../sessions/gemini-endpoint-review-2026-12-26.md)) |
| **GitHub Copilot CLI** | `cli-agent` (gated P1) | `not-installed` on host (`gh extension list`: none) | Unknown | Unknown | Unknown | **Not-installed (Gated on P1)** |
| **Direct Hosted APIs** (Anthropic/OpenAI/Gemini HTTP) | `completion` (optional C++23) | Proven protocol | Native canvas/fork | Explicit HTTP 429/401/5xx + headers | Exact API usage | **Deferred** (needs TLS/Boost.Beast + owner opt-in) |

---

## 3. Original constraints

The original design had four constraints that motivated the shared worker contract.

1. **`EngineProfile` (`include/sub0squad/engine.hpp`, `src/engine.cpp`) conflates four concerns:**
   - Transport (`http://` loopback only — `parseUrl` hard-rejects anything else),
   - Model sampling knobs (Qwen-specific `topK`, `minP`, `presencePenalty`, `reasoningEffort`),
   - Local server slot leasing (`slot`, `kLeaseSlot`, `/slots`),
   - Data-boundary policy (`offMachine`, `leavesMachine()`).
2. The original single fallback engine could not express sibling pools or role-specific ladders.
3. Provider outages consumed task attempts because the policy had no separate provider failure class.
4. The Python shootout runner duplicated process supervision and lacked a shared outcome schema.

The manager now chooses from per-role ladders. The reference stub stays local. CLI adapters use the same attempt directories and gates as completion workers. Shootout workers run through `cli-agent --supervise` with Sub0Platform managing the process group. The scenario runner retains the native output streams and validates the deliverable independently of the worker exit status.

---

## 4. Target Architecture: The Unified Engine & Ladder Backbone

### 4.1 The Core Unifying Insight: Two Engine Modes, One Worker Contract

A local `llama-server` and an external `claude`/`codex` CLI do **not** share a turn-level HTTP chat API — trying to force an autonomous CLI agent behind `chatCompleteMessages()` breaks its native loop, tool handling, and session accounting. Conversely, forcing a local model behind a Python subprocess wrapper throws away prompt caching, `StreamGuard` early abort, and sub-millisecond slot leasing.

The true unifying seam is **one level up**, at the **Worker Execution Contract (`WorkerTask` → `WorkerOutcome`)**:

- **Mode A — `completion` (C++23, Sub0Squad owns the turn loop):** Local HTTP servers (`Basalt`, `llama-server`), future `Sub0LlmEngine`, or optional direct HTTP APIs (via Boost.Beast per ADR #11). Sub0Squad's `CanvasWorker` drives turns, prompt caching, `StreamGuard`, and prechecks in-process.
- **Mode B — `cli-agent` (External vendor CLI owns the inner loop):** `codex`, `claude`, `gemini`, `copilot`, or `mock-cli-agent`. **C++23 native adapters are preferred where viable** (built into the single `sub0squad` binary per ADR #2, using `Sub0Platform` process-group/job-object teardown per ADR #13, direct `sub0canvas::` pre-folding, and `simdjson` streaming JSONL parsing with zero interpreter startup overhead). An optional language-agnostic subprocess seam (`engine-adapter-1`) remains available for M0 prototyping, rapidly churning vendor CLIs, third-party plugins, and unifying `validation/antigravity_sandbox/` until a vendor adapter stabilizes and is promoted to native C++23.

Both modes produce the **identical** outputs: modified files in `pass-N/out/`, structured `WorkerOutcome` (including `FailureClass` and honest `UsageTelemetry`), and `run_store` (`control` + `bench` + `activity.touch@1`) records. **Sub0Squad's deterministic `gate` job remains the sole judge of correctness for both modes.**

```mermaid
flowchart TD
    subgraph L6["L6 Presentation (CLI / Portal)"]
        CLI["sub0squad CLI & Portal Controls"]
        OwnerGate["Owner Off-Machine Arming (Portal / Explicit Run Flag)"]
    end

    subgraph L5["L5 Orchestration (Daemon)"]
        WFExec["Daemon Workflow Executor"]
        Lease["Resource & Concurrency Arbiter"]
        Safety["Admission & Off-Machine Policy Gate"]
    end

    subgraph L2["L2 Domain (Pure, Deterministic, Zero I/O)"]
        Ladder["EngineLadder (Rungs & Sibling Pools)"]
        Health["EngineHealthState (Circuit Breaker from Journal)"]
        Router["Two-Axis Router (Horizontal Fallback + Vertical Escalation)"]
        Faults["FailureClass Taxonomy (Provider vs Task vs Harness)"]
        Spec["EngineSpec & OffMachinePolicy"]
    end

    subgraph L4["L4 Agents (Unified C++23 Worker Execution)"]
        Dispatch["WorkerRunner (IWorkerBackend: WorkerTask -> WorkerOutcome)"]
        Native["CompletionBackend (C++23: canvas / fork / session)"]
        NativeCli["NativeCliBackend (C++23 + Sub0Platform + simdjson)"]
        ExtCli["ExternalAdapterBackend (optional engine-adapter-1 seam)"]
    end

    subgraph Vendors["Vendor CLIs & Prototyping Adapters (Supervised via L1 shim + Sub0Platform)"]
        MockAd["mock-cli / mock-adapter (CTest zero-model proof)"]
        CodexAd["codex CLI (native C++23 parser; unifies shootout)"]
        ClaudeAd["claude CLI (gated P1-P5 -> native C++23)"]
        GeminiAd["gemini CLI (gated P1-P5 -> native C++23)"]
    end

    CLI --> WFExec
    OwnerGate --> Safety
    WFExec --> Router
    Router --> Ladder
    Router --> Health
    Router --> Faults
    Router --> Spec
    WFExec --> Safety
    Safety --> Lease
    Lease --> Dispatch
    Dispatch --> Native
    Dispatch --> NativeCli
    Dispatch --> ExtCli
    NativeCli --> MockAd
    NativeCli --> CodexAd
    NativeCli --> ClaudeAd
    NativeCli --> GeminiAd
    ExtCli -.->|prototype / 3rd-party| MockAd
```

### 4.2 Module Responsibilities & Layer Placement

Every new unit obeys `cmake/CheckLayers.cmake` (strict downward-only includes, OS calls strictly in `Sub0Platform`, `simdjson` hidden from public headers, C++23 `std::format`):

| Layer | New / Refactored Unit | Single Responsibility | Testability |
|---|---|---|---|
| **L2 `domain`** | `engine_spec` (evolves `engine.hpp`) | Pure data model `EngineSpec`: identity, `mode` (`completion` \| `cli-agent` \| `mock`), `locality` (`local` \| `off-machine`), capabilities, `dataClasses`, `concurrencyCap`, `costClass`, JSON/CLI parse. **No HTTP/networking code.** | Pure unit tests (`test_engine_spec`) |
| **L2 `domain`** | `failure_class` (evolves `attempt_failure.hpp`) | Typed `FailureClass` enum split into `ProviderFault`, `TaskFault`, `HarnessFault`, plus retryability and circuit-breaker hints. | Pure unit tests (`test_failure_class`) |
| **L2 `domain`** | `engine_ladder` (new) | `LadderSpec` (`ladder-1` JSON): per-role ordered rungs, sibling candidate pools, horizontal/vertical transition rules, per-run budget caps, `OffMachinePolicy`. | Pure unit tests (`test_engine_ladder`) |
| **L2 `domain`** | `engine_health` (new) | Pure `EngineHealthStore` rebuilt from `Journal` records (`engine.fault`, `engine.recovered`, `engine.disabled`): cooldown timers, quota-exhausted latches, deterministic `isEligible(engineId, now)`. | Pure replay tests (`test_engine_health`) |
| **L2 `domain`** | `policy` (refactored) | Two-axis decision seam: separates **Horizontal Routing** (provider fault → sibling engine or pause, zero task-attempt cost) from **Vertical Escalation** (task fault → retry/mend/decompose/next rung). | Golden action tests (`test_policy`, `test_workflow`) |
| **L4 `agents`** | `http_completion` (split from `engine.cpp`) | OpenAI-compatible HTTP client, SSE streaming, `StreamGuard`, `/slots` probe (isolated so Boost.Beast swap is localized). | Loopback mock HTTP tests |
| **L4 `agents`** | `worker_contract` (new) | Unified `WorkerTask` (`agent-task-1`) and `WorkerOutcome` (`agent-outcome-1`) structs + `run_store` recording helper shared by both `completion` and `cli-agent` workers. | Pure serialization + store coverage tests |
| **L4 `agents`** | `cli_backend` (new, C++23) | Native C++23 CLI backend (`NativeCliBackend`) + optional `ExternalAdapterBackend` (`engine-adapter-1`). Spawns vendor CLI via `Sub0Platform`/`shim`, builds pre-folded `sub0canvas::` context in-process, parses JSONL/stdout via `simdjson`, preserves native artifacts, and emits `WorkerOutcome`. | Recorded-fixture + fake-CLI tests (`test_cli_backend`) with zero network/model calls |
| **L5 `orchestration`** | `daemon_workflow` & `daemon_governance` | Enforces `OffMachinePolicy` at job admission, records `engine.fault` journal events, updates `EngineHealthStore`, schedules engine leases by `EngineSpec::id` (not raw URL), and releases/re-acquires leases cleanly across horizontal failover hops. | Daemon e2e tests (`test_e2e`, `test_ladder_failover`) |

---

## 5. Core Contracts & Schemas

### 5.1 Two-Axis Failure Taxonomy (`FailureClass`)

Separating **why the engine failed** from **why the work failed** is the foundation of reliable multi-engine failover:

| Category | `FailureClass` Values | Burns Task Attempt? | Router Action |
|---|---|---|---|
| **Provider Fault** | `quota_exhausted`, `rate_limited`, `auth_required`, `engine_unavailable`, `engine_timeout`, `protocol_error`, `adapter_missing` | **No** (bounded by a separate `maxProviderRetries` guard) | Update `EngineHealthStore` (`cooldown` on `rate_limited`/`unavailable`, `exhausted` on `quota_exhausted`/`auth_required`); select next healthy sibling in the same rung; if none remain, check lower-cost/fallback rung or **pause** (GW13) with an owner inbox request. |
| **Task Fault** | `compile_error`, `test_failure`, `interface_gap`, `near_pass`, `stuck_near_pass`, `oversize`, `format_error`, `scope_violation`, `unaccepted_section` | **Yes** | Standard Squad self-healing ladder: mend → local retry → `think` / `sections` / `decompose` → `reviseTests` / `rearchitect` → **vertical escalation** to next rung (if allowed). |
| **Harness Fault** | `harness_defect`, `workspace_corrupt`, `provider_refused` (the request was refused under the provider's usage policy: not asked again, no engine penalty) | **No** | Loud failure / pause for owner; never silently retried on a more expensive frontier engine. |

### 5.2 Engine Ladder Configuration (`ladder-1`)

A ladder is plain data (stored in `WorkflowSpec` and journaled so every run is reproducible and auditable):

```json
{
  "schema": "ladder-1",
  "defaults": {
    "maxProviderHopsPerAttempt": 3,
    "allowDegradeOnExhaustion": true,
    "pauseWhenAllExhausted": true
  },
  "roles": {
    "default": [
      {"level": 0, "name": "local", "candidates": ["qwen-local"], "maxTaskAttempts": 3},
      {"level": 1, "name": "haiku", "requiresOffMachine": true, "candidates": ["haiku"], "maxTaskAttempts": 2},
      {"level": 2, "name": "sonnet", "requiresOffMachine": true, "candidates": ["sonnet"]}
    ],
    "planner": [
      {"level": 0, "name": "hosted planner", "requiresOffMachine": true, "candidates": ["plan-sonnet", "plan-local"]}
    ]
  }
}
```

**What each field does** (`LadderSpec`, the one parser; a field it does not know is refused, so a typo or a retired setting cannot pass for one that runs):

- **`roles`:** a worker role (`author`, `author.DISCIPLINE`, `test-author`) climbs its own rungs, else the `default` ones. A role that completes chat
  (`designer`, `planner`, `validator`, `architect`, `arbitrator`, `reviewer`) climbs its own, else the `planner`'s, else the `default` ones, and never takes a
  command-line worker from them. A worker reaches a hosted model only through a command-line adapter (its calls are reserved one by one
  against the owner's approval), so it never takes a hosted completion URL. A role's own rungs that name an engine it cannot run are refused at submit; the
  `default` rungs serve both kinds of role, each taking the first candidate it can run. A route (`--engine-for ROLE=NAME`) names its role's engine whatever
  the ladder says.
- **`candidates`:** engine names, tried in order: the first that is healthy (`EngineHealthStore`) and permitted under the owner's consent serves; a provider
  fault hops to the next on the same attempt (a hop spends no task attempt).
- **`maxTaskAttempts`:** the task attempts an item spends on the rung before its next attempt climbs to the next rung; the last rung takes the rest. Each
  `engine` strategy the manager applies (when the decision ladder is spent) climbs one rung more.
- **`requiresOffMachine`:** treat every candidate as off-machine, so it needs the owner's consent whatever its profile says. (A profile whose model is a Claude
  model, `kind=cli-claude`, `offmachine=1` or a non-loopback host is off-machine anyway.)
- **`defaults.maxProviderHopsPerAttempt`:** hops to a sibling before an attempt pauses for the owner.
- **`defaults.allowDegradeOnExhaustion`:** with no engine free at the item's rung or above (out of consent, exhausted, disabled), a lower rung serves rather than none.
- **`defaults.pauseWhenAllExhausted`:** with no engine free on any rung, the workflow pauses for the owner (enable, approve or reset one, then `project resume`)
  rather than failing.

`project status` shows the rung each active author job runs on (`activeLadderRung`: level, name, engine), and the run manifest keeps the whole ladder.
Horizontal failover, cooldowns and leases are as follows. Engine leases key on the engine's name (never raw endpoint strings) for workers. When a job ends with a
`ProviderFault` on engine A, its lease releases immediately, `engine.fault` is journaled, and the next `advance()` tick enqueues a fresh job on engine B. Because both
`WorkflowStore` and `EngineHealthStore` are pure journal projections, daemon restarts mid-failover replay identically. `maxProviderHopsPerAttempt`, the per-pass
provider retry bound and the pass budget bound failover when every provider degrades.

### 5.3 C++23 Native CLI Backends & Optional `engine-adapter-1` Seam

**C++23 is the primary implementation language for the backbone and viable vendor adapters** (preserving ADR #2's single multi-call binary, ADR #13's `Sub0Platform` Linux+Windows process-group/job-object teardown, zero Python startup overhead, direct in-process `sub0canvas::` pre-folding, and `simdjson` streaming JSONL parsing).

1. **Native C++23 CLI Backends (Production Default for Stable Vendors):**
   - Implement `IWorkerBackend` in L4 (`src/cli_backend.cpp` + per-vendor parser modules, e.g. `cli_codex.cpp`, `cli_claude.cpp`, gated by P1–P4).
   - Provide `probe()` (used by `sub0squad doctor`/`preflight` without spending tokens) and `run(WorkerTask)` -> `WorkerOutcome`.
   - Preserve unmodified stdout/stderr/rollout artifacts in `pass-N/`, parse vendor JSONL streams via `simdjson` (never exposing `simdjson` in public headers), separate reviewer/guardian usage from worker usage, and map unavailable metrics to `std::nullopt` (`null` in JSON — never `0`).
2. **Optional External Adapter Protocol (`engine-adapter-1`, Prototyping & Escape Hatch):**
   - For M0 feasibility probes, rapidly churning CLIs, third-party plugins, or unifying `validation/antigravity_sandbox/`, a registered manifest (`adapters/<name>.json`) may point to an external executable implementing `probe` and `run --task <task.json> --out <outcome.json>` over the identical `agent-task-1` / `agent-outcome-1` JSON schemas.
   - **Promotion path (No Legacy):** Once a vendor CLI passes P1–P4 and stabilizes in practice, promote its command builder and JSONL normalizer into a native C++23 L4 backend unit and delete the temporary wrapper.
3. **Process & Resource Safety:** All `cli-agent` jobs run under `sub0squad`'s `shim` + `supervisor` (`Sub0Platform` process-group / Windows Job Object teardown, `wallSeconds`, `memoryMiB`, `leaseResource`), retiring POSIX-only `os.killpg` helpers.

### 5.4 Safety, Data-Class & Off-Machine Governance (Strengthening ADR #6)

To honor [decisions.md](../core/decisions.md) (#6) and [status.md](../core/status.md#5-standing-rules) ("Nothing leaves the machine"):
- **Default is strictly local:** `OffMachinePolicy::off` is the daemon default. Any rung with `requiresOffMachine: true` or any `EngineSpec` with `locality == off-machine` is filtered out at admission unless explicitly authorized.
- **Explicit owner arming:** Enabling off-machine engines requires an explicit owner action (daemon/portal control or explicit owner CLI consent flag scoped to a run) specifying:
  1. `allowedEngines`: explicit allowlist of engine IDs (no wildcards),
  2. `allowedDataClasses`: e.g. `["public", "synthetic"]` (blocking `private` repos by default),
  3. `budgetCap`: hard cap on off-machine calls and/or estimated cost per workflow.
- **Unforgeable boundary:** Agents, MCP tools, `WorkflowSpec` JSON submitted without owner arming, and prompt instructions **cannot** flip `OffMachinePolicy`. Refused off-machine escalations record a clear decision reason (`"off-machine policy is off"`) rather than silently failing or leaking.

---

## 6. Iterative Building Blocks & Milestones (M0–M6)

Each milestone is independently testable, lands with **tests seen failing first**, keeps new behavior **off by default** until proven, and passes a Go/No-Go gate before the next milestone begins.

### Milestone M0 — Feasibility Probes & Protocol Groundwork (Zero C++ Risk)
- **Goal:** Empirically test Gates **P1–P4** for target vendor CLIs and lock the `engine-adapter-1` JSON schemas before writing C++ integration code.
- **Building Blocks:**
  1. Define JSON schemas and fixtures for `engine-spec-1`, `ladder-1`, `agent-task-1`, and `agent-outcome-1`.
  2. Run non-invasive `probe` feasibility checks (version, headless flags, MCP injection support, error/quota output shape) for **Codex CLI**, **Claude Code CLI**, **Gemini CLI**, and **Copilot CLI** on the host (read-only/local checks only; no off-machine code uploads without explicit owner run approval).
  3. Refactor `validation/antigravity_sandbox/codex_ledger_shootout.py` to emit `agent-outcome-1` as the reference adapter proof, backed by fake-adapter unit tests.
- **Go/No-Go Gate:** Updated Vendor Feasibility Matrix with explicit Pass/Fail per P1–P4; at least one real CLI adapter (Codex) and one fake adapter (`mock-adapter`) pass all schema and failure-classification replay tests.

### Milestone M1 — Pure Domain Backbone (L2: `engine_spec`, `failure_class`, `engine_ladder`, `engine_health`)
- **Goal:** Build and exhaustively unit-test the pure-data multi-engine & ladder brain with **zero I/O and zero model calls**.
- **Building Blocks:**
  1. Split `EngineSpec` data model out of `engine.hpp`/`engine.cpp` (keep `http_completion` separate in L4).
  2. Introduce typed `FailureClass` (`ProviderFault` vs `TaskFault` vs `HarnessFault`) in L2, replacing free-form strings in `attempt_failure.hpp`.
  3. Implement `LadderSpec` (`ladder-1`) parser/validator and default-ladder synthesizer (backwards-compatible with current `--engine` CLI args).
  4. Implement `EngineHealthStore` (journal-rebuilt circuit breaker: `healthy` / `cooldown` / `exhausted` / `disabled`).
- **Proof:** `test_engine_spec`, `test_failure_class`, `test_engine_ladder`, `test_engine_health` passing in `smoke` tier; `layering` and `link_domain` clean.

### Milestone M2 — Two-Axis Router & Off-Machine Safety Gate (L2 `policy` + L5 `daemon`)
- **Goal:** Replace the binary tier and single fallback with the two-axis router and enforce `OffMachinePolicy` at daemon admission.
- **Building Blocks:**
  1. Refactor `RulePolicy::decide()` and `WorkflowStore` to route across `LadderSpec` + `EngineHealthStore`:
     - Provider faults hop horizontally to sibling engines without spending task attempts; all-exhausted pauses cleanly (GW13).
     - Task faults follow the existing self-healing ladder and climb vertically when permitted.
  2. Add `engine.fault` / `engine.recovered` journal records and daemon admission checks for `OffMachinePolicy` (`off` | `stub` | `owner_approved_run`).
- **Proof:** Deterministic fault-injection CTest suite (`test_ladder_failover`):
  - Quota exhaustion on Engine A → automatic horizontal failover to Engine B → passes gate with 0 wasted task attempts.
  - All engines in rung rate-limited → workflow pauses cleanly and resumes when cooldown expires.
  - Off-machine rung blocked when `OffMachinePolicy::off` even if requested in spec.

### Milestone M3 — Unified C++23 `WorkerOutcome` & `cli-agent` Backend (L4 `agents`)
- **Goal:** Unify `completion` workers and `cli-agent` backends behind one C++23 `IWorkerBackend` / `WorkerRunner` contract and full `run_store` traceability.
- **Building Blocks:**
  1. Extract shared `WorkerOutcome` + `run_store` recording helper from `llm_agent.cpp`, `canvas_agent.cpp`, and `fork.cpp`.
  2. Implement `cli_backend` in L4 (`sub0squad cli-agent`, C++23 + `Sub0Platform` + `simdjson`):
     - `NativeCliBackend` with direct in-process `sub0canvas::` pre-folding, MCP config generation, and native JSONL parsers for P1–P4-proven vendors (starting with `codex` and `mock-cli`).
     - `ExternalAdapterBackend` (`engine-adapter-1`) as the optional subprocess escape hatch for experimental/third-party adapters.
  3. Wire `sub0squad doctor` and `sub0squad preflight` to call each configured backend's `probe()`.
- **Proof:** `test_cli_backend` using recorded fixtures + `mock-cli` (simulating success, compile failure, `quota_exhausted`, `rate_limited`, timeout kill via `Sub0Platform`, and `unknown` telemetry) + `sub0squad run coverage` asserting zero unaccounted calls.

### Milestone M4 — Unify MCP Shootout onto the Backbone
- **Goal:** Eliminate the split between `validation/antigravity_sandbox/` and `sub0squad`.
- **Building Blocks:**
  1. Point the MCP shootout harness at `engine-adapter-1` adapters (Codex adapter + mock adapter), retiring duplicate process-spawning code in `shootout_engine.py`.
  2. Prove Scenario 1 and Scenario 2 end-to-end with `sub0squad` supervising the adapter and running the deterministic verifier.
- **Proof:** `test_agent_multi_sandbox` and `shootout.py replay` green; zero duplicated runner code.

### Milestone M5 — First Multi-Vendor Live Ladder Proof (Owner-Gated)
- **Goal:** Prove a real multi-engine ladder on a synthetic, non-private fixture (e.g., `S2-order-ledger` or calculator) **only with explicit owner opt-in**.
- **Building Blocks:**
  1. Configure a 2- or 3-rung ladder (e.g., `L0: local Basalt 35B` → `L1: Codex CLI` / `Claude Code CLI` with simulated or real failover).
  2. Measure end-to-end token cost, wall time, failover latency, and `run coverage` across engines.
  3. Add additional adapters (Claude, Gemini CLI, Copilot) **strictly one by one**, each gated by its M0 P1–P4 pass record.
- **Proof:** Recorded evidence in `docs/proving/`, zero secret leakage, honest `unknown` fields where vendor hides metrics.

### Milestone M6 — Portal & Operator Ergonomics (L6 `presentation`)
- **Goal:** Surface engine health, ladder state, quota cooldowns, and owner off-machine arming in the Sub0Canvas Front Door portal.
- **Building Blocks:**
  1. Expose `engineHealth` and active ladder rung per item via `portal_provider` RPC.
  2. Add owner-only portal control to arm/disarm `OffMachinePolicy` per run and manually reset/disable an engine in the circuit breaker.
- **Proof:** `test_portal` and `test_portal_page` (Node) passing.

---

### Owner-approved hosted launch *(owner, 2026-12-14)*

The owner approved hosted workers for the ladder, with an extensible worker engine. One gate, `hostedLaunchPermitted`,
decides every hosted worker launch, in the mock fixture and in a live run:

- The job is a `cli-agent` job: `engine-adapter-1` (any program speaking `probe` and `run`) or a known vendor CLI. A new
  vendor is a new adapter or backend, not a new gate.
- The daemon was started with `--frontier owner_approved_run` for this workflow ID, naming each engine **and its exact
  program or URL**, the data class (never `private`) and a call limit. Restarting needs the owner's flags again.
- Each launch reserves one of those calls, counted from the journal. Hosted completion workers stay refused.

[squad_adapter.py](../../validation/antigravity_sandbox/squad_adapter.py) is the first live adapter: one request per job,
Qwen, Claude and Gemini each through its capped loopback bridge. It sends `promptText` as Squad wrote it and applies an
edit in the reply to `currentFiles`, the files to write as that text shows them; it reads nothing of the project itself. A finished
reply that leaves out a file the worker wrote on an earlier pass, in its draft or as accepted (`earlierWork`), keeps that file as it was.

Still open: these flags are on the ordinary command line, so they state the owner's consent but cannot prove who typed it
(the plan below); planning jobs on a hosted completion engine are not counted against the call limit (meter them, as the
Qwen bridge does); an approved program is bound by path, not content.

### M6 operator boundary and verification plan

The live daemon supplies `engineHealth`, item `activeLadderRung` and
`offMachineBudget` through the existing runs state RPC. An active rung refers
to an outstanding agent lease. Ambiguous mappings and completed attempts have
a null rung. Eligibility describes the circuit breaker only. Authorization is
checked separately. Fault details stay out of the health projection.

A grant must match the workflow ID, engine and data class and carry a positive
limit. A hosted CLI job reserves one invocation as it is scheduled. Other
items in that pass see the reservation immediately. Journal replay counts
every marked submission, including cancelled and failed attempts. Never
refund a reservation when provider consumption is unknown. This bounds
worker invocations only. A vendor CLI can make several requests internally.
Hosted completion workers cannot use this accounting model.

**Mock proof.** `test_portal` embeds a daemon with a pinned fixture adapter and an independent confirmation callback for synthetic ladders. It exercises denial, arm, disarm, disable, reset and one reserved invocation followed by local fallback. Restart drops grants. Production has no switch to install the callback.

**Provisional owner controls.** Keep arming, disarming, reset and disable
unavailable on the ordinary agent-accessible command surface. Loopback,
same-origin checks and a prepare token establish no owner identity. Before
enabling mutations, implement and test the following sequence.

1. The portal proposes a change. The daemon binds a short-lived, single-use
   challenge to the immutable run configuration, target engine identities,
   allowed data classes, remaining budget and operation. Show the owner all
   affected runs for a shared breaker change.
2. Require independent confirmation on an owner-controlled channel inaccessible
   to workers. Reject expired, altered or replayed challenges. A submitted
   workflow ID or executable path alone cannot confer authority. Bind the
   adapter to a trusted owner registry and verify the actual data class.
3. Serialize the change with job admission. Journal the operation and scope
   without secrets. Recheck before spawn and resume, including after daemon
   recovery. Disarm blocks queued launches and retries. Explicitly account
   for in-flight workers. A restart must not reinstate a live grant.
4. Require a provider-enforced per-request cap or a metered transport before
   claiming a hard provider-call limit. Exercise parallel admission, replay,
   revocation and agent impersonation with synthetic adapters first.

See the [single-call evidence](../proving/shootout/runners/codex-cli.md).
It grants no further authority.

## 7. Open Owner Decisions (Stop-and-Ask)

Per [status.md](../core/status.md#5-standing-rules), the following decisions require explicit owner sign-off before execution crosses their boundary:

1. **Architecture Review Gate:** Treat this design as provisional until reviewed by an Opus-class agent and approved by the owner.
2. **Backbone & Adapter Implementation Language *(Settled by owner, 2026-12-13)*:** Prefer **C++23** for the performance backbone and viable native CLI adapters (`NativeCliBackend` using `Sub0Platform` + `simdjson` + in-process `sub0canvas::`), keeping the `engine-adapter-1` subprocess seam only for M0 prototyping, shootout unification, and third-party extensibility, with a promotion path to native C++23 once a vendor CLI stabilizes.
3. **Live Off-Machine Opt-In (Stop-and-Ask):** No live cloud/frontier calls will be enabled or executed in M0–M4. Enabling M5 requires explicit owner approval for that specific run and synthetic fixture.
