# Follow-up Session: The Canvas Is the Front Door

Status: landed on Squad (`F1`–`F5` / `SQ0`–`SQ7` shipped 2026-12-13: Sub0Canvas viewer shell, `concerns` layer + Deficiencies & concerns views, start/cancel/inbox-answer controls + scoping preview, ephemeral `presence@1` + live write claims via `peers`, cross-layer `resolve` deep links, and read-only `?archive=1` mode over `POST /rpc`). All 8 owner decisions were answered on 2026-12-01/02 and are folded directly into this plan. Remaining Sub0Canvas shell-side enhancements (e.g. declarative command forms, link-health overlays) are tracked in Sub0Canvas's `docs/sessions/canvas-front-door.md`.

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
| **F2** | **Work graph & layers** | **SQ4** task graph as layer view, links between layers, deficiencies/concerns panels | FD6–FD8 |
| **F3** | **Controls & inbox** | **SQ5** start/cancel/answer-inbox controls, new-project scoping panel | FD9–FD10 |
| **F4** | **Presence & multi-writer** | **SQ6** live worker presence (`presence@1`) & active write claims | FD11 |
| **F5** | **Deep links & polish** | **SQ7** cross-layer deep links, archive/offline mode | FD13 |

## Open Done-Checks (F2–F5)

1. F2–F5 viewer panels (`SQ4`–`SQ7`) render live task graph links, inbox controls, presence, and archived runs through `POST /rpc`.
2. Smoke + `test_portal` / `test_portal_page` pass on Linux and Windows.
