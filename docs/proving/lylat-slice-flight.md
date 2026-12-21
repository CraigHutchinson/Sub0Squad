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
