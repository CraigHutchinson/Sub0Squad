# Lylat Wars milestone audit — `lylat-wars-3d/run-2`, 21 December 2026

Milestone record for the second 234-node proving run. It audits the squad's final product against its plan and the request, scores both, and ends in the generalised iteration brief [../sessions/generalised-delivery-assurance.md](../sessions/generalised-delivery-assurance.md). The project is evidence for harness behaviour only: **no fix recorded here is specific to this game.** Earlier records: [lylat-product-review.md](lylat-product-review.md) (first review), [lylat-iteration-target.md](lylat-iteration-target.md) (hand-repaired reference and checks), [shift-left-failure-review.md](shift-left-failure-review.md).

## Milestone identity

| | |
| --- | --- |
| Run | `out/lylat-wars-3d/run-2`, workflow `w-000001`, ended `failed — validation failed twice` on 2026-12-21 after a scoped retry of `dev-app-gameloop-main` (5 passes, accepted) |
| Harness | `main` at `e1ef2ef5` plus the docs commits of this session; daemon rebuilt with the corrected, hit-testing drive |
| Snapshot | `out/milestones/lylat-run-2-2026-12-21/` (outside git): the squad's final product, the hand-repaired copy, the patch, the plan and design files, the validation report, the probe scripts and all evidence. `MILESTONE.md` inside lists contents and hashes |
| Git marker | local tag `milestone/lylat-run-2-2026-12-21` on the commit that adds this document (not pushed) |

## Method

All probes drive a real headless Chromium through the project's own CDP helper, with real pointer, key and touch events and a hit-test before every click. Three viewports: desktop 1280×800, phone portrait 390×844 (touch), phone landscape 844×390. Probes (in the snapshot): `audit.mjs` (scene census, launch, keys, click, Space, Escape, frame rate, HUD box, restart), `terrain.mjs` (chunk-by-chunk census), `touch.mjs`, `heading.mjs`. The squad's final product is audited unmodified; the hand-repaired copy is a second subject for comparison.

## Playtest matrix

| Behaviour (request or design vision) | Squad final product | Hand-repaired copy |
| --- | --- | --- |
| Start menu visible and reachable | Pass (improved by the retry) | Pass |
| Launch Mission changes phase | Pass (`gameLoop` phase PLAYING) | Pass |
| Single source of phase truth | **Fail**: `statemachine` stays MENU while the game loop says PLAYING | Not fixed |
| Held keys move the ship | **Fail**: position unchanged | Pass |
| Touch: tap launches, drag steers | Fail: no touch source or buttons are created | Partial (wired for the test; buttons have no consumer) |
| Escape pauses, pause menu reachable | **Fail**: phase stays PLAYING | Not wired |
| Skybox visible | **Fail**: black world | Pass |
| Corridor terrain | **Fail**: zero meshes | Partial: 15 meshes, but only 3 of 5 biomes cover their chunk (below) |
| Ship faces its direction of travel | **Fail**: nose to +Z, flight to -Z (engines face the camera) | Fixed by a 180° turn in the copy |
| Enemies, boss | **Fail**: `EnemyGroup`, `BossGroup` empty | Not built |
| Weapons, projectiles, lock-on, deflection | **Fail**: no consumer | Not built |
| AI pilot, AI gunner, autopilot demo | **Fail**: button covered once Controls is opened; demo never active | Not built |
| HUD shows live state | Fail: constants | Fail |
| Reticle, score, sector progress | Fail: absent | Absent |
| HUD fits a 390 px phone | Fail: 616 px wide at x = -113 | Fail |
| Touch targets ≥ 44 px | Fail: buttons 32 px high | Not fixed |
| Restart without leaks | **Fail**: canvases 2 → 3, buttons 7 → 14 after stop/start | Fixed by disposing UI |
| Frame rate, page errors | 60 fps, no errors | 60 fps, no errors |

Terrain per 200-unit chunk (hand-repaired copy, measured): volcanic, crystal, organic cover their chunk; ice generates 3 units and asteroid 4 units of it, with ice floor and ceiling of zero width; widths run ±24 to ±180, vertical frames differ per biome, and no chunk ends join.

## Defect catalogue

Each row is a **class** of defect with the generalised lesson; the project cause is incidental.

| # | Observed | Class | Why every pass missed it |
| --- | --- | --- | --- |
| 1 | Composition root registered 4 of 22 frame steps under names that matched 3 | Declared-versus-registered mismatch | Import graph counts files, not registrations |
| 2 | 85 modules imported, about 30 names used | Import-only reachability | Gate satisfied by `import` |
| 3 | A call with the wrong object threw every frame and froze the loop, only where `AudioContext` exists | Environment-dependent fault; one subsystem fault kills the loop | Headless drive had no audio; no uncaught-exception check per frame |
| 4 | Skybox looked for `renderer.scene`; nothing installed meshes into groups | Producer and consumer disagree on a handle | Unit tests used mocks or private scenes |
| 5 | Chunk generators emit different schemas, extents and frames | Unowned shared data contract | No schema or contract test against the real consumer |
| 6 | Ship mesh faces +Z, flight and camera use -Z | Unowned axis convention | Visual review looks at a still, and no test asserts heading against motion |
| 7 | Keyboard source produced input that no step read | Producer without consumer | Tests exercised the source in isolation |
| 8 | Touch modules never created | Imported, unused | As 2 |
| 9 | Two phase authorities (`statemachine`, `phasemanager`) drift apart | Duplicate ownership | Plan review compared names, not responsibilities |
| 10 | Enemy meshes, enemy and boss attack dispatch, audio bus, parent orchestrators unowned | Responsibility with no owner | Found by design polish and by plan review (round 1 `revise`, two majors); the plan was still accepted because the findings named no module and only `blocking` findings hold a plan (`src/planner.cpp`: `notesByMod` empty ends the loop; `unresolvedBlocking` counts blocking only) |
| 11 | Restart doubled the DOM | Lifecycle ownership | No create/destroy census |
| 12 | Pause, game-over, high score, demo exist as modules, no route | Feature without an entry path | No journey per feature |
| 13 | HUD wider than a phone; 32 px touch targets | Viewport and ergonomic checks absent | Visual rubric had four generic lines |
| 14 | Final report said "all 234 items accepted; 1764 tests pass" | Success claimed over an unresolved validation | Report summarised node status, not delivery evidence |
| 15 | Repair rounds stalled (9 → 9, 8 → 8) on "likely cause" text | Repairer lacked structure | Findings had no census, registration table or live state attached |
| 16 | `down` ended a running workflow as `cancelled`, which `resume` and bare `retry` refuse | Lifecycle verb destroys resumability | No test that stop is resumable |

## What each review pass checked and missed

| Pass | Checked | Missed |
| --- | --- | --- |
| Design vision | 36 `Observable:` statements | Never turned into checks |
| Design polish | Found enemy mesh, attack dispatch, corridor collision unowned | Appended prose; module tree and plan not revised |
| Plan review | Returned `revise` with major findings (no parent orchestrators, no audio bus, session reset omits 12 subsystems) | Cap (6) was never reached: findings addressed to `plan` matched no module, so nothing was revised and the loop ended; majors do not block, so the plan was accepted with them open |
| Per-node gates | 117 modules, about 1,764 tests | Isolated behaviour only; 61 of 117 test nodes depended on a real upstream |
| `root.integrate` | Import reachability and a drive that clicked and saw pixels change | Runtime registration, consumption, motion under input |
| Validation | 4 failing tests and visual findings named the symptoms correctly | Three repair rounds without a cause; unresolved yet delivered |
| Final drive | Counted `.click()` on hidden controls | Corrected earlier today to hit-test and fail on unreachable targets |

## Planner consistency check (run 1 against run 2, same request)

The planner and design iteration was proven earlier on smaller projects. The same request now produced very different plans, which is the regression risk to measure before trusting either.

| Measure | `run-1` (earlier harness) | `run-2` (`a0b60080`) | Change |
| --- | --- | --- | --- |
| Implementation modules | 22 | 117 | 5.3 × |
| Plan items (test + dev) | 44 | 234 | 5.3 × |
| Dependency edges | 92 | 875 | 9.5 × |
| Edges per item | 2.1 | 3.7 | 1.8 × |
| Plan-review outcome | `revise` rounds 1 to 3 (blocking), `accept` round 4, polish left majors open | `revise` round 1 (majors, addressed to `plan`), ended without revision | majors never block |
| Outcome | 44 of 44 accepted, drive `errors: 0`, playable preview after 7 manual fixes | 234 of 234 accepted, validation failed, not playable | worse integrated product from the finer plan |

Reading: a 5 × finer decomposition did not improve the product. It multiplied the boundaries and removed the single place where composition was owned. The harness has no check that a replanned request stays inside an expected band of granularity, ownership overlap and orchestrator presence, so a planner change or a model change can shift the plan shape silently. A planner consistency benchmark is part of the iteration (see the brief): replay the planner on a fixed request set across seeds and engines, compare structural fingerprints (module count band, edge density, duplicate-owner pairs, orchestrator and composition items present, observable-to-owner coverage) against a pinned baseline, and fail on drift. Existing coverage: `tests/test_plan.cpp`, `tests/test_planner.cpp` (unit), `plan-lint`, and the E3/E4 planner experiments in [experiments.md](experiments.md); none compares plan shape across runs.

## Scores

Rubric is applied identically to future runs, so scores can be compared. Each dimension is 0 to 10; weights are in brackets.

### The plan (design, decomposition and review) — **3.2 / 10**

| Dimension | Score | Evidence |
| --- | --- | --- |
| Decomposition into testable leaves (15) | 7 | 117 modules, each with card, gate and test; good isolation |
| Single ownership of behaviour (10) | 4 | Five overlapping module pairs (physics, authority, reticle, degradation, spatial audio); two phase owners |
| Composition and orchestration owned (25) | 2 | Parent orchestrators, enemy meshes, attack dispatch, audio bus unowned; plan review flagged them as majors, which cannot block a plan, so it was accepted |
| Contracts at shared boundaries (15) | 3 | No corridor mesh schema, no axis convention, no setup observables on cards |
| Traceability, request and observables to nodes to evidence (15) | 2 | 36 observables, 3 covered; no matrix |
| Test strategy (10) | 4 | Real-dependency tests for about half; mocks elsewhere; no runtime-registration tests |
| Staging and early vertical slice (10) | 1 | One integration stage after all 234 nodes |

### End-to-end delivery against the plan and request

| View | Squad final | Hand-repaired copy |
| --- | --- | --- |
| Parts built to their cards (isolated modules, 234 of 234 accepted, 1,764 of 1,768 tests) | 8 / 10 | 8 / 10 |
| Assembled behaviour across 16 areas of the request, scored 0, 0.5 or 1 each | **1.0 / 10** | 3.1 / 10 |
| Fidelity to the plan: modules whose behaviour is observable in play, out of 117 | about 6 of 117 | about 14 of 117 |
| Honesty of the final report | 2 / 10 | not applicable |

The gap between the first row and the second is the finding: the harness measures parts and reports them as the product.

## The 16 scored areas

Scored 0, 0.5 or 1 (squad / hand-repaired): start menu (0.5 / 1), flight by keyboard (0 / 1), mouse aim and fire (0 / 0), lock-on missiles (0 / 0), barrel roll and deflection (0 / 0), AI pilot and demo (0 / 0), touch (0 / 0.5), ship model and heading (0.5 / 0.8), environment: sky and terrain (0 / 0.5), enemies and boss (0 / 0), lighting and particles (0 / 0.3), HUD (0.4 / 0.4), audio (0.2 / 0.1), pause (0 / 0), end screens and high score (0 / 0), lifecycle and restart (0 / 0.3). Sums 1.6 and 4.9 of 16, so 1.0 and 3.1 out of 10 (sum ÷ 16 × 10); a tool-computed scorecard (brief G1) replaces this hand step. The playtest matrix lists 18 rows because some areas have two rows.

## Generalised conclusions

1. The unit of acceptance must move from *node accepted* to *behaviour evidenced*: every requested behaviour needs a check, an owner, and a status in `proved | failed | not exercised`, and a run is not "complete" while any is not `proved`.
2. Composition is a first-class work item with an owner, not an emergent property of an entry module; shared data shapes and conventions (axes, units, handles, lifecycle) are declared once and tested against the real consumer.
3. Gates must observe running behaviour (registrations, consumption, input to state to output, per-frame faults) in an environment that makes the code actually run, and must fail closed on what they could not exercise.
4. Repair needs structure, not prose: scene census, declared-versus-registered, live state, and the diff of the last failed attempt, and it must change owner or strategy when the score is unchanged.
5. Plan review that finds a major gap must not accept over it, and a finding that names no module must still become work (a plan change or a recorded waiver), not be dropped.
6. Lifecycle verbs (`down`, `stop`, `cancel`) must not destroy resumability, and any workflow state must have a documented way back.

These feed the design brief; the milestone itself is the baseline against which that iteration is measured.
