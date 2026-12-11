# Follow-up Session: Traceability Before F1

Status: partially done (`T0`–`T4`, `T9`, and partial `T8` built 2026-12-02; remaining items below). Policy (owner, 2026-12-02): capture is **on by default**, with lifetime-scoped cleanup.

## Goal

Ensure every model call, tool/gate run, refused edit, and harness decision is durably captured with full fidelity before [canvas-front-door.md](canvas-front-door.md) F1 renders runs.

## Storage & Layout (Reconciled with Opus Review)

- **Built capture paths & switches:** `jobs/<id>/run-<n>/model-calls.ndjson` (schema `model-call-1`, on by default; opt out with `SUB0SQUAD_CAPTURE=0`); `SUB0SQUAD_STORE=1` enables the Sub0Canvas run store and `orchestration` layer.
- Keep the daemon **journal** as the single truth for workflow/job state—do **not** duplicate it into a second workflow `events.ndjson`.
- Link per-attempt store logs into the append-only `orchestration` layer (aligned with [many-writers-after-backbone.md](many-writers-after-backbone.md) K1).
- Deduplicate repeated prompts/texts by content hash (Sub0Canvas CG11); enforce lifetime/cleanup scopes (Sub0Canvas CL1/CL2).

## Open Items

- **T5:** every executor writes a per-attempt event log; store enabled by default.
- **T6:** record full gate and tool commands + full untruncated output.
- **T7:** emit explicit events for refused edits (with refusal reason and attempted diff).
- **T8-rest:** record full engine identity and resolved defaults in the run manifest.
- **T10:** raw HTTP response / SSE stream capture behind an opt-in switch.
- **Wizard capture:** record model calls made during `sub0squad wizard`.
- **Opus-review lost-data fixes:** preserve `card-override.json`, `dispute.txt`, `accepted/` provenance, HTTP error bodies >300 chars, job environment snapshot, and engine telemetry samples.

## Done Means

A scripted run across all three executors captures every call, gate command/output, refused edit, and manifest field with content-hash dedup; no data is silently truncated; tests pass.
