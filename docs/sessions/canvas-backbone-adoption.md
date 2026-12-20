# Follow-up Session: Adopt Sub0Canvas as the Backbone

Status: in progress (core backbone Phases 1–5 landed 2026-12-13: unified `run_store`, `orchestration_layer`, `daemon-scheduler` inbox `B4`, per-section claims `B3`, daemon `run_document`, `F1` viewer front door, `B5` legacy side-file retirement, and S3/S4 late script fault routing; remaining items below). Backlog: [../core/backlog.md](../core/backlog.md).

## Goal

Adopt [Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas) (`Sub0Canvas docs/BACKBONE.md`) as Sub0Squad's single working surface, event store, and viewer shell—forward-only (no legacy compatibility layers).

## Remaining Steps (in Order)

0. **Large-run front door:** finish the bounded incremental source and read model behind the [portal's responsive workspace](../architecture/portal-work-overview.md#large-run-responsiveness-2026-12-20). Project meaningful node changes, keep the heavy history cut rebuild off the request loop, and expose paged work, live workers and selected evidence through the viewer. Complete the Sub0Canvas shell's responsive navigation and inspector, then prove a live large-node run and an archive at desktop and phone widths with measured refresh latency.
1. **Job journal onto Sub0Fabric log:** keep journal as job-state truth, linked from `orchestration` nodes.
2. **GW22 & real-model S0–S4:** enable planner push-back (`GW22`) and run real local model on S0–S4 rungs.
3. **Owner-run evidence:** short T0 on `half-written`/`undeclared-member`, multi-turn viewer trace, real compiler diagnostics replacing Sub0Canvas golden fixtures.

## Done Means

Open items above land alongside Sub0Fabric job journal integration and pass real-model validation runs (`gate_t0.py` + S0–S4).
