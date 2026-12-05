# Many writers on one file: what waits for the backbone, what goes ahead, and the order

Status: plan (written 2026-12-02, for the owner's review). Decides the order of the rest of [design-first.md](design-first.md) section 8 against the
backbone adoption ([canvas-backbone-adoption.md](canvas-backbone-adoption.md)). Nothing here is built.

## 1. The owner's words (2026-12-02)

> This work may need to wait to later sub0canvas backbone adoption as to be able to break away from the file based squad harness, consider and plan

"This work" is many agents writing one file: the canvas-target switch (the rest of L2), M1, and what follows from them. Standing points from the same day: every
view shows one coherent file (so a plan item names a `region` beside its real `files`); a job sees the whole file with out-of-scope regions folded and may unfold
common code; volatile regions come later; T0 proving cases for the new parts are follow-ups in [BACKLOG.md](../BACKLOG.md). Earlier: the canvas store first,
kept lean; agents never touch files.

## 2. Recommendation

**Do not build M1 on the file harness.** Four backbone steps (K1 to K4 below) make the run's document a canvas held by one process, and M1 lands on them.
Work that does not decide where the document lives goes ahead now: it is written once and carried over. The reason is in section 3: between processes
the harness exchanges whole directories, so two items that write one file overwrite each other, and every way round that on files is work the backbone
replaces.

## 3. Where the harness assumes real files (read in code at `28b4a0e` plus the uncommitted region field)

| Place | What it does | Where |
|---|---|---|
| Hand-over between processes | an attempt's `out/` directory is copied whole into `items/<id>/accepted/`, replacing what was there | `src/harness_common.cpp:562-564` |
| Gate and precheck workspaces | the scaffold, then every dependency's `accepted/` copied with `overwrite_existing`, then the attempt's `out/` | `src/harness_common.cpp:226-232`, `:360-361`, `:475-476` |
| Integration | every item's `accepted/` copied into `project/` in plan order: the last item to list a file wins it | `src/harness_web.cpp:281-286`; also `src/harness_cpp.cpp:200-202`, `src/harness_py.cpp:78-80` |
| Allowlist | a file in `out/` outside `item.files` fails the gate; every listed file must exist and be non-empty | `src/harness_common.cpp:461-468` |
| Plan ownership | files disjoint across items, unless `SUB0SQUAD_CANVAS_TARGET=1` and both name regions that do not nest | `src/plan.cpp:204-241` (uncommitted) |
| The web plan check | asks one item to write all of `index.html` for a single-file request | `src/harness_web.cpp:218-223` |
| Fork | its canvas is built from the item's own `out/` files inside one job; sections owned under one in-process mutex | `src/fork.cpp:427-428`, `:519` |
| Canvas loop | one in-memory `Canvas` and, with `SUB0SQUAD_STORE=1`, one `Store` per attempt, its log under the attempt | `src/canvas_agent.cpp:424-432` |

So agents already edit through canvas transactions inside a job; the file boundary is between jobs. **Consequence, verified by reading only:** two region items
that list `index.html` would each be gated on their own copy, and integration would keep only the last one's page. And the switch is read from the environment
in `Plan::validate` (`src/plan.cpp:208-209`), which every job runs again when it loads `plan.json` (`:185`), while the job environment does not carry
`SUB0SQUAD_CANVAS_TARGET` (`src/shim.cpp:107`): such a workflow would fail every gate with "cannot load plan". It fails safe today; it must not be "fixed" by
adding the variable to the shim.

## 4. What of the backbone is built

| Piece | State | Where |
|---|---|---|
| `SUB0SQUAD_STORE=1`: per-attempt `Store`, `store/events.ndjson` (canvas-events-1) | built, off by default, reaches jobs | `src/canvas_agent.cpp:427-428`, `src/shim.cpp:107`, `include/sub0squad/event_log.hpp` |
| The `orchestration` layer | built; a snapshot rewritten when status is asked, not append-only (traceability-f1 review) | `src/daemon.cpp:134-136` |
| Region claims, `applyWithinClaims` (Sub0Canvas) | built | `lib/include/sub0canvas/claims.hpp:39-41`, `:119-122` |
| Nested marker regions (Sub0Canvas) | built | `lib/include/sub0canvas/blocks.hpp:81` |
| A workspace of sessions over one canvas and store (Sub0Canvas) | built, pure, in one process; no `serve` process or transport (Sub0Canvas backlog items 6 and 7) | `lib/include/sub0canvas/session.hpp:278-281`, `query.hpp:12-13` |
| Canvas text history as store events | **not built**: the store's event kinds are `item.*`, `claim.*`, `note`, `block.carry`, `scope.removed` | `lib/src/*.cpp` |
| Region fold in a full-file view | **not built**: views fold function bodies and still take `bool python` | `lib/include/sub0canvas/outline.hpp:35`, `:39` |
| `shared_page` | built as library calls; page, `claims.ndjson` and a lock in a directory; each commit builds a fresh one-revision `Canvas` (`baseRevision = 1`), so no history, rebase or log is kept between commits; `ownerOfFunction` finds `function name(` only (script) | `src/shared_page.cpp:33-59`, `:107`, `:160-176` |
| Run-level store, document owner, acceptance by revision | **not built** | |

## 5. The backbone steps that must land first, in order

Each: test written first and seen failing; scripted agents only; off by default; quick tier green.

**K0, region folds in the full-file view (Sub0Canvas).** A view by path that shows the whole file, folds each marker region outside the open set to one line
naming it (and its `Provides`, when the region's first comment gives it), and opens a named region or function on request. Pure library, additive.
Test: `test_outline`, case `region-fold-full-file`: a page with `app.core` (two functions) and `app.games.racer` (one); open `app.games.racer`: its body shows,
`app.core` is one line; open `app.core.startLoop` as well: that function shows, the rest of `app.core` stays folded; line numbers in the view match the page.
Switch: none needed (a new function; callers opt in).

**K1, one run store.** Every writer of run-level records (orchestration, and next the `scope` and `prompt` layers) appends to its own canvas-events-1 file
under `<workflow>/store/`, with its own writer id; `openRunStore(dir)` merges them into one `Store`. This is the append-only correction of traceability-f1, and
its layout follows that brief's. Test: `test_workflow`, case `run-store-merges-writers`: the daemon's orchestration file and a scripted scoper's file merge
into one store; replaying twice gives the same items; a second writer putting an existing key of another's layer is refused naming the layer. Switch:
`SUB0SQUAD_STORE=1`.

**K2, the run document held by the daemon.** Under the switch, when a plan is accepted the daemon creates the workflow's document from the skeleton
(`scriptSkeleton`), holds one `Canvas` and its claim store for it, and answers four control-socket commands from jobs: `doc.view` (K0's view: whole file,
others folded, unfold by name), `doc.claim`, `doc.commit` (a transaction at the revision the job was shown, through `applyWithinClaims`; a commit renews the
claim) and `doc.release`. Revisions are written as the canvas loop's revision files are, and claims to the run store; a restarted daemon rebuilds both.
`shared_page`'s calls become these; its lock directory goes. Test: `test_workflow`, scenario `run-document-two-clients`: two scripted job processes through the
real daemon claim `app.core` and `app.games.racer`, commit at stale revisions, both land rebased; a commit into the other's region is refused naming holder and
expiry; after a daemon restart the document text and live claims equal those before. Switch: the process lever `design.sharedCanvas`, written into
`plan.json` (`"document": "shared"`), so every job reads the same answer; `SUB0SQUAD_CANVAS_TARGET` is removed.

**K3, acceptance is a revision of the document.** For a region item: the attempt is its commits; the gate checks the document with every region at its last
accepted text and this region at the attempt's revision (stubs from the skeleton where nothing is accepted); passing records `{revision, region}` in
`accepted.json` and copies nothing; failing writes a new revision restoring the region's accepted text, others' commits kept; the allowlist is the claim; integration
writes `project/index.html` from the document at the tip, then `standalone.html` as today. File items are unchanged. Test: `test_workflow`, scenario
`accepted-is-a-revision`: two region items accepted at r3 and r5; redoing the first leaves the second's accepted text; a failed attempt's region returns to its
accepted text in a new revision; `project/index.html` equals the document at the tip; with the switch off the action stream equals today's fixtures.

**K4, faults reach the region that wrote them.** The page's `script N, line L` diagnostic is read as a document line (the S4 finding), mapped to the innermost
region and its holder (`ownerOfFunction` moves into the owner); a no-lost-commit check runs over the document's transaction log after integration
(Sub0Canvas, beside `applyWithinClaims`: every committed line is in the tip or was replaced by a later commit that touched it). Test: `test_workflow`, scenario
`page-fault-to-region`: a syntax fault at a page line and a thrown error in a test each reach the item holding that region; a seeded whole-region overwrite
that drops another writer's committed line is reported naming that commit. Switch: `design.sharedCanvas`.

**Then M1** as design-first section 8 item 4 specifies, with the rest of L2: the planner writes region items, the web plan check stops asking one item for all of
`index.html`, the fork runs sections inside a region on the canvas K2 hands it (not one built from `out/`), and `test_workflow` scenario
`three-leaves-one-page` passes. Then the T0 cases "two workers, one file" and "a failure reaches its region".

What is **not** needed before M1: CG5 projections (the document is the deliverable, so its line map is the identity), the scheduler subscription (phase 4
step 4), phase 5, Sub0Fabric's transports, and canvas text as store events (owner choice 2).

## 6. What goes ahead on the file harness and is kept

| Slice | Why nothing is thrown away |
|---|---|
| **R1, one writer in its region** (the canvas loop on its per-attempt canvas, K0's view, a region claim in the attempt store, an edit outside refused and turned into a note) and the T0 cases "edits its own region, reads common code" and "a write outside is refused and recovered" | the canvas loop is what K2's jobs run; only where its canvas comes from changes |
| **S1** scoping, then **P1** prompt lineage (on K1's run store) | they write store layers in the backbone's format; under K2 the same events go to the daemon |
| **A1** remainder (names offered in two subtrees; the core's interfaces on a feature card) | designer and card text |
| **D3** card review, **D4** H2 to H6, **D5** push-back on tests | tests stay separate files per item; requests are journal records |
| **D6** rounds after green | only if it re-gates through gate jobs and never reads `accepted/` itself, so K3 changes nothing for it |
| **Rating kit** | a script over run folders |

## 7. The pieces already built

| Piece | Decision |
|---|---|
| `shared_page` | **Keep the calls and their test; move the implementation into K2's daemon owner; drop the lock directory and the one-revision `Canvas`.** Not into Sub0Canvas: the library does no I/O and already has its parts (`nestInMarkerRegions`, `applyWithinClaims`). |
| `region` field on plan items | **Keep.** The share permission moves from the environment to `plan.json` (K2). |
| `scriptSkeleton` | **Keep in Sub0Squad** (it reads the squad's design tree); it becomes the document's first revision in K2. |
| Test-name ratchet | **Keep as is** (`suite.txt` per item); it moves into the `test` layer with backbone phase 5. |
| `ownerOfFunction` | **Keep**, inside the owner (K4); it needs a reader for languages other than script. |

## 8. The order

1. K0 (Sub0Canvas), 2. R1 with its two T0 cases, 3. K1, 4. K2, 5. K3, 6. K4, 7. L2 rest and M1, then its two T0 cases, 8. S1, 9. P1, 10. D3, 11. D4 rest,
12. D5, 13. D6. A1's remainder and the rating kit at any time. S1 and D4 touch none of K2 to K4's files and may run beside them in a second session.

## 9. Choices that are the owner's (default in bold)

1. Where the switch lives: **a process lever written into `plan.json`**, or an environment variable passed to jobs.
2. The document's history: **revision files and claims in the run store (lean)**, or canvas text transactions as Sub0Canvas store events (one log for
   everything; worth it when the viewer must follow a document live).
3. The channel between jobs and the document: **the daemon's control socket now**, moved to Sub0Fabric's transport when W4 lands; or wait for W4.
4. Sub0Canvas's `Workspace` sessions in K2: **later** (K2 needs claims and commits only); or now.
5. Where K0 to K4 sit against [traceability-f1.md](traceability-f1.md) (next before F1): **K0 beside it, K1 as part of its storage layout, K2 to K4 after
   its T1 to T5**; or K first.
6. The canvas-target and many-writer slices before S1 and the rest (section 8): **yes**, as design-first section 8 argued (the largest risk first); or
   S1, P1 and D3 first, for the fidelity gaps the browser OS run showed.

## 10. Verified and not

Verified by reading the code at the lines cited (Sub0Squad `28b4a0e` with the uncommitted `plan.hpp`/`plan.cpp`; the Sub0Canvas checkout beside it). Not
verified: no build or test was run for this plan; the test results quoted in design-first (`test_design`, `test_plan`) are as that brief records them; that a
shared-region workflow fails at every gate is read from code, not run; whether the region item's tester can grade a region alone (its tests read the page as
text today) is open and belongs to K3's test.
