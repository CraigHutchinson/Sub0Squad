# Audit: where the harness reads and writes file paths instead of the canvas (2026-12-24)

Status: phases 1 to 3 built and phase 4 in part, on `feat/canvas-record` (2026-12-25): section 8 says what is done and section 10 what is left. Sections
1 to 3 describe the code as audited, `main` at `8885a39f` (Squad) and `dab18f5` (Sub0Canvas), and are kept as the reason for the change. Companions:
[canvas-view-adoption.md](canvas-view-adoption.md) (what agents see), [harness-resilience-2026-12-24.md](harness-resilience-2026-12-24.md) (fault classes,
and the `harness` diagnostics layer being built beside this audit).

Owner's aim: canvas content is generally discoverable and audited through one common interface, so that others (people, reviewers, other agents, tools) can
observe and review it. This audit lists everything a run writes and reads, says where each artefact lives today, and proposes the interface and the order
of work.

## 1. Summary

- **The store is where things are written, not where decisions are read from.** Every workflow has a run store (`<workflow>/store/`: `canvas-events-1`
  segments, `.bodies/` by content id). The one artefact that really lives there is accepted work (the run record, `run_record.hpp`). The ledger,
  orchestration, runs and concerns layers are true store records too. Nearly everything else is **written to a file first and mirrored as an item**, or
  **only a file**. Of the modules that decide what happens next (`loop_engine`, `reviewer`, `architect`, `daemon_workflow`, `workflow_jobs`, `enhance`,
  `validator`, `kit_gate`, `cli_backend`), **none reads the store**: together they read files in about 110 places. Only the observers read the store
  (`cli_project` bundle, `coverage`, `ledger`, `orchestration_layer`, `recall`, `replay`, `portal_provider` overview), and they often read the files too.
- **Two sources of truth that disagree, found in code:**
  1. `plan.json` is rewritten by the daemon (division merges, added waits, plan edits: `daemon_workflow.cpp:144`, `:165`, `:327`, `:632`) and by the
     supplied or document-mode planner (`planner.cpp:407`, `planner_document.cpp:316`, `:356`) with **no `planning/plan@rN` item published**, so the
     planning layer shows an older plan than the one being run. The journal also holds the amended plan (`workflowPlanAmended`): three copies, one stale.
  2. "Accepted" is three things: `nodes/<id>/accepted.json` (a marker and gate metadata, which `enhance`, `division` and `daemon_governance` test for),
     `nodes/<id>/accepted.files` (the list over bodies), and the `canvas.edit@1` events. Nothing checks that they agree.
  3. The validator writes the product to `product/` and also publishes every product source as a `code` layer item (`validator.cpp:1155`), beside the run
     record's accepted files: three copies of the code, of which only the run record is the truth.
  4. Concerns are `pass-N/concerns.md` files; the `concerns` layer is a projection the daemon rebuilds by walking directories (`orchestration_layer.cpp:210`).
     A reader of either can see a different set while the walk lags.
  5. The portal reads `drive.txt` and `project-checks.json` from the workflow directory **or, if absent, from `product/`** (`portal_provider.cpp:1439`,
     `:1445`): two places for one artefact, and the fallback hides which one was written.
  6. `workflow_status.cpp:218` still reads `<state>/ledger.ndjson`, which no code writes any more (`appendLedger` has no caller outside `test_workflow_outcomes`): a reader left on a
     retired file, of the kind the history keeps showing.
- **Readers left on removed folders is a recurring class.** `57f57eb9` replaced the `accepted/` folders; `1d10ab4f` then found the hosted adapter, the
  report tools and the grader still reading them; `70dd1e48` found `context_report.py` looking for `run-info.json` in the wrong directory and the smoke
  tests naming bodies by the wrong hash. The cause is the same every time: **each reader re-implements the on-disk layout** (Python reads
  `accepted.files` and `.bodies/<id>` itself: `squad_adapter.py:62`, `grade_run.py:58`, `context_report.py:95`; `enhance.cpp:109` walks `sandbox / "nodes"`
  by literal, bypassing `WorkflowLayout`). A common read interface removes the class, not one instance.
- **The most review-worthy artefacts are not on any layer:** node review findings (`review.json`), arbitrations (`arbitration.json`), referee rulings
  (`referee.json`), disputes, repair guidance, gate verdicts (`verdict.json`) and gate text (`gate.txt`) for the session and fork executors (the `issues`
  layer is filled only by the canvas executor, and only with the issue-layer switch on: `canvas_agent.cpp:425`).
- **The agent's own mounts are file-backed.** `@plan/`, `@gate/`, `@findings/` and `@decisions/` (adoption step 6) are built by reading
  `design-brief.md`, `gate.txt`, `review.json`, `arbitration.json` and `referee.json` from disk (`view.cpp:90-120`). The mount surface is the right
  discovery interface for agents; its source should be the store.

## 2. Inventory: everything a run writes and reads

Legend: **S** on the store only, **F** a file only, **F+S** a file and a mirrored item (two truths), **S→F** store first, file written from it (one truth).
"Readers" lists the code that decides on it; observers (portal, bundle, Python) are in section 3.

### 2.1 Workflow level (`<state>/workflows/<id>/`)

| artefact | writer | readers | where | layer / item |
|---|---|---|---|---|
| `plan.json` | planner (modules, document, supplied), daemon (amend, waits, edit), scenario | almost every role (32 call sites), view `@plan/` | **F+S, stale** | `planning/plan@rN` only from the module planner; daemon amendments unpublished |
| `plan.candidate.json`, `plan-review.json` | planner review | planner, bundle, portal | F+S | `planning/plan-review@rN` (candidate: file only) |
| `design-vision.md`, `designer/ideation-rN.md`, `design-brief.md`, `design.md`, `design-review.md` | designer, plan polish | planner, validator, view (`design-brief.md` into `@decisions/plan.md`), portal, bundle | F+S | `planning/design-*@rN`, body id in `data` |
| `design-deficiencies.txt` | designer | `orchestration_layer` | F | none |
| `brief.json`, `questions.json`, `clarify-input.json`, `owner-requirements.txt` | clarify stage, daemon, governance | planner, wizard, worker card | F | none (answers are journal events) |
| `project-checks.json` | validator | runner, portal | F+S (and a copy under `product/`) | `planning/project-checks@rN` |
| `validation-report.md` | validator | status, portal, `scorecard.py` | F+S | `planning/validation-report` |
| `drive.txt`, `drive.png`, `drive-*.png` | kit gate / validator drive | portal | F (text in two places) | none |
| `deliverables.json` | kit gate | status, portal files, Python | F | none |
| `enhancement.json` | enhance | daemon | F | none |
| `needs-plan.md` | daemon | owner | F | none |
| `report.md` | runners, kit gate, status | status, portal work, Python | F | none |
| `kits/` | kit snapshot | gate, planner | F (immutable, hashed) | none |
| `product/` | materialised from the run record, then repaired by the validator | gate, portal, browser | **F, plus `code` layer copy** | `code/<path>` items (third copy) |
| `store/` | everyone (segments) | observers | S | runs, orchestration, control, bench, issues, concerns, planning, code, test |
| `store/feeds/` | live text channels | portal (live) | F by design (streaming), closed by a `control` record | reference only |

### 2.2 Node and pass level (`nodes/<id>/`, `nodes/<id>/pass-N/`)

| artefact | writer | readers | where | layer / item |
|---|---|---|---|---|
| `accepted.files` + `.bodies` + `accept-<node>` segment | run record | gate, views, product, adapter | **S→F** (the model to copy) | `canvas.edit@1` |
| `accepted.json` | gate records | enhance, division, governance, status, `run_kpis.py` | F (a third "accepted" truth) | none |
| `out/` (attempt files), `ws/` (gate workspace) | worker, gate | compiler, tests | F, materialised; attempt logged as `canvas-<item>-aN` | logged |
| `gate.txt`, `failures.txt`, `observation.json`, `refusals.json`, `dropped.txt` | kit gate | worker, reviewer, architect, loop, view `@gate/`, portal | F (issues layer only for the canvas executor with the switch on) | `test/gate-cmd` per command; `issues` sometimes |
| `verdict.json`, `result.json`, `failure.json` | gate, shim, attempt failure | loop, reviewer, architect, daemon, portal | F (plus a `control/verdict` summary from the agent) | partial |
| `agent.json`, `fork.json`, `compose.ndjson`, `calls.ndjson`, `model-calls.ndjson`, `raw-http.ndjson` | executors, engine | `context_report.py`, coverage, optimiser | F (`control`/`bench` summary items) | summary only |
| `conversation.md` | executors | recall, replay | F | none |
| `concerns.md` | stance (append) | architect, kit gate, daemon, enhance, replay, `concerns` projection | **F, then projected** | `concerns` layer (rebuilt by walking) |
| `review.json`, `review-2.json` | node reviewer | loop, architect, enhance, view `@findings/` | **F** | none |
| `arbitration.json`, `referee.json`, `division-evidence.json`, `fragment.json`, `card-changes.txt` | architect, referee | loop, daemon, view `@decisions/` | **F** | none |
| `repair-guidance.txt` | daemon (from a resolution's note) | worker card, architect | F (copy of a journal answer) | none |
| `dispute.txt`, `owner-requirements.txt` (node) | worker card, governance | daemon, worker card | F | none |
| `strategy.json`, `scope.json`, `contract.json`, `gaps.json`, `mends.json`, `mend.txt`, `suite.txt`, `suite-removals.txt` | daemon, loop, gate, mends | executors, loop, gate, portal | F | none |
| `views-<role>--<item>` | view | executors | S (`view.put@1`) | already store-first |

### 2.3 State, jobs and engine (`<state>/`)

| artefact | writer | readers | where |
|---|---|---|---|
| `journal/journal-*.ndjson` (`journal-1`) | daemon | daemon replay, status, `orchestration` projection | F, own format; projected to the store |
| `jobs/<id>/run-N/` `spec.json`, `env.json`, `shim.json`, `exit.json`, `stdout.log`, `stderr.log`, `events.ndjson` | daemon, shim, supervisor | supervisor, `logs`, portal files | F (process records) |
| hosted worker `task.json`, `mcp-locked.json`, `claude-stdout.ndjson`, `claude-stderr.log`, adapter logs | `cli_backend` | the worker process, operator | F (`control/cli-turn`, `bench/cli-bench` summaries) |
| `run-info.json`, `portal.json`, `project-answers.json`, `engines/*.profile`, `engine-cpt/*` | daemon, wizard, view | first use, portal, planner, views | F (configuration and calibration) |
| `ledger.ndjson` | nobody now | `workflow_status.cpp:218` | **dead reader** (the ledger is the `bench` layer) |

### 2.4 How roles hand each other information

Today a role hands work on by writing a named file in a pass directory and the next role is told the workflow directory (`--workflow-dir`) and reads it
by name: worker → gate (`out/`), gate → worker (`gate.txt`, `failures.txt`), reviewer → loop and worker (`review.json`, `@findings/`), worker → architect
(`concerns.md`), architect → loop and worker (`arbitration.json`, `referee.json`, `fragment.json`), daemon → worker (`repair-guidance.txt`,
`strategy.json`, `dispute.txt`), owner → worker (`owner-requirements.txt`). The handover is invisible to anyone not reading that directory, its
history is overwritten or archived by renaming (`archiveExistingFile`), and each reader knows the path. The store's links (`derived-from`, `revises`,
`repliesTo`) and inboxes (subscriptions with cursors) were built for exactly this and are used only by the planning layer.

## 3. Observers: portal, CLI, bundle, Python tools, hosted adapters

| observer | reads the store | reads files | notes |
|---|---|---|---|
| Portal overview (`squad-overview` document) | yes, layers as `layered-doc-1` | | the right shape |
| Portal node detail, artefacts, project files | | `gate.txt` (cut to 4,096 bytes), `verdict.json`, `failure.json`, `gaps.json`, `drive.txt` (two places), `validation-report.md` (8,192), `project-checks.json` (two places), screenshots, a fixed list of planning files, `product/` (first 128 files) | its own file list (`kPlanningFiles`) must be kept in step with every writer by hand |
| `project bundle` | planning and issues layers as titles | design and plan files, `plan.json`, accepted texts | prints the workflow's absolute directory (a home path in an exported bundle); node scope matches issues by substring (`dev-app` matches `app`) |
| `project status`, `run coverage`, `recall`, `replay` | partly | journal, `accepted.json`, `report.md`, `conversation.md`, `concerns.md` | |
| `validation/*.py`, `scripts/*.py` (`run_kpis`, `context_report`, `grade_run`, `scorecard`, `golden_run`, `corpus`, `campaign`, `element_run`) | segments parsed by hand | pass files by name, `accepted.files` and `.bodies/<id>` by hand | the drift class of section 1; `golden-run` tests catch it after the fact |
| Hosted adapter (`squad_adapter.py`) | `.bodies` by hand | `accepted.files`, plan, gate | re-implements the run record |
| Hosted `claude` worker over canvas MCP | no: its MCP root is the attempt's `out/` folder | the pasted card | it can open code, but not the plan, gate or findings it is told about |

## 4. The common interface

Sub0Canvas already has every piece; Squad should use them and add one thin reader. Nothing new is needed in the library for phases 1 to 3.

1. **One record per run: the run store.** Every artefact that a role decides on, or that someone may want to review, is an **item** on a named layer,
   with its text as a **body** (content id), its author from the event envelope, and its history as `revises` / `derived-from` / `repliesTo` links. A
   revision is a new item linked to the old (as `planning/plan@rN` already is), never an overwrite.
2. **Layers by kind of content, not by writer.** Proposed: `planning` (as now), `gate` (verdicts, gate text, refusals, observation, per node and pass),
   `review` (findings, arbitrations, rulings, disputes, concerns: the one place for "who objected to what"), `guidance` (repair guidance, strategy,
   owner requirements, resolutions handed to a worker), `evidence` (drive text, screenshots, deliverables, delivery manifests: text as bodies, binary as
   a referenced file with its content id, like `delivery-evidence` today), `bench` and `control` (as now), `harness` (the diagnostics feature: section 7).
   `issues` stays the anchored-to-code projection of gate failures. A `code` layer goes: the run record is the code.
3. **One reader in Squad.** A `RunArtefacts` API (beside `run_record.hpp`): `latest(layer, kind, node, pass)` → text and item; `history(key)`; `list(query)`.
   Every decision-making read in section 2 moves to it. A file in a pass directory is then a working copy written from the item (for a compiler, a
   browser or a human with an editor), never read back.
4. **One discovery surface for every audience, all over that store:**
   - agents: the existing mounts (`@plan/`, `@gate/`, `@findings/`, `@decisions/`), sourced from the store, plus an L0 menu row per layer; role policy
     (`kViewPolicies`) and Canvas visibility decide who may open what;
   - people: the portal's overview already renders layers; node detail and artefacts read the same items, so its hand-kept file list goes;
   - tools: `sub0canvas serve` (`query-1`: bounded pages, cursors, hidden prefixes) pointed at the run store, and a `sub0squad project items|show`
     command over the same query for the CLI and Python; Python stops parsing segments and bodies itself;
   - export: the bundle is Canvas's `layered-doc-1` / `canvas-archive-1` of the store (Squad's `archive` and Canvas's CL5 archive), with Squad's markdown
     bundle a rendering of it;
   - follow and review: inbox subscriptions (a reviewer subscribes to `review` and `gate` for its node; the portal to everything), bookmarks of views for
     "what was this role shown".
5. **Audit is the log.** Who wrote what and when comes from the envelope (A6), so "observed and reviewed by others" needs no extra field: an export of
   a layer is its audit.

## 5. What stays a plain file, and why

| stays a file | why |
|---|---|
| `out/`, `ws/`, `product/` | a compiler, test runner or browser needs a folder. Written from the store (`materialise`), never read back for a decision |
| screenshots and other binary evidence | the store takes UTF-8 only; the item holds the content id and the path, as delivery evidence does |
| `store/feeds/` | live streaming channels; the finished text is a body |
| job process records (`spec.json`, `env.json`, `shim.json`, `exit.json`, `stdout.log`, `stderr.log`) | the supervisor reads them across a crash before any store exists; summaries are already `control`/`bench` items |
| `raw-http.ndjson`, `claude-stdout.ndjson`, `claude-stderr.log`, adapter logs | may hold headers, tokens or whole responses: never published (below) |
| engine profiles, `engine-cpt/`, `portal.json`, `run-info.json`, `project-answers.json` | configuration and machine facts, not run content |
| `journal/` | the daemon's own `journal-1` log; its projection (`orchestration`, `runs`) is already the store's |
| kit snapshot `kits/` | immutable and hashed; an item naming the kit hash is enough |

## 6. Privacy, tokens and complexity

- **What becomes observable.** Publishing makes an artefact visible to every store reader: the portal (which may be bound to the LAN), the bundle, and a
  hosted worker if its MCP is ever pointed at the store. Rules: (a) raw captures and environment stay files (section 5); (b) anything holding a prompt,
  a hosted reply or an absolute path is tagged with a hidden prefix (`private/` or `local/`), which Canvas's `visibility.hpp`, the query policy and
  inboxes already honour; (c) a hosted worker is served only untagged items, matching adoption decision 10's "local-only mounts"; (d) items carry
  workflow-relative paths only. Today's bundle already breaks (d) by printing the absolute workflow directory.
- **Tokens.** Nothing here adds model tokens by default: mounts are already served on demand, and a layer menu row is one line per layer. Bodies are
  content-addressed, so a revision unchanged costs nothing. Diagnostics (section 7) are the one feature that adds tokens per call, and it is off by
  default.
- **Run time and complexity.** `loadRunStore` replays every segment; deciding roles reading the store would replay often. Use `RunStoreFrontiers`
  (cached per-writer frontiers) in the daemon and one load per job elsewhere. The complexity removed is larger than that added: one reader in place of
  about 110 path reads, a portal file list and eight Python re-implementations of the layout.
- **Risk.** Moving a decision read from a file to the store changes behaviour only if the two disagreed, which is the point; every move is proved by
  the existing tests (`test_kit_gate`, `test_loop_engine`, `test_reviewer`, `test_golden_run`) giving the same verdicts.

## 7. The `harness` layer (diagnostics, built in parallel)

The diagnostics feature (`do --harness-diagnostics`, off by default) publishes each harness report as an item on a `harness` layer by the calling actor's
writer, and derives `harness-diagnostics.md`, `project status`, the portal, `project bundle` and `run_kpis.py` from it. That is already the shape this
audit asks for (**S→F**: the item is the record, the file a rendering). This plan builds nothing of it; it only asks that the layer follow the same
rules as the others: items keyed by node and pass where known, the reply that raised it linked by `discusses`, prompt excerpts tagged `private/`, and
`run_kpis.py` reading it through the common reader once phase 3 lands. The gaps this audit finds (a stale plan item, a dead ledger reader, a
fallback path) are the kind of thing a diagnostic report should name, so phase 1's consistency check can publish to `harness` as well.

## 8. What was built

| phase | step | where | proof |
|---|---|---|---|
| 1 | The dead `ledger.ndjson` reader and its functions are gone; the portal has one place per artefact | `ledger`, `workflow_status`, `portal` | `test_workflow_outcomes`, `test_portal` |
| 1 | Every plan a run is given is a `planning/plan@rN`, through one helper | `run_artefacts` | `test_run_store`, `test_project` |
| 1 | The bundle names no directory of this machine; issues are keyed and marked by their node | `cli_record`, `canvas_agent` | `test_project` |
| 1 | `project check-record [--report]`, asked of the golden run too | `record_check` | `test_record_check`, `test_golden_run` |
| 2 | One table of artefacts, one writer (`writeArtefact`) and one reader (`RunArtefacts`); `gate`, `review` and `guidance` items; an artefact is withdrawn, not deleted | `run_artefacts` | `test_run_store` |
| 2 | `project items`, `show` and `accepted`; `validation/run_record.py` is the Python tools' one way to a run's items, accepted work and stored texts | `cli_record`, `validation/`, `scripts/` | `test_project`, `test_qwen_smoke`, `test_run_kpis`, `test_context_report` |
| 3 | Every role reads the plan, gate findings, reviews, rulings, disputes, guidance, concerns and acceptances from the record; the file reads are deleted, and a guard refuses a path to a working copy | all roles | `test_topic`, each role's own tests |
| 3 | Concerns are recorded as they are raised and the `concerns` layer is made from the record; `accepted.json` is the acceptance artefact; an enhancement taken back goes through the edit log; the `code` layer is gone | `stance`, `orchestration_layer`, `gate_records`, `run_record`, `validator` | `test_stance`, `test_kit_gate`, `test_executors` |
| 3, 4 | The design documents, plan reviews, project checks, validation report and drive text are recorded the same way, and their readers moved | `designer`, `planner*`, `validator`, `kit_gate` | `test_module_planner`, `test_planner`, `test_reviewer` |
| 4 | The portal's node detail, planning files and artefacts read the record; its hand-kept file list is gone | `portal_provider`, `portal` | `test_portal` |

How to use it, for the next layer (the requirements layer of [requirements-layer-2026-12-24.md](https://github.com/CraigHutchinson/Sub0Squad/blob/docs/requirements-layer/docs/sessions/requirements-layer-2026-12-24.md)):

- **An artefact's key does not change** and says what it is: `review/<node>/p<pass>/review@r1`, `gate/<node>/p<pass>/verdict@r2`, `gate/<node>/acceptance@r1`,
  `planning/plan@r3`. A requirement links to one with the library's typed links (`tests`, `derived-from`, `contests`), and `project show` lists the links both ways.
- **A run's store has everything the library offers an item**: state, transitions with their actor and reason, tags, links and backlinks. Nothing was missing
  in Sub0Canvas and nothing was changed there. `putItem` on a layer of its own, with a segment of its own, is all a new layer needs.
- **A run recorded before the record** is read from its files (source `import`), and the first artefact published to it takes them in, so a paused run goes on.

## 9. Decisions (provisional, taken as recommended; the owner may change any)

1. The run store is the one record of run content; files are working copies or process records (section 5).
2. Layers are named by kind of content (`planning`, `gate`, `review`, `guidance`, `evidence`, `harness`, plus the existing `bench`, `control`,
   `issues`, `orchestration`, `runs`, `concerns`); `code` is retired in favour of the run record.
3. Anything holding a prompt, a hosted reply or a machine path is tagged `private/` and never served off the machine.
4. A revision is a new item linked to the last, never an overwrite.
5. Writers move before readers, and each reader moves in the change that deletes its file read (no runtime switch).

## 10. Left, and what holds it

| left | why |
|---|---|
| The hosted `claude` worker's canvas server opening `@gate/` and `@findings/` (phase 4) | its server is locked to the attempt's workspace by path; serving store items needs a store mode in Sub0Canvas's MCP server that is locked to one run and hides `private/` items. Not begun: the pasted card carries the same texts today |
| The bundle as a rendering of a Canvas export (phase 4) | the bundle reads the record, but is still written by Squad; `layered-doc-1` holds items and not their bodies, so an export alone would lose the texts |
| Role handover by inbox (phase 5) | planned for later; the items and their keys are what a subscription needs |
| Pass records with one writer and few readers: `result.json`, `failure.json`, `agent.json`, `fork.json`, `observation.json`, `fragment.json`, `division-evidence.json`, `contract.json`, `scope.json`, `gaps.json`, `card-changes.txt`, `mends.json`, `mend.json`, `suite*.txt`, `size.json` | untouched: still files, read as files. Each is a row in the artefact table when it is moved |
| Workflow records `brief.json`, `questions.json`, `design-deficiencies.txt`, `needs-plan.md`, `enhancement.json`, `report.md`, `deliverables.json` | untouched, as above; `report.md` and `deliverables.json` are what the owner is handed |
| Python tools that open a working copy (`gate.txt`, `verdict.json`, `accepted.json`, `plan.json`, `dispute.txt`) in a recorded run or, the hosted adapter, for its prompt | they no longer parse the store, and `project check-record` holds the copies to the record; `project items --texts` gives them the same. The adapter also reads archived passes (`prior-retry-N/`), which are evidence and not working copies |
| Screenshots as items with their content id (`evidence`) | the store takes text; delivery evidence shows the form |
| Keys are unique within a run, not across runs | the portal's overview merges several runs' stores, so two runs' `planning/plan@r1` are one item there, as before this change |
