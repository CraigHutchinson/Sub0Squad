# Agent engine extension seam

The executable ledger runner currently implements **Codex only**. It uses the
shared `shootout_engine.run_process` helper for safe POSIX process execution;
its command construction, event parsing, session telemetry, and tool audits
remain Codex-specific. `EngineAdapter` in that module describes a proposed
boundary, not an engine registry or an already-pluggable second platform.

To add another engine without duplicating the scenario:

1. Implement an adapter that identifies the engine, concrete version, model,
   reasoning setting, tool and approval configuration without exposing secrets;
   retain the platform's original worker artifacts in the supplied directory.
2. Normalize completed worker evidence: status and errors, per-request and
   total usage with missing values explicit, native and MCP tool calls with
   their status and target attribution, wall time, and evidence provenance.
   Report unsupported measurements as unknown. Keep independent approval or
   reviewer usage separate from the worker's own usage.
3. Move the current Codex command construction and event/rollout parsing into a
   concrete Codex adapter, make the scenario scheduler call the adapter for each
   worker, and move Codex-specific tool-trace checks behind an adapter-provided
   normalization or policy. Do not change fixture, prompt, worker concurrency,
   validation, or arm execution order silently while doing so.
4. Register and select adapters explicitly, then include all result-affecting
   adapter identity and settings in baseline fingerprints. Unknown identity or
   evidence must prevent automatic reuse. Build fake-adapter tests for both
   arms, failure paths, missing telemetry, and safe reuse before any live calls.

`codex_rollout_metrics.py` is a separate Codex-specific parser for wrapper
discovery, model-visible text bytes, apparent duplicated response text, and
observed reviewer usage. Byte counts are not tokens. The original session
rollouts remain with Codex and the derived diagnostics contain no raw content.
