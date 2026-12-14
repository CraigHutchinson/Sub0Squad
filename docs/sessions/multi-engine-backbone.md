# Follow-up Session: Multi-Engine Backbone (M5–M6)

Architecture: [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md). Backlog: [../core/backlog.md](../core/backlog.md).

## M5 — Owner-Gated Multi-Vendor Live Ladder Proof (**Stop-and-Ask**)

- **Hard gate:** Do **not** run without explicit owner approval for that specific run and a synthetic/non-private fixture (e.g., `S2-order-ledger` or calculator).
- On a host where `codex`, `gemini`, and/or `copilot` are installed, run read-only M0 probes to complete P1–P4 in [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md#initial-vendor-feasibility-matrix-probed-in-m0-2026-12-13); promote P1–P4-passing parsers (`parseCodexJsonl` → `CodexCliBackend`, etc.) into native C++23 L4 units.
- Execute a 2- or 3-rung multi-vendor ladder (local Basalt → Claude/Codex) and record tokens, wall time, failover latency, and `run coverage` evidence in `docs/proving/`.

The launch path for an approved run is built ([design](../architecture/multi-engine-backbone.md#owner-approved-hosted-launch-owner-2026-12-14)).

## M6 — Portal & Operator Ergonomics (`src/portal_provider.cpp`, `web/squad-boot.js`)

The synthetic portal control path is covered by `test_portal` and `test_portal_page`. Production confirmation remains open. See the [bounded Qwen smoke procedure](../proving/qwen-smoke.md) for separate provider testing.

- Follow the [operator boundary and verification plan](../architecture/multi-engine-backbone.md#m6-operator-boundary-and-verification-plan) for independent owner confirmation, trusted adapter identity and revalidation before spawn or resume.
- Add owner-only arm, disarm, reset and disable controls after negative tests prove ordinary clients cannot authorize themselves. Verify provider request limits independently of CLI job reservations.
- Keep the real daemon and portal health, rung and budget regressions green.

## Verification & Done Means

```sh
. scripts/dev-env.sh
export PATH=/snap/cmake/1587/bin:$PATH
/snap/cmake/1587/bin/cmake -S . -B out/build/dev -G Ninja
nice /snap/cmake/1587/bin/cmake --build out/build/dev -j2
ulimit -u $(( $(ps -u "$USER" -L --no-headers | wc -l) + 400 ))
/snap/cmake/1587/bin/ctest --test-dir out/build/dev -R "build_current|layering|link_.*|test_cli_backend|test_failure_class|test_engine_ladder|test_engine_health|test_ladder_failover|test_policy|test_workflow|test_workflow_stages|test_workflow_mends|test_backbone|test_e2e|test_cli_docs|test_topic|test_engine_adapter_schema|test_shootout_engine|test_codex_ledger_shootout|test_agent_multi_sandbox" --output-on-failure -j1
python3 validation/antigravity_sandbox/check_cli_docs.py
```

- **Done (M5/M6):** Owner-approved live ladder evidence recorded in `docs/proving/` and `engineHealth`/`OffMachineAuthorization` surfaced in portal with `test_portal` & `test_portal_page` green.
