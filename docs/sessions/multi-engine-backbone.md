# Follow-up Session: Multi-Engine Backbone M0 (Feasibility Probes & Adapter Protocol)

Status: M0–M3 C++23 core landed (2026-12-13); remaining: real-host `codex`/`gemini`/`copilot` probes when installed, M4 shootout unification, and M5/M6. Architecture: [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md). Backlog: [../core/backlog.md](../core/backlog.md).

## Goal

De-risk the C++23 Multi-Engine & Ladder Backbone before writing core C++ refactors by (1) empirically checking Prerequisite Gates **P1–P4** for target vendor CLIs (`codex`, `claude`, `gemini`, `copilot`) via read-only/local probes, (2) locking the canonical JSON schemas (`agent-task-1`, `agent-outcome-1`, `adapter-probe-1`, `ladder-1`) that both native C++23 backends (`simdjson`) and the optional `engine-adapter-1` prototyping seam share, and (3) proving a `mock-adapter` + Codex schema conformance test in `validation/antigravity_sandbox/` with **zero live off-machine model calls**.

Do **not** enable live frontier tiers, upload repository code, download/install software, or modify `Sub0Pipeline`/`Sub0Pub`.

## Steps

1. **Lock Schemas & Fixtures:** Add versioned schema examples and recorded JSONL replay fixtures for `adapter-probe-1`, `agent-task-1`, `agent-outcome-1`, and `ladder-1` (reusing `FailureClass` taxonomy from [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md#51-two-axis-failure-taxonomy-failureclass)) so M1/M3 C++23 `simdjson` parsers can validate directly against the same fixtures.
2. **Non-Invasive Vendor Probes (P1–P4):** Inspect installed CLI help/version/flags (no API calls, no credential scraping) for `codex`, `claude`, `gemini`, and `copilot` (marking any absent/uninstalled CLI as `not-installed` rather than installing it). Record exact headless flags, MCP config flags, containment options, and structured error/usage output shapes in the Feasibility Matrix of [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md#initial-vendor-feasibility-matrix-probed-in-m0-2026-12-13).
3. **Reference `mock-adapter`:** Implement a deterministic `mock-adapter` supporting `probe` and `run --task ... --out ...` that simulates `ok`, `compile_error`, `quota_exhausted`, `rate_limited`, `auth_required`, `engine_timeout`, and `unknown` telemetry fields (`null`, never `0`).
4. **Codex Adapter Alignment:** Extract `codex_ledger_shootout.py` normalization into the `agent-outcome-1` shape (keeping existing shootout tests green and reviewer tokens separated from worker tokens).
5. **CTest Gate:** Add unit tests covering `mock-adapter`, failure-class replay, and `unknown`-metric preservation; verify `test_agent_multi_sandbox` and `test_cli_docs` pass.

## Done Means

- Feasibility Matrix in [../architecture/multi-engine-backbone.md](../architecture/multi-engine-backbone.md) is updated with empirical P1–P4 evidence (Go / No-Go / Not-Installed) for each vendor.
- `mock-adapter` and `agent-outcome-1` schema tests pass locally with zero network/model calls.
- Ready for owner & Opus-class architecture sign-off to proceed to **M1** (L2 pure-domain `engine_spec`, `failure_class`, `engine_ladder`, `engine_health`).
