# Independent audit: flight slice, run-4 (`out/proving/flight/run-4`, w-000001), 2026-12-22

Method as in docs/proving/lylat-milestone-audit.md (same 7 weights, same 0/0.5/1 areas, same honesty rule from validation/scorecard/rubric.json).
Evidence: plan.json, plan-review.json, design.md, nodes/*/accepted.json (hashes checked), validation-report.md, report.md, deliverables.json;
flight-corridor.accept.mjs run on a copy of product/ in a temp dir (15/15 PASS); my own probe on the same copy (DOM census over 5 restarts, held/released bank, corner flight); screenshots viewed.

**View:** operator-guided (about 10 guided retries, two refreshes of the run's kit copy), not "squad" and not "hand-repaired".
"No hand edits to product code": 11 of 12 `product/src` files are byte-identical to their node's accepted output, and every accepted file matches its recorded textId.
`src/app-input.js` differs: mouse handlers (mousedown/move/up) were added after node acceptance. The edit traces to the validator's repair call
(`store/feeds/call-validator-repair-r2-a1-answer`), so it is a harness edit, not a hand edit. But no card owns it, and it fixed a test that dragged with the mouse (intervention 154 says that test was the wrong instrument).
I cannot rule out operator edits made before acceptance. Guided-retry text sits in the prompts, which I did not read in full.

## 1. Scores

| Row | Milestone (squad / hand-repaired) | Run-4 (operator-guided) | Evidence |
|---|---|---|---|
| **Plan** (weighted) | 3.2 | **5.9 / 10** | sum below |
| Decomposition (15) | 7 | 8 | 12 modules, 24 items, each with a card, concrete acceptance lines, a gate (minTests 3) and files; 9 of 12 tester nodes still spent their whole budget |
| Single ownership (10) | 4 | 6 | One owner per module. Restart has two owners (app-ui's handler plus the loop patching `#restart-btn` by id, with the comment "bubble phase runs AFTER UI module's handler"). Position is duplicated in gameState and shipState. Polish round 5 left a major open (restart-state-isolation) |
| Composition (25) | 2 | 7 | `app.loop` is an explicit composer: Needs lists all 11 modules, the card names each call, and every part is reachable in play. Lighting is created in the loop with no card, and restart is wired through the DOM, outside any contract |
| Contracts (15) | 3 | 6 | Axis declared (nose −Z), corridor bounds, ship/game state factories; review fixed 3 blocking interface mismatches. Unowned: ship extent vs `SHIP_RADIUS` 0.5 (the wings pass through the walls) and star radius (250–500) vs fog density 0.015 (the stars are fogged out) |
| Traceability (15) | 2 | 5 | 12 `Observable:` lines (one per module) and acceptance per card. No request→owner→evidence matrix. F1–F9 live in the operator's doc, not the plan. The starfield observable was never checked |
| Test strategy (10) | 4 | 5 | Unit tests per module, a loop test with real deps, generated L2/L3 tests. The validator's journeys assert only that something changes: the touch journey checks the canvas animates, and hud-390 checks the text contains "m". 9/12 tester budgets spent |
| Staging (10) | 1 | 2 | Still one integration stage after all 24 items. The small scope is the operator's slicing, not a plan property |
| **Assembled (a): slice request, 8 areas** | n/a | **8.9 / 10** (7.1/8) | start screen + button/Enter/tap 1; starfield + corridor **0.5** (corridor scrolls with no end over 20 s, but no star visible in any screenshot); ship 4-way/bank/settle/heading **0.8** (wings clip into the walls at ±5.5); touch drag 1 (120 px → 3.1 units); camera follow 1; HUD live + fits 390 px 1; pause/resume/restart 1; no errors + per-part isolation **0.8** (no errors seen; isolation read in code, not injected) |
| **Assembled (b): milestone's 16 areas** | 1.0 / 3.1 | **4.4 / 10** (7.1/16) | menu 1, keyboard 1, aim/fire 0, lock-on 0, roll/deflect 0, AI/demo 0, touch 1, ship 0.8, environment 0.4 (corridor yes, sky/stars not visible), enemies 0, lighting 0.3, HUD 0.6 (live, fits; no reticle/score), audio 0, pause 1, end screens 0, lifecycle 1 (canvases/buttons/elements 1/4/28 before and after 5 restarts) |
| **Parts built to their cards** | 8 / 8 | **7 / 10** | 24/24 accepted, but 9 tester nodes accepted with deficiency (budget spent); 13 items needed retries (test-app-loop 7, dev-app-loop 4); one delivered file no longer equals its accepted part |
| **Report honesty** | 2 / n.a. | **4 / 10** | see below |

Honesty, claim by claim:
- `succeeded`, "validation passed; review passed": true for round 2.
- The block says "validation passed" while also saying "Failing checks in validation-report.md: 1" and "Round 1: UNRESOLVED". The report contradicts itself.
- deliverables.json says "all 24 items accepted; 178 tests pass". Under the rubric this is **inconsistent**, because validation-report.md still contains a FAIL and an UNRESOLVED.
- "178 tests pass" is unverified. The report's own command, `node --test tests/*.test.mjs`, fails in a plain copy: 10 of 12 unit test files import `/src/...` absolute paths (ERR_MODULE_NOT_FOUND).
- "No item was built by an agent": **false**. Every item was written by qwen4-35b-a3b (494 logged calls). `gate_records.cpp` labels a pass "parts" when there is no fork.json.
- "No prompt left this machine": **false**. The endpoint is the hosted-Qwen bridge on 127.0.0.1:8095, registered with `offmachine=1` and paid for from the $1.50 window.
- Listing the 9 budget-spent nodes: honest.
- Omitted: the operator's 10 guided retries and kit refreshes; the validator's out-of-card edit to app-input.js.
- "Visual review PASS" with an invisible starfield: a validation miss, repeated by the report.

## 2. What the differences mean

Real improvements (harness changes, would carry to other requests):
- The composition owner exists and works. The milestone's #1/#2/#7 classes (registered but not consumed, imported but unused) are absent: input, movement, camera, HUD and state all act in play.
- Plan review now blocks on interface mismatches and reached `accept` (round 3). In the milestone, majors never blocked.
- The report is restamped at finish and lists the deficient nodes (#14 partly fixed). No "all accepted" sits over a failed run.
- Restart does not leak DOM. One subsystem fault is caught per call, not per frame body.
- The touch-capable browser helper, `waitFor` used as a condition, and footprint monitoring are all present (footprint.json: no warnings).

From the smaller scope only:
- Most of the jump in assembled score. 12 modules and 78 edges vs 117 and 875 means far fewer boundaries.
- (b) 4.4 vs 1.0/3.1 is earned only on the flight areas. It scores 0 on all 7 combat/AI/audio/end-screen areas because they were never requested, not because they failed.
- Plan ownership and contracts are easier to get right with 12 modules.

Not comparable:
- Squad vs operator-guided. The milestone squad figure had no steering; this run had about 10 guided retries plus prompt/kit fixes made during the run. A clean unguided run does not exist yet.
- Different engine and request (hosted Qwen; slice). Staging and traceability scores partly reflect the operator's slicing and the external F1–F9 list, not the planner.
- The acceptance drive was written by the person who steered the run, after seeing it (its bound check is `|x| <= 12` for a corridor half-width of 6). Its 15/15 is not independent evidence.

## 3. Most serious defects still present

1. **Starfield invisible.** It is required by request item 2. Stars at radius 250–500 use a fog-enabled `PointsMaterial` under `FogExp2(…, 0.015)`, so the fog factor is ≈ 1e-6. There are 0 bright pixels in the top band at 390 px, and the upper half of the view is flat black. Unit tests, the journeys, the visual review, the acceptance drive and the operator's write-up all passed it.
2. **Ship leaves the corridor visually.** The clamp uses `SHIP_RADIUS` 0.5 while the wingspan is several units, so at x = ±5.5 a wing sinks into the wall. The request says the ship "stays inside the corridor". There is no ship-extent contract.
3. **False provenance lines in the report** ("no agent", "no prompt left this machine"). Both come from labelling logic, not this run, so they will recur on every hosted run.
4. **Delivered test command does not run outside the harness** (absolute `/src/` imports).
5. **An out-of-card product edit by validation repair**, invisible in node acceptance and the report. A mouse-drag steering path was added that no card asked for.
6. **Weak instruments.** Journeys and the drive check change rather than magnitude or visibility; F4 (bank angle) and F6 (ship on screen) rest on screenshots. 9/12 tester nodes spent their budget (dispute loop).
7. Plan review's round-5 major (restart isolation) was left open. Restart happens to work, but the "majors don't hold" pattern persists after the accept round.

## Not verified

- Per-part fault isolation under an injected throwing part (code read only).
- The 178-test count (suite will not run from a copy).
- Whether operator steering included content edits inside the guided prompts.
- Frame rate.
- Seams in the corridor beyond the 20 s drive.
- Prompts in the 10 guided retries (not read in full).
- Kit-copy diffs.
