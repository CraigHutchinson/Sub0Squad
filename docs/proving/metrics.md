# Metrics and KPIs

Design for measuring quality, efficiency, and concurrency (mostly unbuilt; raw fields exist in `fork.json` and `scripts/campaign.py`). Open owner decisions (#10) are in [../core/status.md](../core/status.md#4-open-owner-decisions).

## 1. Principles

- **Optimize product quality per token**, not wall clock. Fork exists for focus and throughput.
- **Count at source and reconcile** with engine counters within 2%.
- **Independent oracle:** judge deliverables outside the harness.
- **Statistical bar** for every A/B: [experiments.md](experiments.md#1-method-rules); every metric must drive a decision.

## 2. Engine Tick Model (Load-Independent Clock)

Read engine `/metrics` (`n_decode_total`, `n_busy_slots_per_decode`, `tokens_predicted_total`, `prompt_tokens_total` — verify endpoint support on Basalt) plus per-request `timings` (`prompt_n`, `predicted_n`, `cache_n`):
- **Concurrency factor** = `tokens decoded / decode ticks`.
- Tick latency and critical-path ticks stay stable across host load.

## 3. Five-Level KPI Hierarchy

1. **Outcome:** oracle pass rate, requirements met, zero manual step-ins.
2. **Quality:** first-pass acceptance, mutation/seeded-defect kill rate, Craft Score.
3. **Efficiency:** work ratio (accepted tokens / total tokens), tokens per quality point, fork coordination overhead.
4. **Concurrency / Throughput:** concurrency factor, slot utilization, critical-path ticks.
5. **System (context only):** wall time, VRAM, host memory pressure.

## 4. Habits & Craft Score

10 engineering habits scored as `presence × effectiveness × efficiency` (role-weighted), plus convergence vs thrash tracking (`progressTurns`/`thrashTurns` partially recorded in `fork.json`).

## 5. Fork Decision Rule & Initial Targets

- **Prefer `fork` over `session`** when: oracle pass rate ≥ `session` AND tokens/quality within 30%, OR oracle pass rate ≥10 pts higher. Run sequentially if coordination cost > section tokens.
- **Targets:** ≤2% ledger reconciliation, ≥70% first-pass dev, ≥35% work ratio, 100% oracle pass, ≥2.5 concurrency at 4 slots, 0 manual step-ins, ≥0.8 convergence, 0 thrash, 0 regressions, <60% fork coordination cost.

## 6. Unbuilt Instrumentation

- Per-session ledger rows with `purpose` (closing the fork token blind spot) + 2% reconciliation check.
- Daemon `/metrics` counter snapshots; oracle + mutation check at integration.
- CLI & UI: `sub0squad metrics WORKFLOW|compare|backfill`, `metrics.json`, portal Scorecard panel, Craft Score calculation, `block run` regression gate, and the `fork` vs `session` experiment (E7).
