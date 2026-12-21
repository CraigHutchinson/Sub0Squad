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

## Playtest of the repaired copy (21 December 2026)

Evidence: `out/lylat-product-fix-evidence/playtest/` (`terrain.json`, `terrain-grid.png`, `touch.json`, `touch-play.png`). Touch wiring was added to the copy for this test (touch and button sources into the merger; the finger's reticle steers the ship).

**Terrain corrupts after the first sections.** The corridor generators disagree, so only some chunks are usable. Measured per 200-unit chunk:

| Biome | Vertices | Z extent actually generated | Result |
| --- | --- | --- | --- |
| volcanic | 2,754 walls, indexed | the whole chunk | coherent, but floor at y -9..0, wall base at 0 |
| crystal | 240 | the whole chunk | coherent, narrow (x ±24) |
| organic | 54 | the whole chunk | very coarse |
| ice | 1,098 walls | 3 units | a sliver; floor and ceiling have zero width (x 0..0) |
| asteroid | 32 | 4 units | a sliver, x ±180 and y ±60 |

Biomes also use different widths (±24 to ±180) and vertical frames (volcanic floor near 0, others centred on 0), and nothing blends chunk ends, so the ship crosses a sliver chunk into void or a stray shard. A shared mesh schema with a contract test against the real consumer (chunk covers its declared Z range, finite, closed, floor and ceiling have width, ends match the neighbour) would have caught every row above.

**Touch.** Without wiring, the touch modules were imported but never created, so a phone had no input. With wiring, a tap launches and a drag steers. Remaining: the touch source gives a reticle but no flight vector, so steering needs either reticle-driven flight or the AI pilot, which is not wired; the AI Toggle, Fire and Missile buttons have no consumer; the buttons are 32 px tall (below a 44 px touch target); the HUD is 616 px wide on a 390 px phone (x = -113).

**What exists but never runs.** A static consumed-binding census of the product (an import counts only if its names are referenced) finds the modules for weapons, projectiles, boss, lock-on, combat, deflection, enemy spawning, formation, high scores, music, the reticle and the AI gunner have no runtime consumer. `EnemyGroup`, `ProjectileGroup`, `BossGroup` and `ParticleGroup` hold zero meshes after play. Of 117 modules, about 59 (original) and 61 (repaired copy) are consumed at all.

## What the gap and review passes missed

| Pass | What it checked | What it did not |
| --- | --- | --- |
| Design vision | 36 `Observable:` statements (weapons, enemies, boss, deflection, touch, AI gunner, comms) | Nothing carried them forward as checks. |
| Project checks | 4 generic rubric lines and 3 journeys (start, HUD, one key hold) | No journey fires, spawns or meets an enemy, uses touch, pauses, finishes a sector, or enters demo mode. Coverage of the 36 criteria is about 3. |
| Dead-module gate | Import reachability | Import is not use: 85 modules imported, about 30 names referenced. It also rewarded the Doppler call that throws. |
| Visual review | Found black world, missing reticle, flat ship | Two rounds stalled at 9 and 8 findings because the repairer got "likely cause" text and no scene census, registration table or live input state. |
| Final drive | Canvas changed, three clicks, zero errors | Counted `.click()` on hidden controls and ran without audio; now fixed to real, hit-tested input. |
| Final report | States "all 234 items accepted; 1764 tests pass" | Does not say validation ended unresolved with four failing system tests and three blocking visual findings. |

The underlying miss is traceability: the harness had a list of observable behaviours and no step that turns each into a check and refuses to call the run finished while any lacks evidence. A coverage matrix from each `Observable:` line (and each request bullet) to a journey, with explicit statuses `proved`, `failed`, `not exercised`, would have shown enemies, weapons, touch and the boss as not exercised before anyone looked at a screenshot, and would have stopped the report calling the run complete.

## Checks to compare squad results against

1. A hit-tested, real-pointer click on Launch Mission changes the phase and starts motion, on 1280 × 800 and 390 × 844.
2. Held arrow keys or W move the live ship and the camera follows; position changes by more than numerical noise within a second.
3. `SkyboxGroup`/scene holds a skybox, `CorridorGroup` holds meshes, with a screenshot in which sky, terrain and ship are all distinguishable.
4. Zero page errors across ten seconds of play, and a subsystem fault is reported rather than silently stopping the loop.
5. A phone drag steers the ship, and touch buttons have consumers.
6. Every chunk covers its Z range with finite, closed, joined geometry.
7. At least one enemy spawns, can be fired on, and is destroyed, with a visible effect.
8. Remaining table rows above, in the order the squad's own review ranks them.

## Using this

When the resumed run finishes validation, compare its product against the checks above and record each difference as: squad better, equal, worse or different by design. Keep the patch as evidence only; do not apply it to the workflow's product. Delete this document when the squad's result clears the bar and its lessons move to the backlog.
