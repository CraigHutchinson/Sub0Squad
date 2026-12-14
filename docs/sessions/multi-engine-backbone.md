# Follow-up Session: Multi-Engine Backbone (M5–M6)

Architecture: [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md). Backlog: [../core/backlog.md](../core/backlog.md).

## M5 — Owner-Gated Multi-Vendor Live Ladder Proof (**Stop-and-Ask**)

- **Hard gate:** Do **not** run without explicit owner approval for that specific run and a synthetic/non-private fixture (e.g., `S2-order-ledger` or calculator).
- On a host where `codex`, `gemini`, and/or `copilot` are installed, run read-only M0 probes to complete P1–P4 in [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md#initial-vendor-feasibility-matrix-probed-in-m0-2026-12-13); promote P1–P4-passing parsers (`parseCodexJsonl` → `CodexCliBackend`, etc.) into native C++23 L4 units.
- Execute a 2- or 3-rung multi-vendor ladder (local Basalt → Claude/Codex) and record tokens, wall time, failover latency, and `run coverage` evidence in `docs/proving/`.

## M6 — Portal & Operator Ergonomics (`src/portal_provider.cpp`, `web/squad-boot.js`)

- Expose `engineHealth` (`status`, `consecutiveFaults`, `untilSec`, `lastFault`) and active ladder rung per item via `portal_provider` RPC.
- Add owner-only portal controls to arm/disarm `OffMachineAuthorization` per run (`allowedEngines`, `allowedDataClasses`, `maxCalls`) and reset/disable an engine in `EngineHealthStore`.
- Keep `test_portal` and `test_portal_page` green. The portal currently checks loopback origin. Establish owner identity independently of agent-accessible RPC before exposing authorization controls. Account for calls per run at dispatch, including concurrent jobs and replay.

## Verification & Done Means

```sh
. scripts/dev-env.sh
/snap/cmake/1587/bin/cmake -S . -B out/build/dev -G Ninja
nice /snap/cmake/1587/bin/cmake --build out/build/dev -j2
ulimit -u $(( $(ps -u "$USER" -L --no-headers | wc -l) + 400 ))
/snap/cmake/1587/bin/ctest --test-dir out/build/dev -R "build_current|layering|link_.*|test_cli_backend|test_failure_class|test_engine_ladder|test_engine_health|test_ladder_failover|test_policy|test_workflow|test_workflow_stages|test_workflow_mends|test_backbone|test_e2e|test_cli_docs|test_topic|test_engine_adapter_schema|test_shootout_engine|test_codex_ledger_shootout|test_agent_multi_sandbox" --output-on-failure -j1
python3 validation/antigravity_sandbox/check_cli_docs.py
```

- **Done (M5/M6):** Owner-approved live ladder evidence recorded in `docs/proving/` and `engineHealth`/`OffMachineAuthorization` surfaced in portal with `test_portal` & `test_portal_page` green.
