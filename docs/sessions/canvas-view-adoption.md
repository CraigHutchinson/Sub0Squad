# Programme: the canvas as the backbone of what Squad's agents see and write (Sub0Canvas and Sub0Squad together)

Status: built (2026-12-22 to 2026-12-24, owner goal: complete, merged to main in both repositories). Every step has landed, with the parts first judged not
worth doing built on 2026-12-24. What is unproven is under each step and in [what is left](#what-is-left). Nothing
here has been run on a model. Backlog: [../core/backlog.md](../core/backlog.md). Both repositories are ours: one set of work, planned together, each change made where it belongs. Companions: [on-demand-context.md](on-demand-context.md) (what an
agent may ask for) and [verification-shape.md](verification-shape.md) (who checks what).

## Why
Squad was written before Sub0Canvas had layers, multi-file folding and sessions. Each stage builds its own prompt, with its own cuts in characters. The
project is copied together from folders in three different ways, and nothing records what an agent was not shown. The canvas now offers one view over any of
the project, unfolded around an area of interest within a budget, and sessions that fork and land. Squad should use them and not rebuild them.

## Target (owner)
- **Every view is a view into the project.** Only the scope differs. One file or many is not a distinction.
- **Every stage sees through an agent, work-item or job view**, under a token budget band. It starts from the focus. Expansions persist into later work on
  the same thing.
- **The budget is a band.** Everything outside the areas of interest starts as one line. The view grows to at least a minimum useful size and never past a
  maximum. Small work gets what it needs at once. Large work starts focused and unfolds the rest.
- **Blocks carry delegation.** Virtual blocks, file-backed or inside one file, are handed to parallel agents. One agent writes a skeleton; others each take a
  view into one of its function folds.
- **Harness file work goes through canvas blocks.** The canvas holds the project. Gate workspaces and the product are written out from it.
- **Generic.** No project type is built in. Plans, designs, findings, decisions, gate results and traces are layers like code.

## The model, in three parts
1. **The run canvas.** One canvas per run holds accepted work. Its edits are logged in the run store. It replaces the `accepted/` folders and the copies
   made from them.
2. **The attempt.** An attempt is a fork of the run canvas at a pin. Its own edits are logged, so a crash resumes from its last commit. Acceptance lands the
   attempt's net change with the pin as its base. An overlap with another item's landed work is refused, naming the item.
3. **The view.** A view belongs to a role, an agent and a work item. It reads one composite source: the run canvas at the pin, the attempt's edits over it,
   and mounts for non-code layers (`@plan/`, `@cards/`, `@findings/`, `@decisions/`, `@gate/`). Role policy filters it. It folds under the band, is recorded
   with every call, and keeps its expansions as anchors that move with the code. In the prompt it is one section kind of the composer.

## What already exists (checked in code, 2026-12-22)
- **Sub0Canvas:** a project, folder or file as the root of one fold (`foldProject`); a shared budget with an audit (`workspaceBudget`, `FoldBudgetAudit`);
  `DocumentSource` and `MemorySource`; persisted, replayable views with pins and anchors that report `moved` or `orphaned` (`ViewRecord`, `LogViewStore`);
  sessions with fork, stage and land; claims enforced by `applyWithinClaims`; a view catalog and span algebra; skeleton expansion; `declarationsOf` and
  `usesOf`; inline overlays; an MCP server. A band floor is being built (`FoldSpec::floor`).
- **Not built:** distance from focus in the band; a cost function from the consumer; header and listing rows in the cost; a library source over a live
  canvas (test-only), a composite source, a source over staged edits; fold state on a session view; a native bookmark; volatile regions (F6); scratch
  blocks (F7); create-if-absent materialisation; a canvas undo; a locked-root MCP mode.
- **Squad:** the older single-file presets only. No run canvas: the project is copied from `accepted/` folders (`projectFiles`, `buildWorkspace` and the
  product each do it differently). Unpinned project reads. Three ways to delegate inside one file (the fork executor, `RunDocument`, and the
  library's sessions, unused). Exact token counts from the engine (`/tokenize`). The prompt composer is a design, not code. `cachedTokens` is logged per call.

## Where Squad built what an agent saw (2026-12-22, before this programme)
| builder | folding | fixed cuts and counts |
|---|---|---|
| canvas executor | older presets (`draftView`), `compactFolds` regex | clamp 800 to 9000 per file, read carry 4000, gate clips 1100 and 1200, two reads per attempt, project reads whole up to 6000 |
| fork executor | `sectionViewFor` | trial copy per commit |
| validator | `draftView`; own line READ | 400 |
| planner: authors, reviewer, decisions | none | 12000 (`planner.cpp:279`, `:660`), 3000 (`:692`) |
| node reviewer | none | gate and contract 2500; files whole up to about half the window |
| architect, designer, briefings, overseer | none | 300 to 2500; the designer sends the whole brief |
| hosted command-line workers | none: whole files pasted | gate 3000 |

## Rules for every step
- **Nothing is cut part-way** (owner). Large documents are accepted whole and fitted to each reader, in this order, stopping once the target is met:
  1. tidy what is shown without loss (trailing space, blank runs);
  2. fold the sections the reader is not focused on;
  3. have a model condense the document, once per revision, and keep the result; it is used only if it keeps every name, value and rule of the original (checked
     by the harness), else the original stands;
  4. leave out whole units, saying which.
  A hard ceiling is a runaway guard, never something normal work meets.
- **One home for fitting.** A view is a section of the composer, never a second fitting pass.
- **Delete in the same change.** The old path, its constants and its switches leave in the change that moves their last caller.
- **Compare in tests, not at run time.** Old against new over the recorded fixtures, inside a test. A view census (views not scrubbed) for the migrated
  stage, reviewed and re-recorded once. The authored-text census stays byte-identical unless a prompt changes on purpose.
- **Replays first.** Baselines and most proofs come from recorded-reply replays (free, repeatable). Real paired runs (35B, batched) decide only what needs a
  model: whether the band cuts reads and turns, and whether review views cut unseen-content findings.
- **Name both revisions** with every measurement.

## Measures (the scoreboard every step reports)
From `context_report.py` over logs and from each call's `compose.json`. **R** = from replays; **M** = needs a real model.
| figure | wanted |
|---|---|
| tokens sent per call, median and largest, per role (R) | not higher, unless turns fall |
| cached share of the prompt, and prompt time per accepted item (R for share, M for time) | share not lower; time lower |
| cut marks in what is sent (R) | zero in every migrated role |
| reads issued; redundant reads, asking for what was shown (M) | redundant reads near zero |
| accepted small items that needed no read (M) | higher (the band's claim) |
| blind failures: a gate fault on lines never shown (R from recorded gates) | lower |
| review findings about unseen content (R, tagged) | lower |
| turns and passes per accepted item (M) | not higher |
| paths accepted by two items without a refusal (R) | zero |

## Steps
| # | step | needs |
|---|---|---|
| 0 | the report of what each role is sent (done), and its extension | — |
| 1 | the band, priced in the model's tokens | — |
| 2 | the composer core, and the canvas executor on a project view | 1 |
| 3 | views with identity that keep expansions; one READ surface | 2 |
| 4 | the run canvas; attempts fork and land | 3 |
| 5 | delegation in one mechanism | 3, 4 |
| 6 | non-code layers as mounts, for authors and plan review | 3 |
| 7 | reviewers and testers: change views and independence | 3, 6 |
| 8 | harness mends as canvas transactions | 4 |
| 9 | hosted workers over MCP | 3, 4, 7 |
| 10 | the sweep: nothing old left in either repository | 2 to 9 |

Steps 6 and 7 can run beside 4 and 5 once 3 has landed.

### 0. What each role is sent
- **Squad:** `validation/context_report.py`. It reports, per role, calls, sizes, tokens counted, cached share, prompt time, cuts and cut marks; per section,
  what was sent of what there was; reads asked and reads of lines already shown; blind failures; paths accepted by two items; both revisions.
- **Removes:** nothing.
- **Proof:** its selftest (`test_context_report`), and runs over the recorded proving runs.
- **Done** (2026-12-23). From the recorded runs, at squad `f78d80c5` and canvas `36c021b`: `e2e/calc-12` 47 blind failures and `e2e/calc-10` 27, almost all
  faults on the lines of test files the developer was never shown; no path accepted twice; the node reviewer's every call carries a cut mark.

### 1. The band, priced in the model's tokens
- **Canvas:** finish the floor as FOLDING.md 4.5 designs it: lower to floors, then raise while the next step fits. Take a ranked list of targets from the
  consumer (distance from focus). Count header and listing rows in the cost, and bound the output, so the maximum is hard. Take a pure cost function. Report
  "minimum over maximum by n". Price a raise as a delta, not a full render.
- **Squad:** a characters-per-token ratio per engine and content kind, measured with `/tokenize` and kept in the engine profile, passed as the cost
  function. One exact count of the final view, with a measured margin.
- **Removes:** nothing yet. The `*3`, `*3.2` and `/3.5` estimates go as each stage moves.
- **Proof:** `test_outline`: the same inputs give the same bytes. A small project comes back whole. A large one comes back at its minimum with the focus open
  and its nearest neighbours before far files. Header rows never push a view past its maximum. An infeasible band says by how much.
- **Done** (2026-12-23). Canvas has the floor, the caller's ranking (`nearest`), a hard maximum and a consumer's cost function. Squad prices views in the
  model's tokens (`view.hpp`, `tokenScale`): the engine profile's `cpt=` when it states one, else measured once per attempt with `/tokenize`, else 3.5.
- **Since** (2026-12-24): the session executor and validator price their views the same way; the planner and architect size documents with the one
  `windowRoom` (three characters a token, deliberately low), and the fallback ratio has one name (`kCharsPerToken`).
- **Since** (2026-12-24): a ratio measured with `/tokenize` is written to the workflow's record of the engine's profile
  (`engine-cpt/<engine>--<model>`), and every later job reads it (`cpt=` still wins). It is not rewritten into the engine string the workflow was submitted
  with. **Not built:** a raise priced as a delta and "minimum over maximum by n" are Canvas items that no measure asks for (a view says by how much it is
  over).

### 2. The composer core, and the canvas executor on a project view
- **Canvas:** promote `CanvasSource` from the tests into the library. Add a composite source: mounts with their own ids (FOLDING.md 11.10), lifted from
  `app/workspace_browse`. Add a source over staged edits (one adapter over `ScratchLayer`).
- **Squad:** the composer core (prompt-composer.md 2 and 3: sections, fit, manifest), its counter backed by `/tokenize` with the calibrated ratio as fallback,
  and `compose.json` beside `prompt.txt`. The canvas executor declares sections. Its view is `foldProject` over the composite source: the item's dependency
  closure as accepted, at a pin taken when the attempt starts (from `projectFiles` until step 4), under the attempt's canvas. The band uses relevance order
  (own files, contract callees, callers, then by tree distance) and the policy "contracts before bodies". Issues are inline only where the gate text was
  clipped. Sections are ordered by stability, so the system message no longer changes per turn.
- **Removes:** `draftView` (`agent_card.cpp:50`); `compactFolds` (`canvas_agent.cpp:126`); the clamp and `readCarried` re-render (`:571`, `:590-610`); the
  3.2, 1500 and 800 constants (`:549-550`); the per-turn system rewrite (`:539-547`); unpinned `answerProjectRead` (`:916`) and its 6000.
- **Proof:** `test_canvas_agent` passes. The view census is reviewed once. The scoreboard on replays: tokens not higher, cut marks zero, cached share not
  lower. "canvas-readfocus" holds.
- **Done** (2026-12-23). `composer.hpp` (domain): sections with a priority, a floor and their own smaller form; the fit; the record in `compose.ndjson`
  (whole and sent per section, the budget, how far over). The canvas executor declares its sections, and its view is `view.hpp`: the project as accepted
  when the attempt began, the attempt's canvas over it, `@plan/` beside it, folded as one `foldProject` view. The item's files are whole when they fit,
  else their shape with what was read and what the failure names open; neighbours unfold while the view is under its floor. `compactFolds` and the
  `SUB0SQUAD_FOLDS` modes, the clamp, the reserves, the gate clips and the per-turn system rewrite are gone: the system message is the same on every turn.
  Included files are given whole when they fit half the window, else folded with their lines numbered (the 7,000 character clip and the 1,500 character
  dispute clip are gone).
- **Since** (2026-12-24): `draftView` is gone. A file shown on its own (a card's provided file, a project read, a session draft) is `fileView`, the same
  fold. The session executor's repair turn is composed (`compose.ndjson`) and shows its files by `renderView`, without the project section. The validator's
  audit and repair turns are composed (`validator/compose.ndjson`): the product's sources whole while they fit a third of the turn, else one view of them
  (`productSources`), in place of the 90,000, 24,000 and 1,600 character cuts.
- **Since** (2026-12-24): the planner's review request is composed (`planner/compose.ndjson`): the same bytes while it fits, else the existing source
  gives way to one view (changed modules opened, siblings folded). One memory source holds the pin, so Canvas's `CompositeSource` mounts and
  `EditedSource` over a canvas are not needed: the run record is read into it.
- **Left:** a project section for the session executor (its card already carries the provided files and contracts; the canvas executor is the place for the
  project view).
- **Proof:** `test_view`, `test_canvas_agent`, the census (reviewed: the read rule's words, the plan-turn line moved from the system message to the turn).
  **Unproven on a model:** that the band does not cost more tokens or turns than the old per-file cuts, that a project section helps rather than distracts,
  and that a validator's view of a large product repairs as well as the old cuts did. A product larger than a third of the window now sends the validator
  more source than the old fixed budgets on a large window (a third of 131,000 tokens is about 39,000, against about 26,000).

### 3. Views with identity that keep expansions; one READ surface
- **Canvas:** fold state on a session view: requests kept as held anchors (block id plus `SourceAnchor`) in a `view.fold@1` event or a `ViewRecord` field,
  re-anchored on `advance`. A native bookmark (port `canvas-bookmark-1` from `tools/saved-views.mjs`).
- **Squad:** views keyed by role, agent and work item in the run store (`LogViewStore`). A later pass opens with the earlier pass's expansions. One READ
  dispatcher and grammar (`READ`/`MORE`, `path#target`, mount-qualified) for every executor, recording each read on the view. A `since` brief at the start of
  each turn when other items have landed. A blind failure widens the next pass's view to include its lines. A per-project view policy file (FOLDING 4.3
  rules) that a person can edit. The read allowance becomes progress-based: the band's maximum, plus a stop on redundant or repeated reads.
- **Removes:** `readKept` bookkeeping; the four READ loops (canvas, planner, validator, project read) become one; `freeReads = 2` (`canvas_agent.cpp:286`).
- **Proof:** a second pass opens with the first pass's expansions. An expansion whose function was deleted is reported orphaned and dropped. Replaying from
  the log gives the same view bytes. A redundant read is answered without a turn and counted.
- **Done** (2026-12-23): reads are kept per role and item (`views/<role>--<item>.views`, by definition name, so they follow the code); a later pass opens
  with them; one whose code is gone is dropped and recorded. One answer to every READ (`resolveRead`) for the canvas and session executors. The read
  allowance is progress-based: free while it shows lines not yet shown, free once when it only repeats, then a turn (ceiling 16).
- **Since** (2026-12-24): the canvas and session executors share one allowance (`ReadAllowance`): free while a read shows something new, free once when it
  only repeats, then a turn, ceiling 16. The validator answers by `resolveRead` too; a reply of reads that asks for something new costs no attempt (the
  same ceiling), in place of two read rounds and a 32,000 character store.
- **Since** (2026-12-24): kept reads are the folds of the role's view, written as `view.put@1` in the run store (`views-<role>--<item>`). A worker is told
  at the next turn when another item's work has landed on its own files (which lines), and only then. Building it showed the canvas executor never pinned
  what others had accepted when its attempt began, so its acceptance landed over nothing: it does now.
- **Left:** no per-project view policy file (no run has wanted a different policy; the role policy is data in `view.hpp`). A blind failure's lines open
  through the gate's `path:line`. The planner's READ loop answers from the plan document and kit catalogue, not the project, and keeps its own count.
- **Proof:** `test_view` (kept, dropped, role not shared), `test_canvas_agent` ("canvas-readfocus", "canvas-reads", "canvas-readloop"), `test_agent`
  ("agent-read", "agent-reread", "agent-readloop"), `test_reviewer` ("validator-turns": a read answered without spending the only attempt).
  **Unproven on a model:** that progress-based reads do not let a model read until its turns run out more often than two free reads did.

### 4. The run canvas; attempts fork and land
- **Canvas:** fork and land over a multi-file canvas, with the mock-squad leftovers proven (fork; atomic land over two base revisions; advance with a moved
  block). Create-if-absent materialisation of a canvas to a folder (write-tooling brief). A canvas undo, or the staged-overlay check, in place of copying.
- **Squad:** one run canvas of accepted work, logged in the run store, seeded from the starting files or the base product. An attempt forks it at a pin and
  logs its own edits. Acceptance lands the attempt's net change with the pin as base: rebased where lines do not meet, refused naming the other item where
  they do, and the refusal becomes a send-back or an integrator task. Gate workspaces (dependency closure) and the product are materialised from it. A crash
  resumes an attempt from its log. Rename Squad's `Workspace` to `GateWorkspace`.
- **Removes:** the three copy unions (`agent_card.cpp:143-154`, `kit_gate.cpp:708-712`, `:813-818`); `accepted/` folders as the truth; per-revision files
  from `persistCanvas` (the log replaces them); `CanvasTrial`-style whole-canvas copies.
- **Proof:** the same gate verdicts on `test_kit_gate` and `test_kit_cases`. Two items accepting one path: the second is refused, naming the first. An attempt
  killed mid-way resumes at its last commit. A structure test: no project file is written outside the materialisation.
- **Done** (2026-12-23, 2026-12-24): one union of accepted work in plan order (`acceptedFiles`) serves the gate's workspace, the product and every view and
  `READ`; views are pinned when an attempt begins; acceptance lands over what others accepted since (`landOverAccepted`). The record is the run canvas
  (`run_record.hpp`): per node a list of content ids over the run store's bodies, each change a `canvas.edit@1` event; there is no `accepted/` folder. An
  attempt logs every revision the same way (no file per revision), and a job stopped after a commit goes on from its last commit. A run recorded with
  folders is refused by name (since 2026-12-27). A job killed outright on a hosted engine still pays again for calls it had no
  kept reply for; mock and human workers pin nothing.
- **Proof:** `test_canvas_agent` (merge, refusal by name, unseen file, the record, replay, "canvas-resume"), `test_kit_gate` and `test_kit_cases` (the
  same verdicts from the record).
- **First increment:** the run canvas as the read model only. It is built at each acceptance and replaces `projectFiles` for every reader, with the
  dependency-closure rule. On its own it fixes the inconsistent unions and the unpinned reads.

### 5. Delegation in one mechanism
- **Canvas:** F6 volatile regions as claim targets, enforced by `applyWithinClaims` (FOLDING.md 15's provisional rule). A claim on a function block as a
  virtual bound. The K4 rule for whole-text writes (decision 3).
- **Squad:** the fork executor on library sessions. Each section is a fork of the attempt with its own view (function at full, siblings at signatures, the
  skeleton at signatures), staged, checked on its overlay, then landed. The skeleton stays `expandSkeleton`. `RunDocument` moves to the same
  calls, and its marker regions become volatile regions.
- **Removes:** `Canvas scratch = canvas` per commit (`fork.cpp:880`); Squad's string bound check (`:853-866`); `sectionViewFor` and `foldedViewFor`;
  `shared_page` (removed 2026-12-27: only tests called it).
- **Proof:** `test_fork` and `test_run_document` pass. A seeded cross-section edit is refused by the library, naming the bound. The no-lost-commit check stays
  green. `test_fork`'s user turns become deterministic and join the census.
- **First increment:** pinned section views, so fork prompts stop depending on thread timing.
- **Done** (2026-12-23, 2026-12-24): every section of a phase is shown the files as they stand when the phase begins (`test_fork`, "fork-pinned"), and a
  commit is a `CanvasTrial` on the canvas, not a copy of it. Each section's function is a volatile region bound by its write claim, and both the ownership
  of a reply's edit and every commit go through `applyWithinClaims`; the harness's string check is gone, and what a worker is told is unchanged.
  `RunDocument` already used these calls.
- **Left:** a section keeps its own conversation over the attempt's canvas, not a library `Session` fork with its own staged overlay: the region and the
  claim give the bound, and a second copy of the canvas per section would change nothing a model sees. The census still compares `test_fork`'s system
  messages only: a retry's compiler text names line numbers that depend on which sibling committed first.

### 6. Non-code layers as mounts
- **Canvas:** layers as fold targets (O2), only if a measure asks for them. Otherwise nothing new.
- **Squad:** mount the plan, cards, contracts, findings and decisions as read-only Markdown or JSON (`@plan/`, `@cards/<id>.md`, `@findings/`,
  `@decisions/`), with their L0 rows in every view as a menu. Module authors and the plan reviewer get a band view of siblings' contracts and the existing
  source. Plan findings become review-layer items anchored to cards.
- **Removes:** the 12000 and 3000 cuts (`planner.cpp:279`, `:660`, `:692`); card pushes a view now covers.
- **Proof:** `test_planner` passes. No `substr` cut on cards, contracts or sources remains in `planner.cpp`. A project with a real `plan/` folder keeps both
  addresses apart.
- **First increment:** cards mounted for the plan reviewer, in place of the 12000 cut.
- **Done** (2026-12-23): every project `READ` and view serves `@plan/<item>.md`, `@gate/<item>.txt` and `@findings/<item>.md` (the item's last pass). The
  12000 and 3000 planner cuts were already gone when this was checked. The architect's part-way clips (1500, 4000, 2000, 3000, 1200, 2500) are now whole
  text or `fitText` at a share of the reader's window.
- **Since** (2026-12-24): `@decisions/plan.md` (the plan review's binding decisions) and `@decisions/<item>.md` (arbitrations and tests set aside) are
  mounted when there are any. The plan reviewer has the siblings' cards whole in the candidate plan, and a view of the existing source with the sibling
  modules folded when the whole does not fit it.
- **Since:** a plan finding is an item of the `issues` layer with its states, linked to the plan item it affects (`test_module_planner`).

### 7. Reviewers and testers: change views and independence
- **Canvas:** a filtered source (scope plus hidden prefixes, as `visibility.hpp` does for store items) if mount policy is not enough.
- **Squad:** role policy says which mounts each role may open. A refused read answers with the reason and a route. The node reviewer sees the attempt as a
  `compacted` change view over the accepted pin, with the band around it. It turns multi-turn only where its minimum does not cover the change. A reviewer's
  view never forks from an author's. Findings anchored to blocks, shown to the author as overlays.
- **Removes:** `kGateClip` and the 2500 cuts (`reviewer.cpp:33`, `:53`); the half-window file rule (`:218`).
- **Proof:** a tester's view of a `tests` node cannot open the implementation when policy says so. Tagged unseen-content findings fall on replayed reviews.
- **First increment:** the reviewer's change view.
- **Done** (2026-12-23): files that fit half the reviewer's window are shown whole, as before; else one view of them, folded from the lines that differ
  from what was accepted and from what the harness named, with `READ` answered before the review (new lines only, ceiling 8). Nothing is "not shown". A
  tester's view already holds an implementation that depends on its tests at names only (decision 8), by the dependency-closure rule.
- **Since** (2026-12-24): the view policy is data (now `kContextRules`, `context_scope.hpp`): a reviewer is not shown earlier findings, and nobody reads the insides of work their
  build does not include (the answer says why and to raise a CONCERN). A `now` finding anchored `file:line` is noted under that line in the author's view,
  followed there by a source anchor; the guidance text is unchanged.
  **Unproven on a model:** that a folded review with reads cuts unseen-content findings, and that the note under a line helps.

### 8. Harness mends as canvas transactions
- **Canvas:** nothing new: `declarationsOf` and `usesOf` cover it.
- **Squad:** a promised name is one the contract names, the tests use, and no project file declares. Its stub text comes from the kit (data). Both
  `stubPromisedNames` and `mendScaffoldImports` become transactions on the gate's materialised canvas.
- **Removes:** the JavaScript regexes (`kit_gate.cpp:306-330`, `plan_checks.cpp:712-730`).
- **Proof:** the same verdicts on `test_kit_gate`. A Python case is mended by the same code.
- **First increment:** `stubPromisedNames` on the name queries.
- **Done** (2026-12-23): both the gate's test-first stubs and the planner's scaffold mend use one rule (`stubs.hpp`): the kit states how an import is
  written and what a stub is (`importPattern`, `moduleFiles`, `stubFunction`; web kits and `py/app@1`), and `declarationsOf`/`usesOf` say whether the
  file has the name. Since 2026-12-24 the stubs are transactions by `harness` on a canvas, for the gate's
  workspace and the plan's scaffold, and logged. `checkWebScaffoldImports` stays web-only (backlog, language rules as kit data).
- **Proof:** `test_plan` (JavaScript and Python), the kit gate tests.

### 9. Hosted workers over MCP
- **Canvas:** a locked-root mode in which a caller's different root is refused; views served by bookmark; multi-file publication; claims by canonical target.
- **Squad:** a hosted worker gets its view's bookmark and the canvas MCP. Mounts marked local-only are never served to it. A whole-file reply is applied only
  with the revision it was shown.
- **Removes:** the whole-file paste and the 3000 gate cut (`cli_backend.cpp:704-711`).
- **Proof:** model-free first, in `test_agent_sandbox` and `test_agent_multi_sandbox`. Then one owner-approved paired run per host on a shootout fixture.
- **First increment:** the locked root. It is a security fix on its own.
- **Done** (2026-12-23): a hosted worker's process is given `SUB0CANVAS_WORKSPACE` (the attempt's `out/`) and `SUB0CANVAS_WORKSPACE_LOCKED=1`, so a
  canvas MCP server it starts refuses any other root (Sub0Canvas's locked mode).
- **Fails closed** (2026-12-23): the lock no longer rests on the command-line passing its environment on. Squad's `claude` backend always passes
  `--strict-mcp-config` (no server of the operator's own settings starts) and rewrites a given `--mcp-config` so every server's own `env` carries the lock
  (`lockedMcpConfig`; one that cannot be rewritten is refused). Sub0Canvas's Codex plugin now forwards the lock variable.
- **Since** (2026-12-24): with the `claude` backend and a canvas server configured, a provided file over 16,000 characters is shown folded and is whole in
  the attempt's locked workspace while the worker runs, to be opened with the canvas tools; it is taken out before anything reads the workspace
  (`test_cli_backend`). The worker's own files and every worker without the server are pasted whole: a whole-file reply needs the whole file. An external
  adapter (`--backend adapter`) has no tools and only inherits the lock variables.
- **Left:** no bookmark is served. **Unproven on a host:** a real `claude` run with a canvas server configured.

### 10. The sweep
- **Canvas:** delete `foldedViewFor`, `sectionViewFor`, `regionView`, `layerInline`, `layerFocus` and `layerSummary` once nothing calls them. Close Canvas
  backlog item 2.
- **Squad:** delete leftover fixed cuts. The composer is the only fit. Close this brief and on-demand-context.md with an outcome. Move open points to the
  backlog.
- **Proof:** grep finds no caller of the old presets in either repository. The quick tiers are green in both.
- **Partly done** (2026-12-23, 2026-12-24): Canvas's string views and Squad's `draftView` are gone, and with them the canvas executor's clamps, reserves and
  gate clips, the session executor's reserves and 3.2 estimate, the validator's source cuts, the architect's and fork's part-way clips, the 7,000 and 1,500
  character card clips and the reviewer's "not shown" rule. A design polish revises the brief (kept only if it loses no heading, name or number).
- **Kept, deliberately:** `fitText` (whole lines, saying what it left out) on gate text and documents at a share of the window; the briefing file's
  2,500, 900 and 400 fits (a summary for a decision, whole lines); the 12,000 on a hosted worker's last gate text; the Portal's 1,600 character shape of a
  product file (a display, not a prompt). **Unproven on a model:** the revised design brief.

## What is left
One thing: a paired model run, read for tokens, turns and repairs under the views (replays cannot show them; [backlog](../core/backlog.md) row 11). The brief
closes with it. What a step lists as left beyond that is dropped until a run shows it is wanted; each step says why it is not needed.

## Failure and recovery
| case | behaviour |
|---|---|
| the band's minimum is over its maximum | the turn is refused as an infrastructure fault with the manifest. The node gets a send-back asking for division |
| the engine cannot count tokens | the calibrated ratio counts; the manifest says the count was estimated |
| a kept expansion's code was deleted or rewritten past recognition | dropped and reported (orphaned); moved ones are shown as probable and must be read again before a line edit |
| the contract changes | the item's views reset to the band, with old expansions kept as suggestions |
| another item landed during an attempt | the attempt stays at its pin; a `since` brief at the next turn when it touched the attempt's files; landing rebases or is refused, naming the item |
| the daemon dies mid-attempt | the attempt replays its log to its last commit; staged but unlanded text is lost by design and said so |
| a read asks for what policy denies | an answer with the reason and a route (CONCERN), never silence |
| a whole-text write names an old revision | refused (decision 3) |

## Decisions (provisional, taken as recommended; the owner may change any)
Included here: the composer core is built in this programme; the run canvas is the truth for accepted work; a view defaults to the dependency closure;
Sub0Canvas backlog item 2 (this adoption) is un-parked; the canvas MCP gets a locked root before any hosted worker uses views.

1. A view belongs to a role, an agent and a work item. A different role never inherits it, even inside one item.
2. Kept expansions never expire by time. They re-anchor; a lost one is dropped and reported. A contract revision resets to the band and keeps them as
   suggestions.
3. A whole-text write must name the revision it was shown. A stale one is refused.
4. Virtual blocks are volatile regions, bound by assignment or claim.
5. The band's maximum is a share of the model's window after reply room. Its minimum is the item's files, its neighbours' contracts and its callers'
   signatures. Both are policy per role.
6. Plan and cards are read-only mounts first.
7. Accepted revisions are read by default. Drafts are read only by a skeleton's integrator and, for signatures, by neighbouring sections.
8. A tester may be denied the implementation it is to test.
9. A single-call role takes more turns only when its minimum does not cover the work.
10. Outside hosts use the same surface, over MCP, with a locked root.
11. Each old path goes when its last caller moves.
12. The view spec and pin are recorded with every call.
13. A view's default scope is the gate's build set (the dependency closure). Other accepted work is shown marked "not built with you", at names only.
14. The composer core is built in this programme, with the canvas executor first (needs the owner's go-ahead: prompt-composer.md is design only).
15. A band that cannot fit is a request to divide, not a cut.
16. Non-code layers live in mounts with their own ids (`@plan/`), never in the project's own paths.
17. Comparisons of old against new live in tests. No runtime switch is left on `main`.
18. An attempt's work is durable through its own log. Staged overlays are only for checks before a land.
