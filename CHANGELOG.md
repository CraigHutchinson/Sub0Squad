# Changelog

Pre-1.0 development milestones for `Sub0Squad` (working title; no production release yet). During development, `Sub0Canvas` and sibling Sub0 libraries follow their default branches (`cmake/dependencies.cmake`); tagged milestones record verified checkpoints.

## v0.1.0 (2026-12-13)

- **Canvas backbone (Phases 1–6):** unified per-workflow Sub0Canvas run store (`runs`, `orchestration`, `control`, `issues`, `bench`, `concerns`, `.bodies/`, `feeds/`), incremental orchestration projection, daemon scheduler inbox (`B4`), section claims (`B3`), daemon `run_document` broker (`K2`), and legacy side-file retirement (`B5`).
- **Viewer Front Door (`F1`–`F5` / `SQ0`–`SQ7`):** replaced legacy native portal with the embedded Sub0Canvas viewer shell (`web/squad-extension.json`, `web/squad-boot.js`), `concerns` layer + Deficiencies & concerns views, loopback-only confirmed controls (`run.start`, `run.cancel`, `inbox.answer`) and scoping preview (`scope`), ephemeral local `presence@1` + live write claims (`peers`), cross-layer `resolve` deep links, and read-only `?archive=1` mode over `POST /rpc`.
- **Many writers on one file (`K0`–`K4`, `R1`, `L2-rest`, `M1`):** revision-based acceptance (`{revision, region, document}` in `accepted.json`), cross-writer fault mapping (`ownerOfLine`, `ownerOfFault`, post-release committer fallback), `shared_doc::close`, and `three-leaves-one-page` concurrent multi-writer verification.
- **Design-first:** opt-in built-in `designed` process (`registry/processes/designed@1.json`: `llm-designer` → `llm-planner --design` → `build` → `integrate`).
- **Sub0Canvas alignment:** verified against `Sub0Canvas v0.6.3` (`ctest` 64/64 passing).
