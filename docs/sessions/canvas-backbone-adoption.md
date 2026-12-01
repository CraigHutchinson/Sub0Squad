# Follow-up session: adopt Sub0Canvas as the squad's backbone (migration plan)

Status: open (written 2026-11-23, brought up to date 2026-12-01). Phase 1 is done except its T0 check. Phase 2 is built; three pieces of its evidence are open.
Backlog: [layered document, the backbone](../BACKLOG.md#next-what-the-experiments-need). The library side, all in Sub0Canvas:
[docs/BACKLOG.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/BACKLOG.md) item 2 (the release and this PR),
[docs/INTEGRATION.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/INTEGRATION.md) (how a change reaches this repository, and the
full "v0.5.0 breaking" list), [docs/BACKBONE.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/BACKBONE.md) sections 8 (how the
squad's pieces become layers) and 10 (slices), [docs/MOCK_SQUAD.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/MOCK_SQUAD.md)
section 7 (what the mock squad found for this repository).

## Goal

Sub0Canvas is the one home of the canvas backend this repository uses. It arrives in phases, each a pull request that
adds the squad's side behind an option where behaviour could change, and carries its own evidence. Behaviour must not regress on the squad's tests or
on T0. Backbone mechanisms are built in Sub0Canvas, never here.

| phase | what lands here | state |
|---|---|---|
| 1 | turn control and the reply applier move to the library; the pin is a tag | done 2026-11-23 (pin `v0.3.0`); the T0 check is open |
| 2 | the one `layered-doc-1` format, `%2F` revision names, the changed API; Sub0 dependencies follow `main` | built 2026-12-01; open evidence below |
| 3 | the gate verdict through a per-attempt `Store`, then its log on disk | after phase 2 |
| 4 | the orchestration layer, then a scheduler subscription | after phase 3 |
| alongside | the job journal onto Sub0Fabric's log, behind an option | after Fabric's protocol and transports (Sub0Canvas backlog item 6) |

## What is known (checked 2026-12-01)

- The Sub0 libraries follow `main` here (the owner, 2026-12-01: use the latest `main` of all; [DEV_SETUP.md](../DEV_SETUP.md) "Pin policy"), so a change on
  Sub0Canvas `main` reaches the next fresh build without a pin bump. The phases below are still one pull request each.
- Verified against Sub0Canvas `7ec88b3` (past `v0.5.0`: the module split and agent review needed no change here). This repository uses none of the other new
  surfaces yet. Its macOS build fails (not a platform this repository uses).
- On a machine where `CPM_Sub0Canvas_SOURCE` points at a sibling checkout, a build takes that checkout, not `main` on GitHub.

## Phase 1 remainder: the T0 check (owner-run)

Run a short T0 on the simple profile, on the cases that exercise refusals and cut-offs (`half-written`, `undeclared-member`;
`validation/tiers/run_t0.sh`, one loop at a time), and compare with the last cohort. The one intended change is that the library's `applyReply` is
all-or-nothing (a refusal leaves the canvas as it was). Any other difference is a bug: record which. It needs the shared engine. It may be run once on
the phase 2 pin, covering both phases, if the phase 1 pin was never measured; say so in the outcome, because a difference then has two causes.

One `test_canvas_agent` failure in a first full run on 2026-11-23 was not captured and did not recur. If it returns, capture it.

## Phase 2: what is left

- One attempt with several turns opens in the Sub0Canvas viewer page and *Trace across turns* follows an issue by `id`. The 2026-12-01 attempts had one turn each.
- The rendered messages show that the format change alone changes no prompt (compare a recorded run across the two pins). Not shown yet.
- Owner-run: capture a real attempt with compiler diagnostics at several places, written by the new writer. It replaces the converted `fixtures/golden` in
  Sub0Canvas (R-U1-4).
- The pull request: run it with real review comments on real lines and do not squash them away (Sub0Canvas uses these as data for its GitHub view). Then close
  Sub0Canvas backlog item 2.

## Phases 3 and 4: the store, then orchestration

In this order, each its own PR, each behind an option that is off by default (Sub0Canvas `docs/BACKBONE.md` section 8):

1. The canvas loop builds its verdict through a `Store` with a `MemoryLog` per attempt. Check: `test_canvas_agent` and `test_blocks` unchanged and the
   verdict text byte-identical over the recorded replies (0 changed bytes, option on).
2. The store's log is written to the attempt directory beside `layers/`.
3. The daemon writes the orchestration layer (one item per workflow node); the portal and the viewer read it. The journal stays the truth for job state.
4. Only then may a scheduler subscription replace a direct call.

Fork executor, later: write claims per section, a seeded conflict refused with the holder named (B3). Which loop parts should become library code is
open: Sub0Canvas `docs/MOCK_SQUAD.md` sections 6 and 7.

## Consolidation to make (owner, 2026-12-01)

> Todays review tasks likely need to fit wihtin the canvas backbone integration plan - so note on the folow up to ensure the consolidation is made

Not yet done. Fit each of these into this plan's phases, or say why it stays outside; then this brief is the one place for their order, and the others link
here. The owner's entries are quoted in [../BACKLOG.md](../BACKLOG.md), 2026-12-01.

| Work | Where it is now |
|---|---|
| The plan as a prose layer on the canvas instead of fixed JSON (potential major rework) | BACKLOG |
| One delegation and split way of working for every discipline; the plan divided by skeleton, fold and split; the architect keeps it coherent | BACKLOG; [plan-decomposition.md](plan-decomposition.md) (to be revised) |
| Kept work, recorded deficiencies, a `deficiencies` and a `proposals` layer, the model arbitrator, planning as an ongoing activity | [living-delivery.md](living-delivery.md) |
| The delegation-grain lever and micro-delegation on hello world | [living-delivery.md](living-delivery.md) section 9 |
| No project-specific assumptions, the reported parallelism ceiling, the daemon workflow | [generic-harness.md](generic-harness.md) (next priority: say how it orders against these phases) |

## Done means

- Phase 1: this repository holds no copy of turn control or the reply applier (true today:
  `grep -rn applyCanvasReply src include` is empty), and the T0 check matches the last cohort or its differences are explained.
- Phase 2: a fresh build against Sub0Canvas `main` is green; no `_` revision name is written or read (`fork.cpp` and the portal
  included); the evidence above is in the PR and in [LAYERED_DOCUMENT.md](../LAYERED_DOCUMENT.md), every regression named; Sub0Canvas's backlog
  item 2 is closed in a change there.
- Phases 3 and 4: each step's check passes with its option on, and nothing changes with it off. When phase 2 closes, move these two phases to a brief
  of their own if they have grown.

## Environment and constraints

Windows host. Sub0Squad: MinGW dev tree `out/build/mingw-dev`; the pre-push hook builds `out/build/default`, and a running daemon or portal exe
locks it. Sub0Canvas: `cmake --preset default -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++`, `ctest --preset quick|full`,
`npm test`. Both may share one `CPM_SOURCE_CACHE`. A change to the library is made in Sub0Canvas first and reaches a fresh build here from its `main`. The owner's
rules: [STATUS.md](../STATUS.md) section 6 and Sub0Canvas `AGENTS.md` ("Rules"). In particular: commit as you go, confirm before pushing or tagging,
and never skip hooks.

## Outcome, phase 1 (2026-11-23)

Sub0Canvas `8bf7024` upstreamed `Runaway::detail` and `endsInsideBlock` (R-TURN-6, R-TURN-7); v0.3.0 is tagged and its full CI tier passed. This
repository pins `v0.3.0`, holds no copy of turn control or the reply applier, and `test_blocks` keeps its recorded replies and drops only
turn-control checks Sub0Canvas's `test_turn_control` holds. `Runaway` declares `detail` after `keep`, the squad's order; its one positional call
site now uses designated initialisers. These commits are on `main`.

Checked then: `ctest` 47/47 on a fresh build against the tag with `CPM_Sub0Canvas_SOURCE` cleared (`out/build/pin`); 47/47 and quick 15/15 on the
dev tree; layering and test-coverage checks pass.

Not done: the T0 comparison (above). The first version of this brief was wrong in two places: `daemon_governance.cpp:129` is
`RequestRecord::detail`, and `llm_agent.cpp` and `planner.cpp` used `applyAsTransactions` while `blocks.cpp` and `canvas_agent.cpp` used
`applyCanvasReply`.

## Outcome, phase 2 (2026-12-01)

Changed here: the canvas loop fills a `SnapshotSpec` (each turn file carries the events since the one before and each text once; a second verdict in one turn
rewrites its file from the same starting point, which the plan had not covered); revision files and every reader of them use `revisionFileName` (the plan's
list missed the test's own parsing of those names); `applyEdits` returns `std::expected`. Attempts written before this have the older shape and names.

Found by the smoke and fixed: when one reply committed twice, only the newest revision reached disk, so the portal asked for the missing one every second
(`persistCanvas` now writes every revision not yet on disk; `test_canvas_agent` holds it). Whether the old pin did the same was not checked.

Checked: a new build directory with every CPM override and the source cache cleared (Sub0Canvas `7ec88b3`, Sub0Platform `0e675b4`, Sub0Pub `e7e8fc3`,
Sub0Perf `2edad64`, Sub0Pipeline `3d11ffe`, Version.cmake `8c4899b`; MinGW GCC, Release), full test suite. The four `layers/` directories of the smoke's
seeded cases load in the viewer's own loader with no problems, every issue with an `id`. In the portal, a real attempt's newest revision loads under its
`%2F` name.

**The squad smoke** (the owner's request; Claude Haiku 5.5 at low effort through `validation/engines/claude_bridge.py`, so every prompt left the machine;
program `0.0.0-312-gaa185e3`, before the revision fix):

| run | result |
|---|---|
| "Write a hello world app in C++", planned process, forked developer | succeeded: both items first attempt, 3 tests pass, the program run by hand prints `Hello, World!` |
| seeded cases `compile-typo`, `fix-two-bugs`, `undeclared-member`, `half-written` (canvas, legacy profile, issue layer forced on, 1 run each) | all succeeded, 1 attempt, 2 turns each |

21 model calls, no errors, no tool use, 0.027 USD as the CLI reports it. This is not the T0 check (another model, a forced layer, one run a case; the gate reads
INCOMPLETE) and not the ladder's local rung. What it showed about the harness is in [BACKLOG.md](../BACKLOG.md#now-the-proving-ladder-and-reasoned-workflow-decisions-owner-2026-11-23).
