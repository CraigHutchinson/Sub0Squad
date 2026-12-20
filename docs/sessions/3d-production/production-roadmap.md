# Adaptive 3D production roadmap

Status: in progress (2026-12-18). This workstream builds on the [tennis proof](../3d-production-tennis.md), [3D interchange design](../../architecture/3d-modelling-kits.md) and [core loop](../../architecture/loop-core.md).

## Goal

Demonstrate agent-owned visual production from an edited character and racket through a coherent living tennis environment and playable WebGL2 championship. The existing 2D championship is a regression fixture for the harness. The earlier WebGL2 asset fixtures supply interchange evidence.

## Increments

| Increment | Deliverable and proof | Detail |
|---|---|---|
| A | Review-led repair, preserving good work and dividing responsibility only when justified. Exercise repeated failures on a retained draft. | [Adaptive repair](adaptive-repair.md) |
| B | Agent-selected strategies, delegated diagnosis and repair, independently configurable roles and guards. | [Agent agency](agent-agency.md) |
| C | Shared visual board, production prompt and mechanical/text review. Introduce a separate image-aware quality gate when an eligible reviewer is available. | [Visual direction](visual-direction.md) |
| D | One polished original hero player and racket. Native edits, GLB, integrated motion and attached grip, independent preview and quality review. | [Asset production](asset-production.md) |
| E | Compose accepted hero assets and living, modular stadium elements into a playable championship. | [Living environments](living-environments.md) |

Increment A is the first engineering priority. C can prepare references while B is being proven. D precedes stadium composition. Complete each increment end to end using the production CLI and a scripted author before separately authorised hosted trials. See [production validation](production-validation.md) and the proposed [development evidence model](../../architecture/development-evidence.md), which defines discipline coverage, consequences, decisions and dispositions for future expansion.

Astra reviews changes to shared architecture. Sol implements the first repair slice. Coordinate changes against current main while keeping the Kit worktree isolated from other sessions. Publish verified increments through the existing build and CI gates.
