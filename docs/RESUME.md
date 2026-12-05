# Resume here

Where the work stands and what comes next. **What has been done is in `git log`**, not here. The goals and ways of working are [PROJECT.md](PROJECT.md); the
standing rules are [STATUS.md](STATUS.md) section 6; the open work is [BACKLOG.md](BACKLOG.md).

## Next

1. **The Canvas backbone** ([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md)), the viewer included
   ([sessions/canvas-front-door.md](sessions/canvas-front-door.md); none of the viewer part is built).
2. **Many writers on one file** ([sessions/many-writers-after-backbone.md](sessions/many-writers-after-backbone.md)): backbone steps K1 to K4 first. Six owner
   choices are open there, each with a default. R1, S1, P1, the rest of A1, D3 to D6 and the rating kit can go ahead.
3. **Design first** ([sessions/design-first.md](sessions/design-first.md)). The `design.md` projection, `mock-designer`, `llm-designer`, nested region claims, the
   one-page skeleton, the shared-page calls and the test-name ratchet exist as libraries and flags; **no built-in process uses them**, so a real run is unchanged.
4. **Folding**, which the many-writers work rests on: Sub0Canvas
   [FOLDING.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/FOLDING.md). Canvas's wrong-writes fixes are in and used here (strict reply framing,
   claims that nest), and this build compiles its private tree-sitter Python outliner. The authoring loop feeds issued fold rows back to the Canvas echo window.
   Moving compact fold-line parsing and the `path:line` issue-focus round trip onto structured rows remains part of the shared-budget migration.
5. **Traceability before the front door's F1** ([sessions/traceability-f1.md](sessions/traceability-f1.md)).

## The test request and what runs have shown

The standing request is [requests/browser-os.txt](requests/browser-os.txt), kept word for word. The best run so far (2026-12-02, a small local model, two slots)
had all 14 items accepted and a page that opens from disk but falls short: windows stack and cannot be dragged, a reopened window is empty, the second game is a
straight road, and the delivered page carries its own `boot` while the tested module never builds the taskbar. **The gates check too little:** nothing exercises
close and reopen, and nothing ties the page to the module tested as it. Run records are kept outside the repository.

A repeat on 2026-12-03 with four slots of the same context, the canvas store and the built-page check on, **failed**: 13 items accepted, 3 failed and 8 not
started, so no page was built. The three that failed were test items refused by the tester gate (too few tests failing against the stub, or too few run), the
fixed share [BACKLOG.md](BACKLOG.md) already questions. One run each way: it does not show that four slots or the newer build is worse.

## The proving ladder

Each rung is run only once the rung below passes.

| Rung | What one run is | Open |
|---|---|---|
| Hello world | `sub0squad do "Write a hello world app in C++"` through the planned process | not yet run on a local model |
| T0 | one worker, one seeded edit on the reference calculator (`validation/tiers/run_t0.sh`, `gate_t0.py`) | not passed; the failures are in the whole-engine cases |
| T1 | one worker builds the calculator against the owner's tests | closed until T0 passes |
| T2 | the same plan with forked sections | closed behind T1 |
| Clean slate | the scientific calculator from the request alone | builds and passes; the design gaps are in [BACKLOG.md](BACKLOG.md) |

Commands and the operator session: [DEV_SETUP.md](DEV_SETUP.md#isolated-t0-and-t1-operator-session). The tier work's brief:
[sessions/tier-work-resume.md](sessions/tier-work-resume.md).

## Engine

A local OpenAI-compatible server holds port 8092. The owner's current choice is Basalt 0.6.2 with Inkling 2 Mini; the slot count and context per slot are chosen
per run (6, 4, 2 or 1 slots) and **the settings are to be checked before the next real run**: the context each slot gets, that the squad's context limit fits it,
and the speed at 4 against 6 slots.
