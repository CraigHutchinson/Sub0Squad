# Follow-up session: adopt Sub0Canvas as the squad's backbone (migration plan)

**This, the Canvas backbone, is the next milestone (owner, 2026-12-01), and it includes the Canvas viewer as the backbone of the portal view** ("The viewer
and the portal", below).

Status: open (written 2026-11-23, brought up to date 2026-12-01). Phase 1 is done except its T0 check. Phase 2 is built; three pieces of its evidence are open.
**The one consolidated plan** of the 2026-12-01 concerns is merged into these phases: "The consolidated order" below and [unified-workflow.md](unified-workflow.md).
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
| 5 | every activity on the canvas: `control`, `test` and `bench` layers, a coverage test that fails on any activity no canvas node reaches, the cleanup of side files (owner, 2026-12-01, concern 21) | with the unified workflow's U5, after phase 4 |
| alongside | the job journal onto Sub0Fabric's log, behind an option | after Fabric's protocol and transports (Sub0Canvas backlog item 6) |

**The consolidated order (2026-12-01).** The owner's concerns of 2026-12-01 are one package, designed in [unified-workflow.md](unified-workflow.md); its phases
U0 to U8 are merged with these: **U0** honest limits and uniform reads, and **U1** the daemon and the engine (both now, beside phase 2's open evidence) → **U2**
faults and kept work → **phase 3** (the store) → **U3** the plan as documents on the canvas and deliverables as projections → **U4** the one delegation cycle →
**phase 4** (orchestration) → **U5** layers, temporary scopes and Sub0Canvas's viewer, with **phase 5** (every activity on the canvas) → **U6** micro-delegation,
**U7** planning from code → **U8** the A/B shootouts and the T0 ceiling exercise. Dependencies, tests seen failing first and deletions per phase:
[unified-workflow.md](unified-workflow.md) section 14; the work that can start now: its section 15. This brief keeps the detail of phases 1 to 5.

## The squad works through the canvas: query, delegate, push back (owner, 2026-12-01)

> Lets include this into the Canvas backbone work plan - lets stop the current run and make the planned changes as the agent shall use the unified workflow at
> which the canvas allows access to any/all the necessary requested information - the model will be able to query, delegate, push-back etc.

This is part of the backbone plan, not an extra beside it. An agent in the unified workflow reaches everything through the canvas:
* **Query:** whatever it asks to see on the project's canvas, it is given: a part, its stub or its real body, a neighbour, a helper the harness provides, a
  record. The fold is what is shown without asking, never a wall. Each read is answered and recorded. What a role may **write** is unchanged, and the outside
  graders are not on the canvas.
* **Delegate:** it divides its part and hands the pieces down.
* **Push back:** it questions or asks for something to be included, and is answered ([unified-workflow.md](unified-workflow.md) 3.9).

**Started now, ahead of the store** (they work on today's per-attempt canvas, and phases 3 to 5 carry them over): [unified-workflow.md](unified-workflow.md)
section 15, GW17a to GW20, then GW1 and GW4. The evidence is the traced failure there (2.1).

## Forward only: nothing from before the canvas is kept (owner, 2026-12-01)

> I added a clarifying comment which also applies fo rthe backbone migration works: The old/current Squad portal was based around pre-canvas architecture so
> legacy suport is not necessary - the plan is forward looking only

This holds for the whole migration, the portal and its old canvas viewer first. No phase has to keep an old view, format or code path working beside its
replacement, and no compatibility layer or fallback reader is built for data written before the canvas: a phase deletes what it replaces. What still holds:
each phase is testable, and behaviour must not regress on the squad's tests or on T0. A switch that keeps a new capability off until it is measured is not
legacy support; it goes once the measurement decides.

## What is known (checked 2026-12-01)

- The Sub0 libraries follow `main` here (the owner, 2026-12-01: use the latest `main` of all; [DEV_SETUP.md](../DEV_SETUP.md) "Pin policy"), so a change on
  Sub0Canvas `main` reaches the next fresh build with no change here (every Sub0Squad build follows `main` from 2026-12-02). The phases below are still one change each.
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
   **Built (2026-12-01, off by default: `SUB0SQUAD_STORE=1`).** The verdict's issues are put into a Sub0Canvas `Store` whose sink is a `MemoryLog` (one store per attempt) and the
   verdict is built from the items read back; `agent.json` says `store` and `storeEvents`. `test_canvas_agent` runs the failing-then-fixed scenario with the option off
   and on and requires every request the worker saw to be identical (0 changed bytes); the suite is unchanged otherwise.
2. The store's log is written to the attempt directory beside `layers/`.
   **Built (2026-12-01, with the same option).** `store/events.ndjson` beside `layers/`: the `canvas-events-1` format (a header, then one event per line), written by a small
   Squad sink because the library's file log is in Sub0Canvas's `app/` by design (the library does no I/O). `test_canvas_agent` reads it back: the header, every line parses
   as an event, and the count equals `storeEvents` in `agent.json`; the directory exists only with the option on.
3. The daemon writes the orchestration layer (one item per workflow node); the portal and the viewer read it. The journal stays the truth for job state.
   **Written, not yet read (2026-12-01, with `SUB0SQUAD_STORE=1`).** `orchestrationItems` projects `itemStatuses` into one layer item per work item (key the item id, kind its status, detail attempts, tier, persona, dependencies); the daemon's `workflowStatus` answer first rewrites `<workflow sandbox>/store/orchestration.ndjson` (canvas-events-1, via the shared `FileEventLog` that the canvas loop now uses too). The reply itself is built from the journal as before. `test_workflow` pins the projection against `itemStatuses` and reads the file back. **The portal serves it (2026-12-02):** `GET /api/orchestration?wf=ID` returns `{"present","items"}` read back through a `Store` (`orchestrationJson`; `present:false` when the file was not written); the page still draws the graph from the status record. Left: the page and the viewer drawing from it, and the portal reading it (the viewer is the front door, canvas-front-door.md), and a daemon-level check that the file follows a running workflow.
4. Only then may a scheduler subscription replace a direct call.
5. Phase 5: the `control`, `test` and `bench` layers and the coverage test ([unified-workflow.md](unified-workflow.md) section 12.3). Check: `sub0squad run
   coverage` reports no model call, journal record or job that no canvas node reaches, on every rung of the fixture ladder; it fails first on a saved run.

Fork executor, later: write claims per section, a seeded conflict refused with the holder named (B3). Which loop parts should become library code is
open: Sub0Canvas `docs/MOCK_SQUAD.md` sections 6 and 7.

## Consolidation to make (owner, 2026-12-01)

> Todays review tasks likely need to fit wihtin the canvas backbone integration plan - so note on the folow up to ensure the consolidation is made

**Done (2026-12-01):** the order is "The consolidated order" above; the design is [unified-workflow.md](unified-workflow.md). Each piece of work and where it went:

| Work | Phase |
|---|---|
| The plan as a prose layer on the canvas instead of fixed JSON (potential major rework) | U3, after phase 3 (unified-workflow section 5) |
| One delegation and split way of working for every discipline; the plan divided by skeleton, fold and split; the architect keeps it coherent | U4, after U3 (section 3) |
| Kept work, recorded deficiencies, the model arbitrator, planning as an ongoing activity | U2 before phase 3 (records in the journal); the `deficiencies` and `proposals` layers in U5 after phase 4; planning from code U7 |
| The delegation-grain lever and micro-delegation on hello world | the record in U4, the micro ladder in U6 (sections 7, 14.2) |
| No project-specific assumptions, the reported parallelism ceiling, the daemon workflow (the owner's next priority) | U0 and U1 first, now; the ceiling in U4, proved in U8 |
| A file, folder, view, line and block as canvas abstractions; deliverables as projections; temporary canvases; one viewer (concern 19) | U3 (projection), U5 (scopes, viewer) |
| Integration and QA oversight on the graph (concern 20, later) | U5 |
| Every activity canvas-visible; control, test and bench layers (concern 21) | phase 5 above, with U5 |

## The viewer and the portal (owner, 2026-12-01)

**Part of this milestone (owner, 2026-12-01): the Canvas viewer is the backbone of the portal view.** [canvas-front-door.md](canvas-front-door.md) makes Sub0Canvas's viewer the front door, with Squad as its extension and
provider. It asks this plan for two changes of order (its section 11, 3): the per-attempt log part of the store phase, early, for following a worker; and the
daemon's `orchestration` layer (the third step of the orchestration phase) before the rest of the store phase, so the work graph has its data. Its activity
record is the first slice of the control layer, and its section 9 says what else it supersedes.

## One file, several writers: a backbone need, smoke tests first (owner, 2026-12-01)

> Lets park the single-file aspect (planner can reject this in theory) as its a need for the Canvas backbone support - it should be viable already but we need
> to run some more basic smoke prooving ground tests for this first. Consider and include into the backbone work

**Parked:** any step that assembles one file for a deliverable, GW14's projection spike included. A request for one file (the browser OS prompt,
[../requests/browser-os.txt](../requests/browser-os.txt), asks for "a single script") gets no special building. It belongs to the backbone: several workers on
one file is what the canvas is for (U3's deliverable as a projection, U4's parts that own blocks; [unified-workflow.md](unified-workflow.md) section 4).

**What is known (read in source, 2026-12-01; none of it run for this):**

| | Today |
|---|---|
| one worker, one file | the normal case |
| several writers, one file, inside one item | the fork executor's sections write one file under one lock, for script and native sources. An HTML page with script and style inside it: **untested** |
| two items, one file | **refused** by the plan check ("editable sets must be disjoint", `src/plan.cpp`) |
| the library on HTML | no HTML-specific block support in Sub0Canvas's `lib/`. Whether its general rules split an embedded script usefully: **untested** |
| the planner declining a requirement | **no channel**: `src/planner.cpp` reads no CONCERN and raises no request, so it can only plan or fail. "The planner can reject this" holds in theory only |
| the web harness's wording | still tells a planner that for a single-file request "one item writes all of index.html" |

So "viable already" is the expectation to prove, not yet a result.

**The proving ground, smallest first** (GW21; scripted workers through the real daemon first, as the fixture ladder does, then the local model on the rungs that
pass). A rung that fails is a finding: its mend goes to the phase or library that owns it, and the rungs above wait.

| Rung | What it shows | Passes when |
|---|---|---|
| S0 | one item writes a small single page | the page opens in a browser and its gate passes |
| S1 | forked sections of **one** item write the script inside one HTML page | every section lands, none lost; a reply that breaks the page is refused naming its section |
| S2 | two writers touch the same lines of one file through canvas transactions | the second is rebased, or refused naming the holder (fault F4); no text is lost |
| S3 | **two items** contribute to one file, each owning its own blocks | each is checked on its own part and the whole on the composed file; today this stops at the plan check |
| S4 | a fault in the composed file | the failure maps back to the block, and so to the worker, that wrote the line |

Only after these pass is assembly considered again, then L5 of the fixture ladder (the browser OS).

**Evidence before the scripted rungs (local2, 2026-12-01; real model, not a rung).** Forked sections wrote a whole HTML page: 37 sections landed, none refused, no conflicts and no lost edits, and the item passed its gate. The page did not parse (the outline's forward declarations and a C++ include line were kept) and was blank when repaired, so S1 stays to be run, now with two known faults to expect (GW23). Its outline step had been cut off at a fixed 1,500 tokens in four of its attempts; the sixth attempt's second try passed. The outline-then-delegate workflow for a page is parked as GW24.

**Smoke rung results (scripted, 2026-12-01).** GW21: scripted workers (a fake engine, no model) through the real daemon, the real CLI and the `web-static` harness; one `index.html` with its style and script inline. Run by `tests/test_single_file.cpp` (tier e2e, full; data in `tests/data/ladder/`, about 11 s). A finding is pinned in the test, so the suite stays green and the finding cannot drift; the rungs above S1's finding ran on a stand-in (below) and count when S1 is mended.

| Rung | Result | What was checked | Owner of the mend |
|---|---|---|---|
| S0 | passes | `project submit` equivalent (`do`, then `project plan --file`, canvas executor): one developer item writes the page, its tester item reads it as text; workflow succeeded, `project/index.html` is the page, `pageScriptSyntax` is empty, the gate passed, no stub tier | none |
| S1, as specified (daemon, `--executor fork`, `@@ function name(args)` lines, with and without bare declarations) | **passes after the mend** | it first FAILED at the skeleton: the library expanded an outline of `.html` as C++ (a prototype `function render();` per function, a `std::logic_error` body, a `#include <stdexcept>` line above the doctype), so the primer was refused twice (`no usable skeleton: syntax error in index.html`). Mended in Sub0Canvas `expandSkeleton` (46fc8a9: an HTML page's inline script is script). Now the page is built through the daemon with the clean outline and with bare forward declarations: `passed`, `lostEdits` 0, `refused` 0, the page parses, its style and body markup are the reference's | none (Squad pins Sub0Canvas at 46fc8a9) |
| S1, bare forward declarations | passes (unit) | `withoutForwardDeclarations` drops them for `index.html`: the outline with them becomes the outline without them. Through the daemon it cannot be told apart from the clean case, because the library's own prototypes fail first | none (follows the S1 mend) |
| S1, the section phase on the page (stand-in) | passes | a resumed fork attempt whose canvas holds the skeleton the library gives `.js` text (what a mended library would give the page): three sections, one `=== EDIT: index.html SYMBOL name ===` each, all committed, `lostEdits` 0, `refused` 0, `conflicts` 0, canvas log names each section as the author, the composed page parses and its style and body markup are byte for byte the reference's. The cosmetic brace layout (`applySectionSignature` took only `.js` and `.mjs` as scripts) is mended: a page is script | Sub0Squad, `src/fork.cpp` `applySectionSignature` (use the `isScriptPath` of `src/contract.cpp`, which already knows `.html`) |
| S1, a reply that breaks the script | passes | a section whose function does not parse is refused by the commit gate inside its own session: the retry names `SYMBOL increment`, quotes `syntax error in index.html, script 1, line N` and shows its own function with the page's line numbers; `fork.json` counts the refusal on that section; the second reply lands, the page is the reference | none |
| S2, library | passes | `Canvas::apply` on the page: a writer one revision behind on other lines is rebased (its line shifts down by the insertion above it) and both texts are in the page; a writer on the same lines is refused with `were changed by writer-a in revision 2 (lines ...)`, the page is unchanged, and the same edit made against the current revision lands. Existing coverage is on source files (`tests/test_canvas_agent.cpp`); this adds the page | none |
| S2, fork level | passes | a section that edits a neighbour's function is refused: `increment is held by the worker writing increment`; its own second reply lands; nothing lost (same run as the previous S1 row) | none |
| S3 | refused at the plan check, as expected | two developer items that both edit `index.html`: `Plan::fromJson` and the daemon's `project plan` both say `items 'dev-head' and 'dev-script' both edit 'index.html' (editable sets must be disjoint)`; the workflow stays `awaiting-plan` and nothing is built. The same plan with one developer is sound. This is the first rung above today's capability | Sub0Squad plan check with the Canvas backbone's block ownership (U4): not built here |
| S4, a syntax fault in the composed page | **finding** (partly maps) | the web gate names the page's line, and the library maps that line to its block (`foldRegions` and `foldRegionsFor("index.html")` find `render`, `increment`, `reset`), and a block is one worker's section, so the line maps to its worker. But the fork reads a compiler's `file:line:` form (`compileFindings`) and the page's message has none, so a fault found after the sections are composed reaches no section. A fork finds such a fault at commit, in the writing section's own session (S1), so today it never reaches the composed page | Sub0Squad, `src/fork.cpp` (a reader for the page's `script N, line L` form) with `pageScriptSyntax` (it could say `index.html:L`) |
| S4, a section that parses but throws when run | **finding** | with the tester's tests reading the page as text, the page passes its gate and holds `throw new Error('the counter exploded')` before any person opens it: the web gate never runs the script | Sub0Squad web harness (gate) and the tester's guidance: a test that runs the inline script on the fake DOM (`tests/data/ladder/page-run.test.mjs`) finds it |
| S4, the same fault where a test runs the script | passes | the failing tests carry the message; the fork routes by message (`routedByMessage`) to the section whose text produces it, and tells that section so; one assembly round; the page is then right. `reset` is asked as well, only because the failing test's title says "reset" (the by-name rule of round 0), not because of the fault | none |

**Next for several writers (2026-12-02):** [many-writers-after-backbone.md](many-writers-after-backbone.md). Rung S3 and design-first's M1 wait for steps
K0 to K4: region folds in a full-file view (Sub0Canvas), one run store, the run document held by the daemon, acceptance as a revision of it, and faults routed
to regions. Each step has its test and switch there.

**Push-back from the planner** (GW22) is separate from the file question and part of "every flow is two-way": a planner that cannot meet a requirement says which,
why and what it proposes; the owner answers; nothing is dropped without a record.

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
rules: [STATUS.md](../STATUS.md) section 6 and Sub0Canvas `AGENTS.md` ("Rules"). In particular: commit as you go, push and merge done work, tag as needed,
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
