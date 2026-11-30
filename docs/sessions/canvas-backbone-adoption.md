# Follow-up session: adopt Sub0Canvas as the squad's backbone (migration plan)

Status: open (written 2026-11-23, brought up to date 2026-11-30). Phase 1 is done except its T0 check. Phase 2, the next Sub0Canvas tag, is next.
Backlog: [layered document, the backbone](../BACKLOG.md#next-what-the-experiments-need). The library side, all in Sub0Canvas:
[docs/BACKLOG.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/BACKLOG.md) item 2 (the release and this PR),
[docs/INTEGRATION.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/INTEGRATION.md) (how a change reaches this repository, and the
full "v0.5.0 breaking" list), [docs/BACKBONE.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/BACKBONE.md) sections 8 (how the
squad's pieces become layers) and 10 (slices), [docs/MOCK_SQUAD.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/MOCK_SQUAD.md)
section 7 (what the mock squad found for this repository).

## Goal

Sub0Canvas is the one home of the canvas backend this repository uses. It arrives in phases, each a pull request that bumps the pin to a release tag,
adds the squad's side behind an option where behaviour could change, and carries its own evidence. Behaviour must not regress on the squad's tests or
on T0. Backbone mechanisms are built in Sub0Canvas, never here.

| phase | what lands here | state |
|---|---|---|
| 1 | turn control and the reply applier move to the library; the pin is a tag | done 2026-11-23 (pin `v0.3.0`); the T0 check is open |
| 2 | the one `layered-doc-1` format, `%2F` revision names, the changed API | **next**; waits on the Sub0Canvas v0.5.0 tag |
| 3 | the gate verdict through a per-attempt `Store`, then its log on disk | after phase 2 |
| 4 | the orchestration layer, then a scheduler subscription | after phase 3 |
| alongside | the job journal onto Sub0Fabric's log, behind an option | after Fabric's protocol and transports (Sub0Canvas backlog item 6) |

## What is known (checked 2026-11-30)

- This repository's `main` (`5ebbf54`) pins Sub0Canvas `v0.3.0`. The newest Sub0Canvas tag is `v0.4.0`; there is no `v0.5.0` yet. Do not stop at
  `v0.4.0`: the format changes after it, so go from `v0.3.0` to `v0.5.0` in one PR.
- Sub0Canvas `main` (`f564bab`) is far past `v0.4.0`: the C++23 adoption, the one-format cleanup, a native block protocol, a Git browse session,
  MSVC and Windows Clang builds. The squad consumes none of the new surfaces yet.
- **This repository does not compile against Sub0Canvas `main`.** On a machine where `CPM_Sub0Canvas_SOURCE` points at a sibling checkout of `main`
  (the owner's Windows machine sets it for the user), a fresh configure builds that checkout, not the pin. Until phase 2 lands, clear the variable
  for ordinary work here:

      CPM_Sub0Canvas_SOURCE= cmake --preset default

  An existing build directory keeps the cached value; reconfigure a fresh one, or pass `-DCPM_Sub0Canvas_SOURCE=` to drop it.
- Measured by building `5ebbf54` against `f564bab` (MinGW GCC, Release, `-k 0`): configure passes and there are three compile errors. They are the
  first three rows of the table below. The build stops there, so **no test ran** against the new library.
- The compiler finds only part of the work. The revision-file names change silently (the last rows).

## Phase 1 remainder: the T0 check (owner-run)

Run a short T0 on the simple profile, on the cases that exercise refusals and cut-offs (`half-written`, `undeclared-member`;
`validation/tiers/run_t0.sh`, one loop at a time), and compare with the last cohort. The one intended change is that the library's `applyReply` is
all-or-nothing (a refusal leaves the canvas as it was). Any other difference is a bug: record which. It needs the shared engine. It may be run once on
the phase 2 pin, covering both phases, if the phase 1 pin was never measured; say so in the outcome, because a difference then has two causes.

One `test_canvas_agent` failure in a first full run on 2026-11-23 was not captured and did not recur. If it returns, capture it.

## Phase 2: take Sub0Canvas v0.5.0

### Before the pull request (in Sub0Canvas, backlog item 2)

The tag needs the owner's go-ahead and one hosted full-tier run, including once the MSVC, macOS and sanitizer legs, which have never run.
A branch here may be built and tested earlier against a sibling checkout, but never push a pin to a tag that is not on GitHub.

### The changes here

| where | today | becomes |
|---|---|---|
| `src/canvas_agent.cpp:434` | `layeredJson(calls, files, revisions, blockIndex, {{"issues", issues}})` | fill a `SnapshotSpec` (`turn`, `files`, `revisions`, `layers`), set `layerMeta["issues"] = issuesLayerMeta()`, keep `eventsFrom` and a `std::set<std::string> textsCarried` for the attempt beside `blockIndex` (set `eventsFrom` to the events earlier turns wrote, then advance it), call `layeredJson(spec, blockIndex)` |
| `src/blocks.cpp:122` | `applyEdits(text, c.base, allowed, err)` | returns `std::expected`; the reason is `.error()` |
| `src/llm_agent.cpp:325` | `applyEdits(asEdits, currentFiles, allowed, conflictError)` | the same |
| `src/canvas_agent.cpp:240` (`persistCanvas`) | writes `canvas/<path with / as _>.rN` | `canvas/` + `revisionFileName(path, revision)` (`%` as `%25`, `/` as `%2F`; the `_` form made `src/a_b.cpp` and `src_a/b.cpp` one name) |
| `src/fork.cpp:505` | rebuilds the `_` name to restore a removed section from an earlier attempt | `revisionFileName`. **Compiles either way; missed, it silently restores nothing** |
| `web/portal.js:495` (`revPath`) and the comment at `:425` | builds the `_` name | encode `%` first, then `/` (`replace(/%/g,'%25').replace(/\//g,'%2F')`). The page already passes the name through `encodeURIComponent` and the server decodes once; check that with a test |
| `tests/test_fork.cpp`, `tests/test_canvas_agent.cpp`, `tests/test_executors.cpp`, `tests/test_nearpass.cpp`, `tests/portal_page_test.js` | read or write `src_calc.cpp.rN`, `calc_engine.py.rN` | the new names; the checks on `layers/turn-N.json` follow the new shape |
| `cmake/dependencies.cmake` | `GIT_TAG v0.3.0` and its comment | `v0.5.0` |
| `docs/CANVAS.md`, `docs/LAYERED_DOCUMENT.md`, the comment in `src/agent_impl.hpp:71` | describe the old names and shape | the new ones |

What else the format changes: each turn file carries only its own events (from `eventsFrom`), and each text once per attempt, in a `texts` table, by
content id. A consumer of `layers/` must read the turns in order. The Sub0Canvas viewer reads only this shape, so **attempts written before this PR
no longer open in it**; keep `v0.3.0`'s viewer if an old run must be opened. Issue item keys (`issues/<kind>/<hex>`) are derived differently:
do not compare a stored key across the pins.

The other removed symbols in the "v0.5.0 breaking" list have no use here (searched 2026-11-30: no include of the store, inbox, claims, session, view,
query or resolver headers). `CanvasChange` gained a `spans` member and `Canvas` behaviour around multi-operation transactions changed with it: this
compiles, so `test_blocks`' recorded replies and `test_canvas_agent` are what must show nothing moved. The floor is GCC 14.

### Evidence

- `ctest` full and the pre-push gate, on a fresh build against the tag **with `CPM_Sub0Canvas_SOURCE` cleared**. Run the portal page test, and open
  one canvas attempt in the portal to see its revisions load.
- `test_blocks`' recorded replies unchanged.
- One real attempt's `layers/` opens in the Sub0Canvas viewer, and *Trace across turns* follows an issue by `id`.
- When what a model sees changes, a T0 A/B with an off arm, 5 or more runs per arm (Sub0Canvas `docs/INTEGRATION.md`). The format change alone does
  not change a prompt; show that with the rendered messages.
- Owner-run: capture a real attempt with compiler diagnostics at several places, written by the new writer. It replaces the converted
  `fixtures/golden` in Sub0Canvas (R-U1-4).
- Run the PR with real review comments on real lines and do not squash them away: Sub0Canvas uses these PRs as data for its GitHub view.

## Phases 3 and 4: the store, then orchestration

In this order, each its own PR and pin bump, each behind an option that is off by default (Sub0Canvas `docs/BACKBONE.md` section 8):

1. The canvas loop builds its verdict through a `Store` with a `MemoryLog` per attempt. Check: `test_canvas_agent` and `test_blocks` unchanged and the
   verdict text byte-identical over the recorded replies (0 changed bytes, option on).
2. The store's log is written to the attempt directory beside `layers/`.
3. The daemon writes the orchestration layer (one item per workflow node); the portal and the viewer read it. The journal stays the truth for job state.
4. Only then may a scheduler subscription replace a direct call.

Fork executor, later: write claims per section, a seeded conflict refused with the holder named (B3). Which loop parts should become library code is
open: Sub0Canvas `docs/MOCK_SQUAD.md` sections 6 and 7.

## Done means

- Phase 1: this repository pins a release tag and holds no copy of turn control or the reply applier (true today:
  `grep -rn applyCanvasReply src include` is empty), and the T0 check matches the last cohort or its differences are explained.
- Phase 2: the pin is `v0.5.0`; a fresh build against the tag is green; no `_` revision name is written or read (`fork.cpp` and the portal
  included); the evidence above is in the PR and in [LAYERED_DOCUMENT.md](../LAYERED_DOCUMENT.md), every regression named; Sub0Canvas's backlog
  item 2 is closed in a change there.
- Phases 3 and 4: each step's check passes with its option on, and nothing changes with it off. When phase 2 closes, move these two phases to a brief
  of their own if they have grown.

## Environment and constraints

Windows host. Sub0Squad: MinGW dev tree `out/build/mingw-dev`; the pre-push hook builds `out/build/default`, and a running daemon or portal exe
locks it. Sub0Canvas: `cmake --preset default -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++`, `ctest --preset quick|full`,
`npm test`. Both may share one `CPM_SOURCE_CACHE`. A change to the library is made in Sub0Canvas first, then the pin is bumped here. The owner's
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
