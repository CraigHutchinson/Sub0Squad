# Proving slice: the Lylat flight core

The first workstream taken on its own through plan, build and review, to prove the harness before widening towards the [Lylat target](lylat-iteration-target.md). The request is
[validation/plan_bench/requests/flight-corridor.txt](../../validation/plan_bench/requests/flight-corridor.txt). Each later slice (combat, progress, audio) is added on top of an
accepted one.

## Review criteria, fixed before the first run

Each is checked on the delivered product, by driving it, not by reading its tests. A plan passes the first gate only when every criterion has an owning item and a named check.

| # | Criterion | Checked by |
|---|---|---|
| F1 | Start screen over a running scene; Start by button, Enter or tap hides it | drive: click, key, tap |
| F2 | Starfield and corridor visible, scrolling, no gaps or end over a long run | frame pixels at several distances; 60 s run |
| F3 | Arrow keys and WASD move the ship four ways, bounded by the corridor | state before and after against an idle run of the same length |
| F4 | Ship nose points forward; banks into a turn; levels on release | screenshot; roll sign against the direction held |
| F5 | Drag on a 390 px screen moves the ship; no keyboard needed | touch drive at 390×844 |
| F6 | Camera follows and keeps the ship on screen at the corridor's limits | ship's projected position stays in view |
| F7 | HUD values change in flight and fit 390 px | DOM text before and after; element boxes |
| F8 | Pause, resume and restart work | state frozen, then moving, then reset |
| F9 | No console errors; one failing part does not stop the loop | drive error list; injected throwing part |

## Plan gate (before any build money is spent)

1. Every F row has one owning item, and the entry item's card lists each call it makes (the run-2 failure was a flat star with no composer).
2. Every F row has an acceptance line and a named check.
3. One owner for each shared convention: forward and up axes, the handles between modules, the shape of a corridor segment.
4. The plan is small enough to review by eye. A slice that plans as dozens of modules is refused and the request or prompts are fixed.

## Record

Runs, plan verdicts, findings and the harness changes they led to are added here, newest last.

### 2026-12-21: planning (engine: hosted Qwen through the bridge, $1.50 window)

| Run | Process | Plan | Review rounds (round, verdict, major or blocking) | Developer cards with only "tests pass" | Verdict against the gate |
|---|---|---|---|---|---|
| run-1 | `planned` (the default for a real model) | 14 items, 2 calls, $0.003 | none: the process runs no plan review | 7 of 7 | refused: no named checks, a contract contradiction, no owner for camera follow or surviving a failing part |
| run-2 | `full-polish` | 18 items (9 modules), 81 calls, $0.053 total | (1, revise, 5) (2, revise, 4) (3, revise, 2) (4, revise, 2) (5, revise, 1) (6, revise, 0), never accepted | 6 of 9 | refused: two findings returned unchanged for three rounds |
| run-3 | `full-polish`, after the fixes below | 18 items (9 modules), about 83 calls, $0.06 | (1, revise, 2) (2, accept, 0); 3 and 4 are polish | none | passed: every criterion has an owning module and a named check; shared values have one owner |

Fixes from run-2: a revision turn now amends its own earlier cards and is told findings outrank the design's `Provides` line (`planner/revision.md`); a developer card whose acceptance says only that
tests pass is refused (`hollowAcceptance`). One sample per row: the difference is evidence, not a measured rate.

Open: the default real-model process (`planned`) reviews no plan (backlog).

### 2026-12-21: build (run-3, resumed from its accepted plan)

The daemon ended part way (a runner thread refused under a process cap set too tight; intervention 146), was fixed, restarted and recovered the run.

Build (run-3): 15 of 18 items accepted before `dev-app-ship` failed after 7 attempts. Cause: the accepted plan gave the ship state two owners (`update(shipState, ...)` changes the caller's
object, `getShipState()` returns the module's own), which plan review did not see; the reviewer prompt now asks for one owner per value. Also found on the way: a retry leaves the node's
blocker requests open, a browser that could not start was judged as a failed test, and failing developer attempts sent test authors round up to eleven times (all in the backlog).
The node was retried with one sentence of owner guidance.
The retried nodes passed (17 of 18); the entry node then failed its gate because the delivered one-file page rendered nothing: the design gave `app.core` the composing job while its `Needs` listed
only the config module, so `core` loaded its parts with `import()` of paths at run time (and swallowed the failure), which the one-file page cannot do. The designer prompt now requires `Needs` to list
everything a module creates or calls, and the web Kit brief forbids loading product modules by path. Served as separate files the same build renders the corridor, stars, ship, start screen and HUD.

### 2026-12-22: run-4, all 24 items accepted

The same request after the composer fix. Build and integration completed; the harness's own final browser drive passed its eight journeys (start by button and Enter, live HUD, pause, resume, restart,
touch drag, 390 px HUD). The one failing generated test passed mouse points in a form the browser helper does not take.

Checked independently against F1 to F9 by driving the delivered one-file page: 13 of 14 checks passed (F5 failed: a 120 px drag moved the ship 0.1), and the screenshots showed F4 failing as well
(the ship rolled to about 70 degrees and the camera with it, far enough to see outside the corridor). Neither was caught by the unit tests or the journeys, which assert that something changes, not
how much. Both were magnitude slips (roll = 0.4 x velocity unclamped; touch scaled by 0.03) and were fed back as one line of guidance each on the two nodes.

Harness changes this slice led to: plan revisions amend their cards and outrank the design; hollow acceptance refused; composers list what they wire (and no loading by path); a reviewer is found when
hosted; plan review asks for one owner per value; a fence opened and never closed is stripped; a refused thread fails one job, not the daemon; footprint monitoring and orphan reaping; the fake DOM
refuses what a browser refuses. See interventions 146 to 151.

### 2026-12-22: run-4 product, all fixed criteria pass

After targeted retries (roll clamp, touch scale, corridor behind the camera, renderer sized from the window) the delivered one-file page passes 15 of 15 checks of
[flight-corridor.accept.mjs](../../validation/plan_bench/requests/flight-corridor.accept.mjs) (run it from the product folder: `node accept.mjs`), covering F1 to F3 and F5 to F9; F4 (nose forward, readable bank)
and the corridor filling the view were judged from screenshots and pass.

The harness's own verdict is still "failed: validation failed twice": the validator's generated integration tests wait with `page.waitFor(() => new Promise(...))`, which never becomes true (backlog). With
those waits replaced by plain delays on a copy, 14 of 16 pass; the two left expect a distance of exactly 0 after a restart while the game is already flying again.

Cost: about $0.94 of one $1.50 window, over four planning runs and two builds. Manual steers on the last run: 9 guided retries, one kit copy refreshed. Each was either turned into a harness fix or recorded
in the backlog; a clean run with none has not been done yet.

### 2026-12-22: the harness's own verdict is "succeeded"

The remaining validation failures were the harness's instruments: the browser helper could not send touch, so no generated phone test could pass a page that listens for touch (intervention 154), and
generated tests used `waitFor` as a delay (153). With both fixed, and one more guided retry on the camera (it clipped the walls when banking), run-4 finished `succeeded`: all nodes accepted,
integration, validation (round 2: repaired on the first attempt, drive and visual review pass) and review passed, and the acceptance drive passes 15 of 15.

The verdict carries `accepted with deficiencies`: several tester nodes spent their whole pass budget (the dispute loop in the backlog). Manual steers on this run in total: 10 guided retries and two
refreshes of the run's kit copy. A clean run with none is the next proof.
