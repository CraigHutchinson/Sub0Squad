# Follow-up Session: Multi-Engine Backbone (M4–M6)

Status: M0–M3 C++23 core landed (`183431d`); M4–M6 open (2026-12-13). Architecture: [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md). Backlog: [../core/backlog.md](../core/backlog.md).

## Landed Baseline (`183431d`)

- **M0 (`b32c2fe`):** Read-only CLI probes (`claude 2.1.322` P1/P2 pass; `codex`/`gemini`/`copilot` absent on dev host), Python stdlib schema validators (`validation/antigravity_sandbox/engine_adapter_schema.py`), `mock_adapter.py`, and `test_engine_adapter_schema`.
- **M1 (`e7ecfcd`):** Pure C++23 L2 domain units `failure_class`, `engine_ladder` (`LadderSpec`, `OffMachineAuthorization`), and `engine_health` (`EngineHealthStore`) with `test_failure_class`, `test_engine_ladder`, `test_engine_health`.
- **M2 (`4ec7df0`):** Two-axis `RulePolicy` (`Action::failover`, `Action::pause`), `WorkflowSpec::resolveEngine`, and L5 daemon `OffMachineAuthorization` admission checks (`test_ladder_failover`).
- **M3 (`295993b`, `637ed5e`, `183431d`):** L4 `worker_contract` (`IWorkerBackend`, `UsageTelemetry` preserving `nullopt`), `cli_backend` (`ExternalAdapterBackend`, `ClaudeCliBackend`, `parseCodexJsonl`, `sub0squad cli-agent` + `RunStoreWriter`), L5 `daemon_jobs` `engine.fault`/`engine.recovered` journaling, L2 `advanceItems` two-axis context, and Test 7 multi-hop `advance()` failover→pause proof.

*(Standing rules: C++23, no `simdjson`/`<format>` in public headers, OS calls only in `Sub0Platform`, zero live off-machine calls without explicit owner run approval, no `Sub0Pipeline`/`Sub0Pub` changes.)*

## Next Steps

### M4 — Shootout Unification, `doctor`/`preflight` Probes & Legacy Cleanup

1. **Dispatch `cli-agent` from `agentJob()` (`src/workflow.cpp`, `src/engine.cpp`):**
   - Support `engine.kind` values `"cli-claude"` and `"cli-adapter"` (alongside `"external-server"` / `"spawned-server"`) in `EngineProfile` and `agentJob()`.
   - When a ladder resolves a CLI-kind engine, build `JobSpec` invoking `sub0squad cli-agent --backend <claude|adapter> ... --workflow-dir ... --item ... --attempt ...` so daemon-managed workflows drive CLI backends identically to `llm-agent`.
   - Add a `mock` / `cli-adapter` daemon e2e test in `tests/test_ladder_failover.cpp` or `tests/test_e2e.cpp` proving real daemon `jobFinished` → `engine.fault` → horizontal failover → pass without burning task attempts.
2. **Backend Probes in `doctor` / `preflight` (`src/first_use.cpp`):**
   - Wire `sub0squad doctor` and `sub0squad preflight` to run `ClaudeCliBackend::probe()` / `ExternalAdapterBackend::probe()` for any configured CLI engines (without spending tokens) and surface `ready` / `missingPrereqs`.
3. **Unify Shootout Runner (`validation/antigravity_sandbox/`):**
   - Route `shootout_engine.py` and `codex_ledger_shootout.py` worker invocations through `sub0squad cli-agent` / `agent-outcome-1` (retiring duplicate POSIX-only `os.killpg` supervision in `shootout_engine.py` once `test_agent_multi_sandbox`, `test_shootout_engine`, and `test_codex_ledger_shootout` pass).
4. **Retire Legacy Binary-Tier Scaffolding (No Legacy):**
   - Migrate remaining golden tests (`test_policy`, `test_workflow*`, `tests/data/actions/*`) from `WorkflowSpec::fallbackEngine` and binary `FrontierMode` onto `LadderSpec` + `OffMachinePolicy`, then delete `fallbackEngine` and `FrontierMode` once all tests pass.

### M5 — Owner-Gated Multi-Vendor Live Ladder Proof (**Stop-and-Ask**)

- **Hard gate:** Do **not** run without explicit owner approval for that specific run and a synthetic/non-private fixture (e.g., `S2-order-ledger` or calculator).
- On a host where `codex`, `gemini`, and/or `copilot` are installed, run read-only M0 probes to complete P1–P4 in [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md#initial-vendor-feasibility-matrix-probed-in-m0-2026-12-13); promote P1–P4-passing parsers (`parseCodexJsonl` → `CodexCliBackend`, etc.) into native C++23 L4 units.
- Execute a 2- or 3-rung multi-vendor ladder (local Basalt → Claude/Codex) and record tokens, wall time, failover latency, and `run coverage` evidence in `docs/proving/`.

### M6 — Portal & Operator Ergonomics (`src/portal_provider.cpp`, `web/squad-boot.js`)

- Expose `engineHealth` (`status`, `consecutiveFaults`, `untilSec`, `lastFault`) and active ladder rung per item via `portal_provider` RPC.
- Add owner-only portal controls to arm/disarm `OffMachineAuthorization` per run (`allowedEngines`, `allowedDataClasses`, `maxCalls`) and reset/disable an engine in `EngineHealthStore`.
- *(Note: `test_portal` has a pre-existing failure on `main` since `b1db68c` — diagnose/fix or keep clean when editing portal.)*

## Verification & Done Means

```sh
. scripts/dev-env.sh
/snap/cmake/1587/bin/cmake -S . -B out/build/dev -G Ninja
nice /snap/cmake/1587/bin/cmake --build out/build/dev -j2
ulimit -u $(( $(ps -u "$USER" -L --no-headers | wc -l) + 400 ))
/snap/cmake/1587/bin/ctest --test-dir out/build/dev -R "build_current|layering|link_.*|test_cli_backend|test_failure_class|test_engine_ladder|test_engine_health|test_ladder_failover|test_policy|test_workflow|test_workflow_stages|test_workflow_mends|test_backbone|test_e2e|test_cli_docs|test_topic|test_engine_adapter_schema|test_shootout_engine|test_codex_ledger_shootout|test_agent_multi_sandbox" --output-on-failure -j1
python3 validation/antigravity_sandbox/check_cli_docs.py
```

- **Done (M4):** `agentJob()` dispatches `cli-agent`, `doctor`/`preflight` report backend probes, shootout uses unified `agent-outcome-1` / `sub0squad cli-agent`, legacy `fallbackEngine`/`FrontierMode` retired, all CTest + `check_cli_docs.py` checks pass.
- **Done (M5/M6):** Owner-approved live ladder evidence recorded in `docs/proving/` and `engineHealth`/`OffMachineAuthorization` surfaced in portal with `test_portal` & `test_portal_page` green.
