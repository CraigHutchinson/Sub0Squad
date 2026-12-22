# Combat slice: review of the plan (run 5, 2026-12-22)

Verdict: **do not build this plan.** It is small and well shaped (14 items: one new module, `app.combat`, and six changed ones), but the changed modules' contracts contradict the flight core they are meant to keep. Reviewed by the session that fixed the harness for the run, not by an independent auditor.

| Fault | Effect if built |
|---|---|
| `app.hud`: `update(combatState)` and no `reset()`; the base has `update(gameState, shipState, frameCount)` and `reset()` | distance, speed and position leave the display (flight requirement 6); restart fails |
| `app.ship`: `update(dt)` and no `reset()`; "shipState is captured via closure", but `createShip(scene)` receives none | the ship cannot follow the player's input |
| `app.camera`: `update(dt)`; the base has `update(state)` | the camera stops following |
| `app.combat` is given the THREE `camera`, and calls `camera.triggerShake()` | the shake is the camera controller's; the call throws |
| `dev-app-combat` calls `input.unprojectTo3D` and `ship.setInvulnerable` without depending on either item | written blind (flagged by the call check, left as a warning) |
| `app.input`: arrow keys also move the aim | one key does two things |

What held: every module author was shown the existing source (all 38 calls for existing modules), the design extends the flight modules, and the plan review fell from 5 blocking findings to none.

Why the faults got through:

1. Showing the source and asking to keep it is not enough; nothing checks it.
2. The plan reviewers are not shown the base source (it is cleared from their input), so they cannot see a changed signature.
3. The call check covers names, not parameters, and only warns after two rounds.

Fix before the next run: a mechanical check that each function an existing module defines is still in its contract with the same parameters, sent back to that module's author; and give the reviewers the signatures of the changed modules.

Cost of the five runs: $0.43 of the $1.50 window. Runs 1 to 4 failed on harness faults (a heading read as a module; existing modules refused as needs; stub rules applied to real files; one hollow acceptance ending the whole plan).

## Run 6: replanned with the fixes

Verdict: **buildable after three corrections.** 20 items: four new modules (difficulty, projectiles, enemies, combat) and six changed ones. No existing function lost or changed its parameters, no call is unmet, and the display, input and camera keep what they had.

| Fault left | Effect if built as written |
|---|---|
| No constant or contract gives a player bolt its damage ("damage from constants", and there is none) | enemies cannot be destroyed |
| `app.loop` names the states `'playing'`, `'paused'`, `'gameover'`; the state machine's are `FLYING`, `PAUSED`, `GAMEOVER` | nothing updates if followed |
| `app.loop` lists its per-frame steps without `ship.update` | the ship may stop being drawn where it is |
| `app.difficulty`: the speed and fire-rate multipliers run from 1.0 to 0.1 and 0.2 | enemies slow almost to a stop over a minute |

None of these is a kind the new checks look for. Two are candidates for the next check: a changed composing module keeps the calls its source makes, and a value a contract reads is one some contract defines. Cost to date: $0.52 of the $1.50 window.
