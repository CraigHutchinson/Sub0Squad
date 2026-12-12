# Follow-up Session: Adopt Sub0Canvas as the Backbone

Status: open — **next milestone** (includes viewer front door: [canvas-front-door.md](canvas-front-door.md)). Backlog: [../core/backlog.md](../core/backlog.md).

## Goal

Adopt [Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas) (Sub0Canvas `docs/BACKBONE.md`) as Sub0Squad's single working surface, event store, and viewer shell—forward-only (no legacy compatibility layers). Workers see whatever they ask to see on the canvas and query, delegate, and push back through it.

## Open Backbone Steps (in Order)

1. **One run store (K1/K2):** unify per-writer event logs into one daemon-owned run store (see [many-writers-after-backbone.md](many-writers-after-backbone.md) K1–K4).
2. **Viewer front door (F1):** serve Sub0Canvas's viewer as the shell with Squad's HTTP provider + `orchestration` layer; delete the old native portal ([canvas-front-door.md](canvas-front-door.md)). Add daemon-level test for `orchestration` layer rendering.
3. **Scheduler subscription (B4):** replace direct scheduler calls with Sub0Canvas store subscription.
4. **Full activity visibility (B5):** write `control`, `test`, and `bench` layers into the store; drive `sub0squad run coverage` to zero unaccounted calls and delete legacy side-file writers (`prompt.txt`, `reply-N.txt`, `conversation*.md`, `live.txt`, separate `ledger.ndjson`).
5. **Per-section write claims (B3 / K2):** move section ownership onto canvas claims ([many-writers-after-backbone.md](many-writers-after-backbone.md)).
6. **Job journal onto Sub0Fabric log:** keep journal as job-state truth, linked from `orchestration` nodes.
7. **Single-file open items:** S3 (plan-check refusal), S4 (late syntax fault routing in fork + web gate running script), GW22 (planner push-back), and real-model run on passing S0–S4 rungs.
8. **Owner-run evidence:** short T0 on `half-written`/`undeclared-member`, multi-turn viewer trace, real compiler diagnostics replacing Sub0Canvas golden fixtures.

## Done Means

One run store owns canvas state and layers; the Sub0Canvas viewer is the sole UI (old portal removed); `run coverage` reports zero unaccounted activities on every fixture rung; quick & full suites pass.
