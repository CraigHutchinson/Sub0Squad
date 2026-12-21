# Lylat Wars iteration target — reference repair, 21 December 2026

A manual vertical-slice repair (the squad was given the same findings as scoped guidance on `dev-app-gameloop-main`, see [backlog](../core/backlog.md)) of the `lylat-wars-3d/run-2` product, kept as a **review reference** for the squad's own validation and repair results. The bar is not an exact match: the squad will compose differently. It is met when a squad result clears the same observable checks below, or explains a deliberate difference. Context and root causes: [lylat-product-review.md](lylat-product-review.md).

## What was done

A scratch copy of the accepted product was repaired by hand in about 180 changed lines across two files (`app-gameloop-main.js`, `app-gameloop-initializer.js`). Nothing else was edited, no model was called, and the workflow's own product was left untouched. Evidence is under `out/lylat-product-fix-evidence/` (outside source control): `fixprobe.json`, desktop and phone screenshots and `vertical-slice.patch`.

| Defect | Repair in the copy | Verified |
| --- | --- | --- |
| Game started playing on load, menu hidden | Start in `MENU`; register the existing `launch_mission` action (and controls/demo) with the overlay; transition `LOADING` → `PLAYING` and create the HUD only on launch. | Real pointer click on a hit-tested Launch Mission button: `MENU` → `PLAYING`, zero page errors, both viewports. |
| No sky | Pass the active scene to the existing skybox creator (the renderer has no `.scene`). | Starfield and nebula visible behind the terrain. |
| No terrain | Call `updateChunks` from a `corridor` subsystem; adapt both mesh schemas (nested indexed and flat arrays) to `BufferGeometry`; dispose on recycle. | 15 meshes in `CorridorGroup`; terrain visible. |
| Ship stationary under input | Register the missing step names (`input`, `flightcontroller`, `corridor`, `shipvisual`, `camera`, `hud`, `audio`, `rendering`) in the frame director's order; feed the merged input to `integrate`; drive ship, camera and audio from one live state. | ArrowRight + W moved the ship from `[0, 8, -1.7]` to `[7.5, 15.5, …]`; camera followed. |
| Frame loop died silently | `applyDopplerShift` was handed a panner and threw every frame, so `requestAnimationFrame` was never rescheduled. Disabled in the copy. | No errors; loop keeps running. |

The Doppler fault is worth noting on its own: one uncaught subsystem exception froze the whole game, and the earlier drive passed regardless.

## Remaining gaps in the repaired copy (the polish target)

Observed in the screenshots; none are fixed. A squad result should do better on each, or say why not.

| Area | Gap |
| --- | --- |
| Terrain | One blue biome fills the view and hides the corridor shape; no lighting variation, seams or obstacles; the mesh schemas still differ per biome. |
| Ship | Orientation looks wrong (rotation axis mapping); it banks and pitches without a clear flight line. |
| Reticle and combat | No reticle; no firing, projectiles, enemies, boss, scoring or sector progress. |
| HUD | Constant values, not live state; clipped at the left edge on a 390 px phone. |
| Menus | Pause, resume, restart and return-to-menu are not bound (Escape does nothing); the start panel is a full-width top box on desktop; controls panel unchecked. |
| Touch | No touch controls on the phone viewport. |
| Audio | Doppler disabled; the audio chain was never heard. |
| Lifecycle | Stop/start disposal of HUD and menu DOM written but not re-measured. |
| Autopilot | `ai_autopilot_demo` only launches; no autonomous flying. |

## Checks to compare squad results against

1. A hit-tested, real-pointer click on Launch Mission changes the phase and starts motion, on 1280 × 800 and 390 × 844.
2. Held arrow keys or W move the live ship and the camera follows; position changes by more than numerical noise within a second.
3. `SkyboxGroup`/scene holds a skybox, `CorridorGroup` holds meshes, with a screenshot in which sky, terrain and ship are all distinguishable.
4. Zero page errors across ten seconds of play, and a subsystem fault is reported rather than silently stopping the loop.
5. Remaining table rows above, in the order the squad's own review ranks them.

## Using this

When the resumed run finishes validation, compare its product against the checks above and record each difference as: squad better, equal, worse or different by design. Keep the patch as evidence only; do not apply it to the workflow's product. Delete this document when the squad's result clears the bar and its lessons move to the backlog.
