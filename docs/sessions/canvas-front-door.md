# Follow-up session: the Canvas is the front door (Squad as views, pages and controls inside Sub0Canvas)

Status: open (written 2026-12-01 by a Claude Sonnet 5.5 session; the task asked for Opus): a design for the owner's review. Design only; nothing here is built. Backlog and the owner's words:
[the Canvas is the front door](../BACKLOG.md#the-canvas-is-the-front-door-squad-injects-its-views-and-controls-owner-2026-12-01). It fits into
[unified-workflow.md](unified-workflow.md) and the backbone plan ([canvas-backbone-adoption.md](canvas-backbone-adoption.md)), and **supersedes** them where
section 9 says so. Sub0Canvas links are to its `main`; its sources were read at `8a13068`, this repository's at `a5b89ce`.

**Marks.** **[V]** verified in source (file, and a line where it helps, as read on 2026-12-01); **[I]** inference; **[U]** unknown. Everything not marked is proposal.

## Goal

The owner's direction: the Squad portal is not a separate thing. The Canvas viewer is the active entry point to the workflow, and Squad injects views and
workflow pages and panels into it, "new project" and running-project views and controls among them. The old portal was built before the canvas, so it needs
**no legacy support**: this plan looks forward only. The viewer follows a chosen session or user's focus, not only the latest change; the task graph is a
specialised view of a layer; and the links between layers stay checkable.

## 1. The recommendation

**Sub0Canvas's viewer becomes the shell. Squad is an extension of it and the provider behind it. Squad's data are layers.** The word "portal" stops naming a
program of its own. Five words, used strictly:

| Word | What it is | Owned by |
|---|---|---|
| **layer** | data: items with state, tags, links and anchors in a store. The truth for what is shown | written by its producer; the shape is Sub0Canvas's |
| **view** | a presentation of one or more layers: a data **view spec** read by a **renderer** | renderers: Sub0Canvas (generic), an extension (special) |
| **extension** | a named set of contributions to the shell: pages, panels, view specs, renderers, decorators, commands, live feeds | Squad's lives in this repository |
| **shell** | the viewer: navigation, URL state, documents, code and layer panes, selection, **follow**, confirmations, connection state | Sub0Canvas; it knows nothing of Squad |
| **provider** | what stands behind a shell: serves documents, a change feed, live telemetry and commands | Squad's server; a static bundle is the other one |

```
 Sub0Canvas shell (static files, no build, no dependencies)
   |- generic: code, blocks, history, list@1 and graph@1 renderers, follow, links, command forms
   |- extension "squad": Home, New project, Run, Engines, Evidence pages; inbox panel; graph spec + decorators; command list
   |
   `- provider seam:  manifest | documents (snapshot bundle now, query-1 later) | events since a cursor | live feed | commands
          |- static: a folder or bundle, file://, no commands                              (exists in part today)
          `- Squad:  loopback HTTP in `sub0squad`; reads run homes; commands go to the daemon, which stays the only owner of job state
```

The choices that follow from it:

* **Focus following** needs a record the system does not keep today: who touched what, at which text (section 4).
* **The task graph** is the `orchestration` layer drawn by a generic `graph@1` renderer from a data spec. Squad adds decorations and commands (section 5).
* **Links** get no partition of their own for the graph. The graph is a layer in the run's one durable store; partitions follow **identity space and
  lifetime**, never layer. Link health is derived, and a link records which version of its target it was made against (section 6).
* **Forward only:** no loader for old run formats, no side-by-side period gated on feature parity. Each old portal need is carried into the new shape, redesigned,
  or dropped (section 2), and the old code is deleted as its replacement page lands.

## 2. Inventory

### 2.1 What the owner needs, what served it, and its forward home

"Old portal" is `web/portal.html`, `web/portal.js` and `src/portal*.cpp` **[V]**; its server answers `GET /`, `/api/state`, `/api/live`, `/api/files`,
`/api/search`, `/api/file`, `/api/work-report`, `/healthz`, serves generated sites on the next port, and takes two POSTs, `/api/raise` and `/api/answer`, guarded by
a per-run token and a same-origin check (`src/portal.cpp:119-240`). Everything else in it is read-only.

| Need | Old portal [V] | Sub0Canvas today [V] | Forward home |
|---|---|---|---|
| runs, projects, backlog, evidence across homes | Work tab over a registry ([PORTAL_WORK_OVERVIEW.md](../PORTAL_WORK_OVERVIEW.md), `src/portal_work.cpp`) | none | Squad **Home** and **Evidence** pages; that document is their requirements |
| start a run | not offered: the CLI | none | Squad **New project** page and command (3.4) |
| run summary (state, items, tokens, work ratio, rework, rates) | KPI row | none | **Run** page header, from `orchestration` and `bench` items |
| request, requirements, inbox, answers, decisions | Intent card; the two POSTs | items with state, links and `review-1` commands in the library and CLI; not in the viewer | request and decision items in layers; an inbox **panel**; commands |
| planning | its own card over `planner.json` and `planner/` files | none | the `plan` layer and the planner's activity (U3, B5). No port of the card |
| work graph | layered compound layout from the plan alone (`portal.js:111-208`), planning node, live line, model badge, divide/rewrite/integrate marks, waiting-for-answer mark | no graph | `graph@1` (generic, takes over the layout) + Squad spec and decorators (section 5) |
| node detail, nodes, decisions and jobs tables | drawer and tables | inspector (blocks only) | shell inspector for any item; jobs stay a Squad panel |
| transcripts, live streaming | file viewer following `conversation.md` and `live.txt` | none | views over `control` items (B5); the stream is live feed until then |
| files, deliverables, generated site, history search | package card; site on port + 1 under a restrictive CSP | file tree and code per turn; block search | files and search: the shell; deliverables and site: Squad panel, same second origin |
| CPU, memory, GPU, engine slots | system tiles, Engines panel (llama.cpp only) | none | Squad **Engines** page over the neutral snapshot (unified 11.3, GW9). Live feed, not document |
| the shared document being edited | Canvas tab (2.2) | code pane over turns | the shell's code pane with follow. The tab is not ported |

### 2.2 The embedded canvas viewer against Sub0Canvas's viewer

| | Old Canvas tab [V] | Sub0Canvas viewer [V] |
|---|---|---|
| input | `canvas.json` (log) and `canvas/<path>.rN`, re-read every second | `layers/turn-N.json` (`layered-doc-1`), picked by folder, files, drop, demo or `?bundle=` (`src/view.js:93-153`, `:624-631`) |
| shows | one file at one revision with changed lines marked; the log; `live.txt`; transcript links | files and blocks per turn, any layer as cards, fan-out, trace across turns, fix preview, duplicates, block history |
| "follow" | **auto** picks, among running items, the **highest attempt number**, ties to the later item in plan order (`portal.js:488-491`): not the latest change. **Follow the latest** advances only the revision of the file already shown; an edit to another file does not move it (`:507-508`) | none: nothing reloads |
| pin | choosing an attempt turns auto off; the revision slider turns follow off | the URL hash holds turn, file, block and item |
| identity | line numbers | stable block ids, merges and orphans resolved |

**A fact that blocks a plain switch [V]:** the viewer builds a document only from turn files (`src/model.js`, `loadEntries`), and Squad writes them only in the
canvas executor, only for a **failing** verdict, only with the issue layer on (`layeredVerdict`, `src/canvas_agent.cpp`; its calls are all on failures).
`src/fork.cpp` writes none. So a clean first-pass attempt and every forked attempt open as nothing. Forward fix: **Squad writes a snapshot at every canvas
commit, in every executor** (not a second loader for `canvas.json`: the viewer keeps one input).

### 2.3 What Sub0Canvas already has, and what it lacks

| Area | Has [V] | Lacks [V unless marked] |
|---|---|---|
| document and identity | revisioned `Canvas`, block index, anchors and the resolver (`resolver.hpp`: resolved, moved, orphaned, never a silent move) | `Anchor` has no document or name field (`layer.hpp`) |
| store | items with state, tags, links, data, authorship from the log; reverse link index (`linksTo`) (`store.hpp`) | links are unversioned and unchecked (6.1) |
| events | `Event{kind@ver, writer{namespace,writer}, lamport, subject, time, payload}`; unknown kinds kept verbatim; `Log`/`since(position)` (`event.hpp`) | no kind says what anyone looked at |
| sessions and views | sessions own views; a view is pinned or unpinned, recorded as events; four delta forms; claims and notes (`view.hpp`, `session.hpp`, `claims.hpp`) | no viewport or focus in a view record; `PresenceProvider` has only `NoPresence`; `openChannel` refuses |
| standing queries | `SubscriptionQuery`: layers, kinds, tags, states, sources, text, blocks, paths, event kinds (`inbox.hpp`) | **no writer or actor filter**, though [VIEWS.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/VIEWS.md) section 1 lists actor in a view's scope |
| reading | `query-1`: bounded, cursored `tree`, `file`, `blocks`, `layers`, `layer`, `events`, pure | no transport; `layer` answers source, state and tags but **no links or data** (`lib/src/query.cpp:581`); no backlinks operation |
| snapshot | `layered-doc-1`; texts once by content id; optionally the whole store under `store` | the flat `layers` carry no state, tags, links or data, and the viewer ignores `store` |
| viewer | static, no dependencies, no `innerHTML`, state in the URL hash | one global state on fixed DOM ids, full re-render (8 of 10 interactions over budget at 1,590 files, [AUTHORING.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/AUTHORING.md) 3.2); `layerMeta` loaded and not shown; no live update, no follow, no extension point |
| edit record | `canvas.json`: path, `by`, revision, base, from, to, delta (`lib/src/canvas.cpp:202`) | no time, session or turn; **reads are not recorded** (Squad keeps a count in `agent.json` and a line of prose in the transcript); in a fork `by` is the section name |

Not built in Sub0Canvas: `serve`, the live channel, presence, the page's windowing. This design does not wait for the whole of `serve`: the provider seam is
small, Squad's own server implements it first, and `sub0canvas serve` can implement the same seam later.

## 3. The shell and the Squad extension

### 3.1 Contributions

An extension is a manifest (`extension-1`, data) plus, where data cannot say it, script files **served by the provider the user started**.

| Contribution | Says | Squad's first set |
|---|---|---|
| **page** | id, title, nav place, route, scope (workspace, run, part) | Home, New project, Run, Engines, Evidence |
| **panel** | dock slot, the scope it shows in, layers it reads | inbox, active now, jobs, deliverables |
| **view spec** | a layer, a renderer id, the field and link mapping (5.2) | the work graph |
| **renderer** | an id and version, registered by script | none at first: `graph@1` and `list@1` are the shell's |
| **decorator** | extra marks on a node, row or header, from item data or a live feed | model badge, running line, slot sparkline |
| **command** | id, input schema, class (3.4), what it applies to | `squad.request.raise`, `squad.request.answer`, then more |
| **live feed** | a name and schema of telemetry that is **not** the document | engine snapshot, running job progress |

**Rules.** A document names a renderer or spec id and **never carries code or markup**. An unknown id falls back to `list@1` and says so. Sub0Canvas holds no
Squad name (a repository check); it proves the seam with its own **fixture extension**. With no provider the shell opens a folder or bundle from `file://`, as now.
The page stays on loopback and fetches nothing from the network.

### 3.2 The provider seam

| Operation | Answers | First implementation | Later |
|---|---|---|---|
| manifest | provider name, extensions, documents, the commands it will accept now | Squad | |
| documents | the runs and their code documents, by opaque id | snapshot files as a bundle | `query-1` (`QueryServer::handle` over the store), with the page's windowing (Sub0Canvas V1a) |
| changes | events since a position, and "this document has a newer snapshot" | long poll | server-sent events (Fabric W4's transport) |
| live | one named feed's latest value | poll, as today's `/api/live` | |
| command | one request in, a result or a structured refusal | Squad | |

Requests and replies use the **shared request envelope** (Sub0Fabric `CONTRACTS.md` section 7, as `query-1` and `review-1` do **[V]**); this design defines no
second one. The positions and stream names are that contract's too.

### 3.3 Where it is served

`sub0squad` serves the shell's files, taken from `CPM_Sub0Canvas_SOURCE` and embedded at build time (the mechanism `web/portal.*` uses today, `CMakeLists.txt:61-68`
**[V]**), its extension from `web/canvas/`, and the provider routes. The viewer's `index.html` loads `fixtures/demo.js` and fixed script tags **[V]**: the shell
needs an entry page a host can compose.

### 3.4 Pages with controls: "new project" and the running run

The daemon has `workflowSubmit`, `workflowStatus`, `workflowPlan`, `workflowCancel`, `requestRaise`, `requestAnswer`, and per job `cancel` and `resume`
(`src/daemon.cpp:78-142`) **[V]**. There is no pause. The old portal exposes two of these. What `sub0squad do` prepares on the client before it submits (planning
questions, engine profiles, checks) must run behind the new-project command without a second copy in the page; how much that is, is **[U]** and is the first
thing the controls slice reads.

| Class | Commands | Guard |
|---|---|---|
| read | none are commands: the provider's reads | loopback |
| answer | raise a requirement or question; answer a request | token and same origin, as today |
| steer | cancel a run or job; supply a plan | the same, plus a confirmation naming what stops |
| spend | new project; resume; retry with guidance | the same, plus a confirmation that shows the engine profile, call limits and **whether prompts leave the machine**; off-machine needs its own explicit tick per run (unified 11.2); the preflight (11.4) runs first and a refusal names the holder |
| never | start, stop or retune a model server; anything that runs a command line from the page | not offered. The shared engine rule stands |

* **The shell draws the confirmation and the form** from the command's schema and class; an extension cannot replace it.
* **Two-way and visible:** a clarifying question raised by a new project is a request item shown on the page that raised it. Every accepted or refused command is
  journalled with its actor and becomes an item on the canvas (B5's `control` layer; the journal alone until then).
* **The daemon is down:** pages show the last recorded state, commands are disabled and say why (as the old page does for the inbox).
* **This ends "the portal is read-only".** That is an owner decision (section 11, 1).
* **Trust:** extension script runs with the page's token, so only first-party scripts served by the provider load. Generated sites stay on their own origin with
  no network, as now.

### 3.5 The Engines panel

The panel is a Squad page that draws the **neutral snapshot** (every field optional, "not reported" never zero). A new inference option is a new telemetry
adapter in C++ behind that snapshot (unified 11.3), with **no page change**. A server-specific section (llama.cpp's slot table) is a decorator keyed by what the
snapshot says it has. Engine telemetry is a live feed: it never enters the document; the per-call `bench` items (12.3) are the durable figures.

## 4. Following a focus

### 4.1 Two records, never mixed

| | **Activity** (what happened) | **Presence** (where someone is now) |
|---|---|---|
| who | agents, the harness, a person's actions that change something | a live viewer or editor; an agent's turn still streaming |
| kept | durable, in the log; replays | ephemeral with a time to live, **never in the durable log** ([VIEWS.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/VIEWS.md) section 7, R-PIN-13) |
| follow on an archived run | yes | no: there is nothing to replay, and the viewer says so |

### 4.2 What the activity record must hold

One new event kind in Sub0Canvas's own envelope, `activity.touch@1` (envelope unchanged; a reader that does not know it keeps it verbatim **[V]**):

| Field | Meaning | Why following needs it |
|---|---|---|
| envelope `writer` | `{namespace: <home>/<run>, writer: <part>/a<attempt>[/<section>]}`; a person: `person/<name>` | unique per concurrent producer, so the contract's rising-lamport rule holds |
| envelope `subject` | the first target's block id, else its path | existing filters work on it |
| `actor` | `{kind: agent, person or harness, id, role}` | "follow the tester", "follow me" |
| `session` | the Sub0Canvas session id, or the producer's stable equivalent | "follow this session" |
| `part`, `attempt`, `section`, `call` | where in the delegation tree | following a **part** survives retries and new sessions |
| `verb` | `shown` (the open blocks of the fold given unasked), `read`, `edit`, `refused`, `outline`, `check`, `raise`, `answer`, `command` | filters; a read is a focus as much as an edit |
| `targets[]` | `{document, path, revision, textId, blockId, from, to}`, or `{item: <key>}` | **the text the subject saw**: replay shows that revision, not today's. A read of a project file not on the canvas has no revision, so `textId` (the content id) names the text |
| `outcome`, `because` | served, committed, refused with the reason; the item that prompted it | shown beside the focus; links to the request or issue |

* **Written by the harness, never by a model**, at the point the harness already serves a read, applies or refuses a transaction, or takes a command.
* **Texts and replies are not in it:** it is small; bodies are B5's `control` items by content id (CG11). It is **the first slice of B5**, not a second account:
  B5's control item for a turn links the touches of that turn.
* **Claims are not focus.** A claim is a lease ("may write"); a touch is a fact ("looked at, changed"). "Active now" shows both and says which is which.
* **Presence** is `presence@1 {actor, session, view, target, ttl}` on the unpinned channel only, plus the optional pending patch VIEWS already allows. A person's
  presence is off by default (section 11, 5).

**Order, said honestly.** `time` is for display and orders nothing **[V]**. Within one log, position orders. Live, across producers, the provider's feed assigns
positions as events reach it. On replay, merge order `(lamport, writer)` is used; the daemon seeds a job's lamport from its journal head, so cause precedes
effect, but **two concurrent lanes have no true interleaving**, and the viewer shows them as lanes rather than claim one.

### 4.3 The viewer's states

A **follow selector** is data: any of `{run, part (and its subtree), role, session, actor, verbs}`; empty means anything. "Latest" is the empty selector.

| State | The view moves? | Leaves it by |
|---|---|---|
| **following** *(selector)* | to the newest matching touch: its document, text revision, block and lines | any navigation, selection or scroll by the reader -> held; pin; unfollow |
| **held** | no. A chip shows "following X: n new", with what they were | **resume** -> following the same selector (jumps to its newest) |
| **pinned** *(position)* | no: nothing it shows changes; "n changes since" on request (`since`, brief form) | unpin -> free at the tip, showing the delta since the pin |
| **free** | no: it reads the tip and marks what changed without moving | follow (any selector) |

* **Return to latest** is one action: follow with the empty selector. **Unfollow** goes to free.
* **Active now** lists each live subject with its current focus, verb and age; picking one follows it. Finished subjects stay listed for replay.
* **Several subjects at once** (a fork's sections): following one never jumps to another. Under the empty selector or a broad one, the view holds a focus for a
  minimum dwell (view policy, data) and reports "skipped n", so it does not flicker between lanes.
* **Replay** of a finished run is following through a scrubbed position: play, step by touch, step by turn.
* **In the URL:** `follow=part:dev-fs` or `pin=<position>`, beside the existing turn, file and block, so a link reproduces a view (this takes over CG10).
* **A follow moves only the panes it was asked to move.** Typed text, open folds and the tree stay (R-AUTH-12). This needs keyed patching of the code and
  inspector panes: with today's full re-render, follow would be unusable on a large run **[I]**.

## 5. The task graph: a specialised view of a layer

### 5.1 Data first

The graph draws the `orchestration` layer and nothing else it invents: one item per node (key `squad/orchestration/<run>/<part>`), its **state** the item's state,
containment as `partOf` links, dependencies as `blocks` links, and persona, attempts, tokens, ceiling and the last failure in the item's `data`. The oversight
nodes of unified 12.2 (architect, part owners, composition checks, QA, the arbitrator's marks) are there because they are parts. The journal stays the truth for job
state. **If something should be on the graph and is not in the layer, the fix is in the producer** (this is how "every activity is visible" stays testable).

### 5.2 The extension point

**Level 1, data only: a view spec** (`view-spec-1`), enough for most extensions:

```json
{ "id": "squad.workGraph@1", "layer": "orchestration", "renderer": "graph@1",
  "contain": { "link": "partOf" }, "edges": [ { "link": "blocks", "direction": "target-first" } ],
  "title": "title", "lines": ["data.persona", "state", "data.attempts"],
  "badges": [ { "field": "data.deficiencies", "tone": "warn", "when": "nonzero" } ],
  "reads": ["requests", "deficiencies", "control"], "commands": ["squad.request.answer", "squad.run.cancel"] }
```

**Level 2, code: a renderer or a decorator**, registered by an extension's script when a spec cannot express it. A renderer gets a container and a **host
object**: bounded reads of the layers its manifest declares (items, links, backlinks, link health, resolved anchors), the selection, focus events, the shell's
DOM helper and colour tokens, `navigate`, `invoke(command)`, and live-feed subscription. It patches by item key.

Sub0Canvas ships two renderers, `list@1` (today's cards) and `graph@1` (the old portal's compound layered layout, moved and made generic: placement from
structure alone). Two, so the seam is proved; any layer with `partOf` or `blocks` links can use the graph.

### 5.3 What an extension may and may not do

| May | May not |
|---|---|
| choose shapes, grouping, layout and which fields show | change the document except through a declared command |
| join declared layers through links and anchors | fetch from the network, or read a layer it did not declare |
| add decorations from item data or a live feed | show telemetry as if it were the document: live marks are visibly live and absent from a replay |
| offer declared commands where they apply | draw its own confirmation, follow control or connection state, or hide the shell's |
| filter and collapse | drop silently: hidden, collapsed, orphaned and broken counts are always shown |
| derive a figure and label it derived | invent or override an item's state, or keep facts that cannot be rebuilt from the document and the view state |
| | move nodes because a status changed (layout follows structure; the old graph's good rule **[V]** `portal.js:112-113`) |
| | render item or model text as HTML, or run anything a document carries |
| | go past the view budget: windowed or collapsed, with what is left out counted |

With first-party script on one origin these are a **contract checked by tests**, not a sandbox. Loading anyone else's extension would need isolation and is not
designed (section 11, 6).

## 6. Links between layers

### 6.1 What links are today [V]

* **Item to code is an anchor** (a block id, or path and line); code to item is the reverse of anchors. A `SourceAnchor` (path, revision, quote, context, block)
  survives change through the resolver. A block id means something **only in the document that issued it** (`anchor.hpp`).
* **Item to item is a `Link {kind, key}`** on the item that states it, with open kinds and a reverse index.
* `Store::link` checks that the **source** exists, **not the target** (`lib/src/store.cpp:842`). Items are never deleted (done or dropped).
* A link records **no version of its target**, so "the target changed since" cannot be asked.
* Links are separate events from `item.put`, and `putLayer` reconciles items, not links: **a re-derived layer keeps links it no longer means** unless the
  producer unlinks each.
* `orphaned` is derived, never stored (`isOrphaned`); nothing comparable exists for links.

### 6.2 Where the graph lives: the options

| | A. One store for everything | B. The graph in its own partition | C. No stored links: the view joins by names and the journal | **D. One logical durable store per run; partitions by identity space and lifetime** |
|---|---|---|---|---|
| backlinks and inboxes across graph, plan, requests | yes | no: only within a partition | no | yes |
| one position to read coherently | yes | a position per partition, to be reconciled | none | one for durable layers; one per code document |
| broken link detection | simple | only with both loaded; "missing" and "not loaded" look alike | impossible to tell from a naming change | simple for items; declared for cross-document references |
| size and retention (control, bench, reasoning) | grows without bound; one rebuild covers all | the graph stays small | cheap, wrong | heavy bodies by content id; temporary scopes dropped by rule |
| per-attempt code identity | **false**: attempt block ids are not one space | right | hidden | right, and explicit |
| fits "the canvas is the one working surface" | yes | splits it | no (it is what the old portal does) | yes |

**Recommendation: D. The graph is not a partition. It is a layer.** Its whole job is to join parts to agreements, requests, deficiencies and checks; a boundary
through those joins costs the backlinks and inboxes that make coherency cheap. What does need separating is separated on its real boundary:

1. **The run's durable store:** `orchestration`, `plan`, requests and review, `deficiencies`, `proposals`, and the headers of `control`, `test`, `bench` and activity.
   One key namespace (`squad/<layer>/<run>/<id>`), one log position.
2. **Lifetime:** large texts by content id with a retention rule (CG11); temporary scopes (CG7), promoted before they are dropped. One writer per log segment
   already gives physical files without logical partitions.
3. **Identity space:** each code document owns its block ids. **Today** every attempt canvas is one. **Target:** one project canvas per run, with attempts as
   views and forks of it (`Session::fork` exists **[V]**), so a part keeps one block id for the run (U3, U4; section 11, 4).
4. **Across documents, never a bare block id.** A durable item points at code with a source anchor (path, revision, quote) and names the document it was made in;
   its block id is used only in that document. Elsewhere the resolver places it, and may answer `moved` or `orphaned`.
5. A view across runs (Home) is a **derived index** over many stores, never a place where truth is written.

### 6.3 Finding stale and broken links

**Record the version.** `item.link@2` carries `seen`: the target's content stamp the linker read, which is the target's `updated` stamp (its latest
`item.put`, **[V]** `store.hpp`), so a state change alone does not make a link stale. **Reconcile links** as layers are reconciled: `putLinks(source, kinds,
targets)` states what should exist and unlinks the rest.

**Health is derived, never stored:**

| Health | Meaning |
|---|---|
| ok | the target exists, and is at the version seen |
| stale | the target's content changed after the link was made or last confirmed |
| retired | the target is dropped, or every anchor of it is orphaned |
| missing | no such item in the store the link belongs to |
| elsewhere | the target is in a document not loaded, or outside the snapshot's scope: **not** broken, and shown as not checked |
| not visible | hidden by a private tag: reported without its content (R-BB-10) |
| unversioned | the link records no `seen`: existence checked only |

Anchors report the resolver's own three (resolved, moved, orphaned).

* **What each kind demands is data** (`link-policy-1`): which layers may be at each end, whether the target must exist, whether staleness matters, whether the
  kind must be acyclic (`blocks`, `partOf`), and what is required (every requirement has a part that `implements` it).
* **When it is checked:** on a target's change, from the reverse index (cost: its backlinks, not the store); on every snapshot and in the viewer (badges, a
  **broken links** list); and for a whole saved run in `run coverage` (unified 12.3), which fails on a missing or required link on every fixture rung.
* **Who acts:** Sub0Canvas reports; it has no rules engine. Squad's reconcile (unified 3.7) refreshes `seen` when nobody depends on the difference, and raises a
  deficiency to the agreement's author when a dependant does.
* **Reading coherently:** every pane answers at one position (`query-1`'s `at`). With a code document beside the run store, the view holds one position for each,
  shows both, and computes health "as of" that pair.

## 7. What Sub0Canvas must gain

Each is a Sub0Canvas change under its own rules, made there first. Sizes are as unified section 13 (small: Haiku-class; medium: Sonnet-class; large: split before
delegating). **FD1, FD2, FD4 and FD7 replace CG8, CG9 and CG10** (live follow: FD2 and FD4; generic layers: FD7; deep links: FD1 and FD4); CG1 to CG7 and CG11
stand.

| # | Work item | Size | Test seen failing first | Slice |
|---|---|---|---|---|
| FD1 | **Shell:** a composable entry page, a router over the URL, mountable panes instead of one global state on fixed ids, and keyed patching of the code and inspector panes | large | a host page mounts the shell without `fixtures/demo.js`; an update leaves scroll, folds and typed text where they were | F1 |
| FD2 | **Provider seam:** a static provider (folder, bundle, `file://`) and an HTTP one: manifest, documents, changes since a position; connection state | medium | a fixture provider appends a snapshot and an event after load and the page shows them without reload | F1 |
| FD3 | **`activity.touch@1`:** the kind's payload writer and reader with conformance vectors (C++), the JS reduction to "focus per subject", the selector | medium | the vectors round-trip; a two-lane fixture gives each lane its own newest focus | F1 |
| FD4 | **Follow:** the states of 4.3, active now, dwell policy, the URL form | medium | following lane A, an event of lane B moves nothing; a click holds and counts; a pin changes nothing as events arrive | F1 |
| FD5 | **Extension registry:** `extension-1`; page, panel and decorator contributions; a fixture extension in Sub0Canvas; a check that the shell names no consumer | medium | the fixture's page and panel appear with it and are absent without it | F1 (pages), F3 (the rest) |
| FD6 | **Commands:** schema and class, the shell's forms and confirmations, the envelope, structured refusals | medium | a `spend` command cannot be sent without the shell's confirmation | F2 (`answer`), F4 |
| FD7 | **Layers in full:** state, tags, links and data on layer items in the **one projection** (snapshot and `query-1`; a format change under "one current account", not a second reader of `store`); a backlinks operation; any layer drawn from its `layerMeta` | medium | a bundle with a `deficiencies` layer shows state and links; today the viewer shows neither | F3 |
| FD8 | **Views of layers:** `view-spec-1`, the renderer registry, `list@1`, `graph@1`, the host object, budgets | large | one orchestration fixture draws as a list and as a graph; a status change moves no node; an unknown renderer falls back and says so | F3 |
| FD9 | **Link health:** `item.link@2` with `seen`, `putLinks`, `link-policy-1`, the derived health, the report | medium | after the target's `item.put` the link reads stale; a state change leaves it ok; a target outside scope reads elsewhere, not missing; replay equals live | F3 |
| FD10 | **People:** a writer and actor filter in `SubscriptionQuery` (or VIEWS.md corrected), the first `PresenceProvider`, `presence@1` with its time to live | medium | an inbox selects one actor's events; presence expires and never reaches the log | F5 |

## 8. What stays in Squad

The daemon, the journal, scheduling, the ladder and policy; every command's execution, authorisation and preflight; harnesses and gates; engine telemetry
adapters; the work registry and evidence adapters; generated-site serving; **producing the layers and activity**; and the extension itself (pages, specs,
decorators, command schemas). Squad's work items:

| # | Work item |
|---|---|
| SQ1 | a `layered-doc-1` snapshot at **every** canvas commit, in the canvas and fork executors (today: failing verdicts of the canvas executor only) |
| SQ2 | `activity.touch@1` at the points where reads are served and transactions applied or refused, to a per-attempt Sub0Canvas log (the file the backbone's B3 step 2 will own; one account, not a side format) |
| SQ3 | the provider routes and the served shell; `web/canvas/` with the Squad extension |
| SQ4 | the Run page: inbox, `answer` commands, node detail, jobs, deliverables; then Home, Evidence, Engines |
| SQ5 | the `orchestration` layer written by the daemon (backbone B4 step 3), with its links |
| SQ6 | `spend` and `steer` commands over the daemon, with what `do` prepares moved behind them |
| SQ7 | delete `web/portal.*`, the page and its routes, `tests/portal_page_test.js`; keep and extend the server tests (loopback, path checks, origins, tokens) |

## 9. Phases (forward only)

| Phase | Delivers | Needs | Deletes |
|---|---|---|---|
| **F1 follow a worker** (the first slice) | FD1 to FD4, FD5's pages; SQ1 to SQ3 with one read-only Runs page | nothing in U3 or B3 | the old Canvas tab |
| **F2 the run lives in the Canvas** | SQ4, FD6 for `answer` | F1; GW9 for Engines | the rest of the old portal (SQ7) |
| **F3 layers, graph, links** | FD7 to FD9, FD5's rest; SQ5; the graph and its decorators | F1; SQ5 brought ahead of B3 (section 11, 3) | |
| **F4 controls** | FD6's rest, SQ6: New project, cancel, resume | F2; U1's preflight and engine profiles; section 11, 1 | |
| **F5 the whole record** | `control`, `test`, `bench` (B5) with touches linked to them; transcripts and planning as views; deficiencies and proposals (U5); people and presence (FD10); windowed `query-1` | B3, U5, B5 | the side files B5 lists |

**F1, testable with no model.** F1a, Sub0Canvas alone: a hand-written fixture of one run with two concurrent lanes (snapshots and touches, appended while the
page is open) and a fixture extension. F1b, Squad: a scripted engine drives the fork through the real daemon. Done means, each seen failing first:

1. The fork run writes a snapshot at every commit, and a touch for every served read and every applied or refused transaction. *(Today: no snapshot at all.)*
2. The provider serves it; the shell opens it from a Runs page the Squad extension contributes. *(Today: no route.)*
3. Following one section, the view goes to each of its reads and edits **at the text it saw**, across files, and never to the other section's.
4. A click holds; "n new" counts; resume jumps; a pin stays byte-for-byte still while events arrive; return to latest follows either lane.
5. A reload of the URL restores the follow or the pin; the finished run replays the same sequence from disk with the server stopped (a bundle).
6. Without the extension, the same bundle opens in the plain viewer.

**The old portal's end.** No parity checklist gates it. Its Canvas tab goes in F1 and the page in F2; a need F2 has not carried yet is served by the CLI
(`sub0squad status`, `project answer`) until its page lands. Archived runs in old shapes are not converted.

**What this supersedes or re-aims:**

| Was | Now |
|---|---|
| unified 12.1: the portal keeps overview, inbox, engines and archive and **links into** the viewer | the viewer is the shell and those are Squad's pages in it |
| GW15: open one finished attempt in the served viewer, replacing the old one | F1: the same replacement, with the shell served and follow in place of a single attempt |
| unified 14, U5 deletes the old canvas viewer; 16 holds the switch until CG8 to CG10 | F1 and F2, with FD items replacing CG8 to CG10 |
| GW9: "the portal shows not reported" | the snapshot, floor and adapter stand; the display is the Engines page. Nothing is added to the old panel |
| [portal-access.md](portal-access.md): the portal joins in three steps (deep links, shell, items) | the first step is skipped. A remote viewer stays a separate, **command-free**, field-allowlisted provider; its brief needs re-basing on this seam |
| backbone B4: "the portal and the viewer read" orchestration | one reader, the shell |

U0 to U2 and backbone phase 2's open evidence are unaffected and keep their order. SQ1 and SQ2 touch `src/canvas_agent.cpp` and `src/fork.cpp`, which other work
is changing: start after it lands and rebase.

## 10. Risks

| Risk | Guard |
|---|---|
| the shell turns into a framework before it shows anything | F1 builds only pages and follow; panels, specs and commands each wait for their first real use, and each seam gets two implementations |
| a rewrite leaves the owner with no working view | F1 and F2 are small and ordered; the CLI covers the gap; the old page is deleted only as its replacement lands |
| controls widen what a local web page can do (spend, send prompts off the machine) | loopback, token, origin, command classes, shell-drawn confirmations, off-machine per run, no engine lifecycle, no command lines; a security review before F4 |
| following is unusable because the page re-renders everything, or large runs breach the viewer's budgets | FD1's keyed patching is in F1; budgets measured by Sub0Canvas's K0 on a followed fixture; windowing in F5, sooner if measured |
| activity records grow, or cost the worker time | no texts in them; one per harness action; size measured on a recorded run in F1; no prompt changes |
| the viewer implies an order or a presence it does not know | lanes, not a made-up interleave; presence never replayed; "elsewhere" and "not checked" are said |
| a second truth appears beside the journal | the journal stays the truth for job state; the layer carries ids that join them, and `run coverage` compares |
| one run store grows too large | bodies by content id, retention scopes, one writer per segment; partition later **only** on a measurement, along lifetime |
| Sub0Canvas absorbs Squad's concerns | the name check and the fixture extension, both in Sub0Canvas's tests |

## 11. Decisions only the owner can make

| # | Decision | Recommendation |
|---|---|---|
| 1 | May the Canvas **control** runs (start, resume, cancel), ending the read-only portal? | Yes, on loopback, with the classes and guards of 3.4; no engine lifecycle; off-machine confirmed per run. Answering stays as today meanwhile |
| 2 | When the old portal goes, and whether a gap is acceptable | Canvas tab in F1, the whole page in F2, no side-by-side; the CLI covers what is not carried yet |
| 3 | Order: start F1 now beside U0 to U2, and bring the daemon's orchestration layer (B4 step 3) ahead of B3 so the graph is not missing until after the store phases | Yes to both: the layer only needs the library's store, which is built; the scheduler subscription (B4 step 4) stays after B3 |
| 4 | One code identity space per run (a project canvas with attempts as views) or one document per attempt for good | One per run as the target, with U3 and U4; per-attempt until then, with 6.2's rule for crossing documents |
| 5 | May a person's live position be published for others to follow? | Off by default, switched on per session, local only, never logged, never sent to a remote viewer |
| 6 | May anyone but Squad load an extension into a shell that holds a command token? | No for now: first-party only; third-party extensions need an isolation design first |

## Done means

The owner has settled section 11; the FD items are in Sub0Canvas's backlog (a change made there); F1's six checks pass with scripted agents only; and the design
is moved into the documents that own each part, with this brief given its Outcome.

## Environment and constraints

The standing rules of [../STATUS.md](../STATUS.md) sections 6 and 7 and Sub0Canvas's `AGENTS.md`. Ask before downloads, installs or credentials; agents start no
engine or real-model run and never touch the shared engine; new capability off by default in Squad; deterministic output; Sub0Canvas changes are made there first;
both repositories are public.
