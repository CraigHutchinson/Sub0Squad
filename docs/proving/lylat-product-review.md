# Lylat Wars product review — 21 December 2026

## Verdict

**Incomplete and unplayable as delivered.** The run has 234/234 accepted work nodes and a completed integration stage, but the validator has unresolved failures. A browser opens the assembled game and renders a genuine 3D ship and several status bars. It cannot launch a mission through the intended UI, fly, fight, progress through sectors or pause. The evidence points primarily to missing composition of existing modules. A significant portion of the generated assets and isolated logic can be recovered.

This was the first substantial shift-left proving run. Module acceptance identified useful individually tested components, but the workflow allowed the root composition to reach validation without demonstrating their runtime cooperation. Treat this as an integration failure requiring an owned repair stage with a concrete playable slice.

## Scope and evidence

The reviewed snapshot is `out/lylat-wars-3d/run-2/home/state/workflows/w-000001/product`. The original accepted files were preserved. Browser probes used a local copy, a real Chromium renderer and keyboard, pointer and emulated touch events. I inspected screenshots and live state, then performed limited diagnostic changes within browser sessions. No hosted model calls or replacement product implementation were used. The workflow remains paused at validation.

Local evidence is under `out/lylat-product-review/` (generated artifacts, outside source control), including `runtime-probe.json`, `diagnostic-probe.json`, and screenshots.

| Exercise | Observation | Verdict |
| --- | --- | --- |
| Desktop 1280 × 800, normal entry | Immediately PLAYING. 30 ship meshes, bottom HUD, black world. Menu buttons exist but are hidden. | Fail |
| Android-like portrait 390 × 844, touch enabled | Canvas fills viewport, ship looks squeezed, HUD clipped at sides, no playable touch controls. | Fail |
| Desktop standalone HTML | Opens with the same black world and ship. | Fail |
| Launch Mission / demo / controls | Visible, reachable controls absent on both viewports. | Fail |
| W, ArrowRight, Q, left and right mouse | Ship position and velocity unchanged. Throttle, ammunition, combat and sector progress unchanged. | Fail |
| Touch drag | No movement or other observable gameplay effect. | Fail |
| Escape | Phase stays PLAYING. | Fail |
| Direct demo API | Demo flag becomes true, simulation remains stationary. | Fail |
| Direct stop/start | Phase returns to MENU then PLAYING, but HUD/menu elements accumulate. Canvas count grows from 2 to 3 and button count from 7 to 14. | Fail |
| Renderer and browser stability | Canvas backing matches layout on both tested sizes; no reported browser errors. Desktop renderer submits 31 calls and 2,922 triangles. | Partial |
| Scene contents | ShipGroup has meshes. Eight other named scene groups have zero children/meshes, including sky, corridor, enemies, projectiles and particles. | Fail |

The canvas changes only about 0.077% of pixels over 500 ms on desktop and 0.238% on mobile during the probe. The independent colour count was 155 and 96 respectively. These are evidence of drawing, insufficient evidence of gameplay. Sector progress, score, time elapsed, kills and missile use remained zero. A playable campaign, combat mechanics, difficulty, mission completion and audio experience could not be evaluated end to end.

## Root causes and diagnostic repairs

### P0 — Runtime composition is incomplete

`app-gameloop-main.js` imports numerous accepted modules, but `registerAllSubsystems` registers only rendering, camera, HUD and spatialAudio. The frame director has 22 ordered subsystem names and only three of those registered names match. It never dispatches the spatialAudio callback. The camera uses hardcoded coordinates and HUD updates use constant values rather than live simulation state. Imports establish source reachability while leaving runtime dependencies unused.

**Experiment.** Creating an independent instance of the existing keyboard/mouse source, then pressing W and ArrowRight through the browser, produces a thrust vector `[1, 1, 1]`. The live game's position and velocity remain zero. The input implementation can produce data; the composition does not consume it. The squad should wire input, physics, entity lifecycle, collisions, combat, state and presentation in one small verified vertical slice before broadening it.

### P0 — Start and pause lifecycle

`index.html` calls start immediately. `setupMenus` creates panels and `start` hides them. The composed game never registers the overlay's `onMenuAction` handlers. Direct stop/start creates additional HUD and menu DOM because the lifetime of created UI resources is not owned consistently.

**Experiment.** A scratch HTML entry uses the existing `createGameLoop`, `createMenuOverlay` and `buildStartMenu`, shows the start panel and registers an actual `launch_mission` action. A real pointer click changes MENU / running false to PLAYING / running true, with zero browser errors. This is a small, viable repair boundary. The temporary page has scrollbars and proves only the launch transition. Production work must also bind demo, controls, pause, resume and restart, and dispose resources.

### P0 — Environment exists in modules but has no render path

`app-skybox.js` looks for `renderer.scene` and otherwise creates a private scene. The real renderer does not expose that property. Scene initialization creates empty groups and a chunk manager but never updates chunks or installs their mesh data.

**Experiment.** Calling the existing skybox creator with the real renderer leaves the active scene without a skybox. Providing the active scene to that creator immediately displays the generated stars and nebula (`diagnostic-skybox.png`). Updating the existing chunk manager generates six chunks. A small browser-side adapter converts compatible data into 15 Three.js meshes (`diagnostic-corridor.png`). The resulting terrain is visibly rendered, though there are gaps and inconsistent geometry. The adapter uses a diagnostic material and is neither complete nor part of the delivered product.

The existing mesh contract varies by biome. Volcanic uses nested indexed walls/floor/ceiling, whereas organic, crystal, asteroid and ice provide flat vertex arrays, with differing normals and additional fields. A shared mesh schema and an acceptance test using the real mesh consumer would have caught this before integration. A production repair also needs correct coordinate transforms, seam continuity, lighting/materials, pooling and disposal, and obstacle/entity installation.

### P1 — HUD, reticle, camera and audio

The reticle module returns logical shapes with null DOM elements and the alternate module returns a shape model. The HUD composition never materializes a usable reticle. The fixed-width status bar layout clips on a 390-pixel phone. The camera begins with a 16:9 projection and initial aspect synchronization needs a cross-viewport check. The camera also needs to follow actual live state. The spatial audio callback has a mismatched scheduler name and passes a panner to a Doppler API intended for a source with playback rate. Several catches mask missing effects. The audio and reticle duplicates illustrate the risk of accepting separate names for overlapping ownership.

These fixes depend on the composition slice and clear owner interfaces. Validate visual legibility and contrast, touch control access, camera framing, audio event routing and restart resource counts across portrait and landscape as appropriate to the agreed specification.

## What the existing gate missed

The validation report lists 1,768 tests and four reported failures from the incomplete final run, plus three unresolved visual findings (black environment, missing reticle, insufficient lighting). This is not a verified tally of successful assertions. Two audit rounds each exhausted three repair attempts with unchanged failure scores (9 to 9 and 8 to 8). A subsequent validator job was cancelled before completion.

The recorded browser drive reported PASS, three clicks, 15 colours, animation and no errors. Its click-by-selector action called DOM `.click()` without checking whether the element existed or a user could reach it. Click-by-text counted an attempt even when its lookup returned false. Therefore an already-running canvas with a hidden start menu met the postconditions without any launch occurring. The drive now checks target visibility and hit-testing, uses real pointer input, records unreachable targets as failures and counts successful dispatches. The regression covers hidden, missing, covered and visible buttons. Re-running the corrected drive against this product reported zero clicks and failed all three journeys (`start-and-play`, `hud-visible`, `keyboard-input`) because Launch Mission was unreachable. The start journey also failed its animation check. See `corrected-drive.txt`.

Other observed validator gaps:

- Import-graph reachability counts imports; it cannot establish that required functions run, outputs are consumed or entities appear.
- L1 tests exercise many isolated interfaces and mocks. An actual renderer, scheduler, input source and state consumer together would expose incompatible contracts and absent registrations.
- Several generated system tests treat `page.pixels()` as a byte array, although the helper returns `{width, height, data}`. Tests must use `.data`, and should prove a meaningful effect beyond any pixel change. The generated suites also reuse page variables and fail to await every page's closure, increasing runtime and weakening repeatability.
- Tests that only assert no exceptions or that some canvas motion occurred can pass a nearly empty scene. Inspect semantic scene invariants and visible UI, and require progression under real input or autonomous mode.
- The validator audit prompt already requested several of these behaviours. The missing checks demonstrate why prompts need executable contracts and evidence. The revised prompt clarifies browser helper semantics, cleanup, effects of real inputs and viewport coverage.

## Proposed harness improvements in priority order

| Stage | Generalized change | Required evidence |
| --- | --- | --- |
| Plan / delegation | Canonicalize module identity by owned interface, source path and purpose. Match polish against existing headings and owners before authoring new modules. Fold markdown to headings for cheap lookup, then inspect candidate sections for semantic duplicates. Require explicit resolution of conflicting interfaces. | One accountable owner per deliverable, shared schemas and declared dependencies. |
| Test-first | Generate composition tests from the public feature contracts along with unit tests. Make real adapters/consumers part of tests for boundary types and resource lifetimes. | Contract fixture accepted by both real sides, including malformed input and lifecycle paths. |
| First integration | Assemble one representative user journey as early as possible, including real entry, user action, state transition and visible output. Record required runtime registrations, calls and data effects for the journey. | A reachable entry, real dispatch and state progression, observable outcome and cleanup. |
| Remaining integration | Require coverage for each promised feature slice and mode. Treat static imports as supporting evidence; for runtime components record required registrations and observed effects. Resolve missing connections with the responsible owner. | Declared required components vs observed dispatch, state and output; no orphaned critical dependencies. |
| Visual and delivery gate | Capture screenshots at semantic milestones using real input. Check content per relevant viewport region, contrast, element bounds and occlusion; verify layout and touch interactions where supported. Compare state and pixels before/after the action and verify a standalone artifact separately. | Desktop and mobile evidence, appropriate scenario outcomes, no exceptions and repeatable teardown. |
| Validator recovery | Identify product, test, harness or infrastructure causes before repair. Re-run failed slices first, retain accepted evidence and stop stagnant identical failures with a targeted owner handoff. | Changing failure fingerprints or verified resolution; full clean sweep once slices pass. |

The immediate recovery target for the squad is a playable vertical slice with a launchable menu, real input, moving ship, actual environment, reticle/HUD and a combat/progression event. Progress to demo, remaining biomes, campaign end and restart only after those acceptance checks hold. This keeps the proving project useful for a problem-agnostic harness while preserving the value of the accepted module work.
