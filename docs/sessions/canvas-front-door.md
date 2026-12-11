# Follow-up Session: The Canvas Is the Front Door

Status: open (nothing built; viewer half of the Canvas backbone milestone). All 8 owner decisions were answered on 2026-12-01/02 and are folded directly into this plan. Sub0Canvas-side tasks (`FD1a`–`FD13`, `E7`) are tracked in Sub0Canvas's `docs/sessions/canvas-front-door.md`. As of 2026-12-11 that brief lists only what is left (it no longer numbers FD1a–FD13), and Sub0Canvas's backlog ranks the viewer front door **next** and Squad's adoption **parked**: the two backlogs disagree on order and need one owner decision before F1 starts.

## Goal

Make Sub0Canvas's viewer the single UI shell, with Squad plugged in as a viewer extension + HTTP data provider reading Squad's canvas layers. Forward-only: **delete the old native portal in F1** (do not keep two UIs alive).

## Binding Owner Decisions (Settled)

1. Squad extension script runs inside Sub0Canvas's viewer shell.
2. Old native portal (`web/portal.html`, `web/portal.js`, old canvas viewer) is deleted in **F1**, not deferred to F2.
3. Local presence is **on by default**.
4. Include a **new-project scoping panel** (unphased — schedule alongside F2/F3).
5. Security: loopback-only by default, command-free read provider for remote summary views ([portal-access.md](portal-access.md)), no raw shell execution from viewer controls.

## Provisional Technical Choices

1. Contract home: `Sub0Canvas` now (move to `Sub0Fabric` W7 later if shared).
2. Concurrent `SQ0` HTTP provider now (move to `Sub0Fabric` W4 later).
3. `presence@1` layered over claims.

## Squad Work Items (SQ0–SQ7) & Phases (F1–F5)

| Phase | Goal | Squad items | Sub0Canvas deps |
|---|---|---|---|
| **F1** | **Follow a worker** (first shippable slice; deletes old portal) | **SQ0** HTTP provider serving store/layers/streaming turns; **SQ1** `orchestration` + `control` live feed; **SQ2** read-only Runs page; **SQ3** Squad viewer extension bootstrap + delete old portal | FD1a–FD5, E7, FD12 |
| **F2** | **Work graph & layers** | **SQ4** task graph as layer view, links between layers, deficiencies/concerns panels | FD6–FD8 |
| **F3** | **Controls & inbox** | **SQ5** start/cancel/answer-inbox controls, new-project scoping panel | FD9–FD10 |
| **F4** | **Presence & multi-writer** | **SQ6** live worker presence (`presence@1`) & active write claims | FD11 |
| **F5** | **Deep links & polish** | **SQ7** cross-layer deep links, archive/offline mode | FD13 |

## F1 Done-Checks (All 7 Required)

1. `sub0squad up` serves Sub0Canvas viewer at loopback port (`0` supported in tests).
2. Runs page lists active and archived workflows from the store.
3. Clicking a worker opens its live streaming turn and follows new turns automatically.
4. `orchestration` layer items link to their source blocks and attempts.
5. Old native portal code (`web/portal.*` and legacy routes) is deleted.
6. Loopback-only binding and path-validation tests pass.
7. Smoke + `test_portal` / `test_portal_page` pass on Linux and Windows.
