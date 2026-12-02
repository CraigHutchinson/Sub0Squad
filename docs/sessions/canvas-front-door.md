# Follow-up session: the Canvas is the front door (Squad as views, pages and controls inside Sub0Canvas)

Status: open (2026-12-01). **Part of the next milestone, the Canvas backbone ([canvas-backbone-adoption.md](canvas-backbone-adoption.md)): the viewer as the backbone of the portal view** (owner, 2026-12-01). Nothing here is built. The owner has answered
decision 8 of section 11; decisions 1 to 7 are open, and the plan is carried on their recommendations until then. Written by a Claude Sonnet 5.5 session (the task asked for Opus),
then reviewed by a Claude Opus subagent and revised by the same Sonnet session; the revision has had no second review. Backlog and the owner's words:
[the Canvas is the front door](../BACKLOG.md#the-canvas-is-the-front-door-squad-injects-its-views-and-controls-owner-2026-12-01). It fits into
[unified-workflow.md](unified-workflow.md) and the backbone plan ([canvas-backbone-adoption.md](canvas-backbone-adoption.md)), and **supersedes** them where
section 9 says so. Sub0Canvas links are to its `main`; its sources were read at `8a13068`, this repository's at `a5b89ce` (up to `425494b` none of the cited
source files changed).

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
| **view** | a presentation of one or more layers: a data **view spec** read by a **renderer** | renderers: Sub0Canvas; an extension's own only at a later level (3.1) |
| **extension** | a named set of contributions to the shell, **as data**: pages, panels, view specs, commands, live feeds | Squad's lives in this repository |
| **shell** | the viewer: navigation, URL state, documents, code and layer panes, selection, **follow**, confirmations, connection state | Sub0Canvas; it knows nothing of Squad |
| **provider** | what stands behind a shell: serves documents, a change feed, live telemetry and commands | Squad's server; a static bundle is the other one |

```
 Sub0Canvas shell (static files, no build, no dependencies)
   |- generic: code, blocks, history, list, graph and table renderers, follow, links, command forms
   |- extension "squad" (data): Home, New project, Run, Engines, Evidence pages; inbox panel; graph spec; command list
   |
   `- provider seam:  manifest | documents (snapshot bundle now, query-1 later) | changes since a frontier | state | live feed | commands
          |- static: a folder or bundle, file://, no commands                              (exists in part today)
          `- Squad:  loopback HTTP in `sub0squad`; reads run homes; commands go to the daemon, which stays the only owner of job state
```

The choices that follow from it:

* **Focus following** needs a record the system does not keep today: who touched what, at which text (section 4).
* **The task graph** is the `orchestration` layer drawn by a generic `graph@1` renderer from a data spec. Squad's badges, live marks and commands are in
  that spec (section 5).
* **Extensions are data only** through the controls phase: no extension script runs in a shell that can send commands (3.1).
* **Links** get no partition of their own for the graph. The graph is a layer in the project's one logical store, as Sub0Canvas already decided (logical per
  project by a read-time merge); partitions follow **identity space and lifetime**, never layer. Link health is derived, and a link records which content of its
  target it was made against (section 6).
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
| run summary (state, items, tokens, work ratio, rework, rates) | KPI row | none | **Run** page header, from the provider's state until `orchestration` and `bench` items carry it |
| request, requirements, inbox, answers, decisions | Intent card; the two POSTs | items with state, links and `review-1` commands in the library and CLI; not in the viewer | request and decision items in layers; an inbox **panel**; commands |
| planning | its own card over `planner.json` and `planner/` files | none | the `plan` layer and the planner's activity (U3, B5). No port of the card |
| work graph | layered compound layout from the plan alone (`portal.js:111-208`), planning node, live line, model badge, divide/rewrite/integrate marks, waiting-for-answer mark | no graph | `graph@1` (generic, takes over the layout) + Squad's view spec (section 5) |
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

An extension is a manifest (`extension-1`) and the data it names. **It carries no script** through F4. A page is a composition of the shell's generic renderers
(list, graph, table, key and value header, a form drawn from a command schema). This keeps the command token away from any code but the shell's, makes most
of 5.3 true by construction, and follows the recorded rule that view definitions are data.

| Contribution | Says (data) | Squad's first set |
|---|---|---|
| **page** | id, title, nav place, route, scope (workspace, run, part), the views it composes | Home, New project, Run, Engines, Evidence |
| **panel** | dock slot, the scope it shows in, the view it holds | inbox, active now, jobs, deliverables |
| **view spec** | a layer or a provider state read, a renderer id, the field, link, badge and live-mark mapping (5.2) | the work graph; the tables |
| **command** | id, input schema, class (3.4), what it applies to | `squad.request.raise`, `squad.request.answer`, then more |
| **live feed** | a name and schema of telemetry that is **not** the document | engine snapshot, running job progress |

**Code is a later level:** a renderer or decorator in script, admitted only for a real need that a spec cannot express, and only after an isolation design
(section 11, 6). **Rules.** A document names a renderer or spec id and **never carries code or markup**. An unknown id falls back to `list@1` and says so.
Sub0Canvas's shell code (`src/`, `index.html`) holds no Squad name, a repository check (its docs and mock consumer name Squad by design); it proves the seam
with its own **fixture extension**. With no provider the shell opens a folder from `file://`, as now. The page stays on loopback and fetches nothing from the
network.

**Where the contracts live is open until settled with Fabric:** Sub0Canvas's backlog already gives the viewer shell integration to Fabric W7 (view definitions
as data, work items as items), its MODULES.md names a viewer-shell panel contract, and shared contracts are Sub0Fabric's. `extension-1`, `view-spec-1` and the
provider seam must not become a second definition: FD5 and FD8a start by settling this (section 12).

### 3.2 The provider seam

| Operation | Answers | First implementation | Later |
|---|---|---|---|
| manifest | provider name, extensions, documents, the commands it will accept now | Squad | |
| documents | the runs and their code documents, by opaque id | snapshot files | `query-1` (`QueryServer::handle` over the store), with the page's windowing (Sub0Canvas V1a) |
| changes | events after a **frontier**, and "this document has a newer snapshot" | long poll | server-sent events (Fabric W4's transport) |
| state | a typed read of what is not yet a layer: runs, jobs, daemon status; shown as the provider's state, not the document | Squad, from F1 | removed as each becomes a layer (SQ5, F5) |
| live | one named feed's latest value | poll, as today's `/api/live` | |
| command | one request in, with a request id; a result or a structured refusal | Squad | |

**A position is a frontier.** The merged store has no single position: a position belongs to one segment, and merge order `(lamport, writer)` re-sorts when
another writer's event arrives late (`event.hpp`, `store.hpp`) **[V]**. So every cursor, pin and "as of" in this design is a `frontier-1` (the highest lamport
seen per writer, `frontier.hpp` **[V]**), never a number the server assigns on arrival, which a restart or a bundle would not reproduce. `query-1`'s `events`
pages by position today **[V]**; paging by frontier is already planned in Sub0Canvas (E7) and the live HTTP provider needs it. `changes` also applies the
hidden-tag filter: today's `events` writes every store event verbatim, private ones included (`lib/src/query.cpp:612-616`) **[V]**, so it is not served as is.

Requests and replies use the **shared request envelope** (Sub0Fabric `CONTRACTS.md` section 7, as `query-1` and `review-1` do **[V]**); this design defines no
second one.

### 3.3 Where it is served

`sub0squad` serves the shell's files, taken from the Sub0Canvas sources the build resolves (`Sub0Canvas_SOURCE_DIR`; a local checkout is one override) and
embedded at build time (the mechanism `web/portal.*` uses today, `CMakeLists.txt:61-68` **[V]**), its extension from `web/canvas/`, and the provider routes. The
viewer's `index.html` loads `fixtures/demo.js` and fixed script tags **[V]**: the shell needs an entry page a host can compose.

**Today's server cannot be the provider as it is [V]:** it accepts and answers one connection at a time (`src/portal.cpp:108-127`), so one held long poll or
stream would block every other request. Sub0Canvas places this HTTP and event-stream code in Sub0Fabric `transport` (W4). SQ0 either builds on that or makes
Squad's server concurrent until it lands (section 12).

### 3.4 Pages with controls: "new project" and the running run

The daemon has `workflowSubmit`, `workflowStatus`, `workflowPlan`, `workflowCancel`, `requestRaise`, `requestAnswer`, and per job `cancel` and `resume`
(`src/daemon.cpp:78-142`) **[V]**. There is no pause and no "retry with guidance" command. The old portal exposes two of these. `sub0squad do` does triage, reads
its flags and resolves the sandbox directory on the client before it submits (`src/cli_project.cpp`, `cmdDo`) **[V]**; that must move behind the new-project
command, not be written again in the page.

**Today's guard is not enough for a page that can spend [V]:** only the two POSTs check `Origin` and `Host` (an absent `Origin` passes); no GET route checks
`Host`; and `GET /` serves the page with the command token written into it (`src/portal.cpp:137-173`). So a DNS-rebinding page can read transcripts, files and
search results, and any local process that can connect can take the token and post as the portal's user. The new provider requires:

* **`Host` on an allowlist on every route**, and an exact, non-empty `Origin` on every command.
* **A token on every read and command**, as Sub0Canvas's authoring design already asks for its bridge. It is **never** served by an unauthenticated request: a
  CLI verb (`sub0squad open`) puts it in the launch URL's fragment; the shell keeps it in memory or session storage. **No cookies** (the generated site's port
  is the same site to a browser, and its pages are model-written).
* **A content security policy on the shell:** scripts and connections from itself only, no inline script.
* **No filesystem path in any command schema:** the provider chooses the sandbox.
* **A request id on every command**, so a retried submit does not run twice.
* **The guarantees that matter are enforced by the server:** the command classes, the per-run off-machine consent (stored with the run) and a rate limit. The
  page's confirmations are for the person, not the security boundary.

| Class | Commands | Guard, beyond the above |
|---|---|---|
| read | none are commands: the provider's reads | |
| answer | raise a requirement or question; answer a request | |
| steer | cancel a run or job; supply a plan | a confirmation naming what stops |
| spend | new project; resume | a confirmation that shows the engine profile, call limits and **whether prompts leave the machine**; off-machine needs its own explicit tick per run (unified 11.2); the preflight (11.4) runs first and a refusal names the holder |
| never | start, stop or retune a model server; anything that runs a command line from the page | not offered. The shared engine rule stands |

* **The shell draws the confirmation and the form** from the command's schema and class.
* **Two-way and visible:** a clarifying question raised by a new project is a request item shown on the page that raised it. Every accepted or refused command is
  journalled with its actor and becomes an item on the canvas (B5's `control` layer; the journal alone until then). The daemon records an answer's actor as the
  literal `user` today (`src/daemon_governance.cpp:148`) **[V]**; the provider must pass an identity (4.2).
* **The daemon is down:** pages show the last recorded state, commands are disabled and say why (as the old page does for the inbox).
* **This ends "the portal is read-only".** That is an owner decision (section 11, 1).
* Generated sites stay on their own origin with no network, as now.

### 3.5 The Engines panel

The panel is a Squad page that draws the **neutral snapshot** (every field optional, "not reported" never zero). A new inference option is a new telemetry
adapter in C++ behind that snapshot (unified 11.3), with **no page change**. A server-specific section (llama.cpp's slot table) is an optional section of the
snapshot that the page's spec shows as a generic table when present. Engine telemetry is a live feed: it never enters the document; the per-call `bench` items
(12.3) are the durable figures.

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
| envelope `writer` | `{namespace: <home>/<run>, writer: <part>/a<attempt>}`: **one per attempt process**, the one writer of its segment | the store's rules: one writer per log, and its lamport rises across every store it writes (Fabric W2) **[V]** |
| envelope `subject` | the first target's block id, else its path or item key | identifies what was touched; standing queries can select a touch **only by kind** today (their block and path filters match item placements, `lib/src/inbox.cpp:438-449` **[V]**), so FD3's selector reads the targets |
| `actor` | `{kind: agent, person or harness, id, role}` | "follow the tester" |
| `conversation` | `{part, attempt, section}`: what Squad can follow as a **session**. It has no Sub0Canvas session today; where one exists, its id is recorded too (`session`) | "follow this session" |
| `part`, `attempt`, `section`, `call` | where in the delegation tree | following a **part** survives retries and new conversations |
| `verb` | `shown` (the fold given unasked, **with its open blocks**), `read`, `edit`, `refused`, `outline`, `check`, `raise`, `answer`, `command` | filters; a read is a focus as much as an edit |
| `targets[]` | `{document, path, revision, textId, blockId, from, to}`, or `{item: <key>}` | **the text the subject saw**: replay shows that revision, not today's, with the recorded blocks open. A read of a project file not on the canvas has no revision, so `textId` (the content id) names the text |
| `outcome`, `because` | served, committed, refused with the reason; the item that prompted it | shown beside the focus; links to the request or issue |

* **An agent's touches are written by the harness, never by a model**, at the point the harness already serves a read, applies or refuses a transaction, or
  takes a command.
* **Texts and replies are not in it:** it is small; bodies are B5's `control` items by content id (CG11). It is **the first slice of B5**, not a second account:
  B5's control item for a turn links the touches of that turn.
* **Claims are one source of presence, not focus.** Sub0Canvas derives presence from claims (`observe` while viewing, `write` while editing, BACKBONE.md)
  **[V]**; that stays. A claim says who may write or is watching; a touch says what was looked at or changed. "Active now" shows both and says which is which.
* **Presence** adds a position to that: `presence@1 {actor, session, view, target, ttl}` on the unpinned channel only, plus the optional pending patch VIEWS
  already allows. A person's presence is off by default (section 11, 5).

**Following a person.** Agents' touches do not cover people. A person's live position is presence, so **following a user is live only and arrives in F5** (FD10);
until then only agents and the harness can be followed, and an answer or command a person gave appears as their touch. Replaying where a person **looked** needs
touches the provider writes as they navigate, which is a recording of their reading: it is not designed in unless the owner asks (section 11, 7). A person is
`person/<name>`: a name configured for the provider, defaulting to the operating system user. A saved view of theirs (`view.put@1`, `view.hpp` **[V]**) records
its scope and pin, not where they are looking.

**Order, said honestly.** `time` is for display and orders nothing **[V]**.

* **Within one attempt** there is a total order: one writer, one segment. Forked sections already commit under one lock onto one canvas (`src/fork.cpp`) **[V]**,
  so their commits are ordered; the section is a field, not a writer.
* **A resumed attempt continues its segment:** it reads the tail and goes on above its last lamport. Restarting the counter would repeat `(writer, lamport)` pairs,
  which the store silently ignores **[V]**.
* **Across attempts** merge order `(lamport, writer)` is causal only if clocks receive: Squad has no lamport today **[V]**, so the daemon must raise its clock to
  the largest lamport of each finished job before it seeds a job that depends on it. **Two concurrent lanes have no true interleaving**, and the viewer shows them
  as lanes rather than claim one.

**Where the reduction runs.** Sub0Canvas's rule is one implementation of the store's rules, in C++, with the viewer a renderer **[V]** (AUTHORING.md). So order,
the fold and link health are computed there and projected; the viewer's own logic is the follow state machine over the projected touches.

### 4.4 The reply still being written (owner, 2026-12-01)

> The problem is not visible on the portal - the reply only appears after the copleted plan. Only address if a simple fix - this will be reworked int eh canvas
> backbone - so consider how that integrates with the viewer extension also

**What was seen [V].** While the planner wrote, the old portal's "watch live" opened an empty file. The model was thinking: the engine streams that as
`reasoning_content`, the workers write both channels to `live.txt`, and the planner wrote the answer only. The planner's transcript is also written only when
it ends, so there was nothing for the portal to append the stream to. Both are simple to mend in the old portal; the rest belongs here.

**What the viewer needs.** A model call is visible from the moment it is sent, whoever makes it:

* **One writer.** Every model call (planner, architect, tester, developer, fork section, arbitrator) streams through **one sink in the harness**. No role
  writes its own live file. A new role is visible with no further work, which is what the case above lacked.
* **It is a live feed, not the document**, and it is presence (4.1: "an agent's turn still streaming"), never in the durable log. Its key is `{run, part,
  attempt, section, call}`. It carries: the state (sent and waiting, thinking, answering, ended), the two channels kept apart, and the counts and limit.
* **"Latest value" (3.2) is not enough for it.** A text that grows is read as **appends from an offset**, so a reader that joins late or reconnects gets what it
  missed without fetching the whole reply each time. A reader that falls too far behind is told what was cut, never shown a gap as if it were whole.
* **When the call ends** the feed ends and the durable record takes over: the `control` item for the turn (B5) holds the reply and the thinking by content id,
  and the `activity.touch` records say what it saw and changed. The page moves from the stream to the record by the same key, without losing its place.
* **It can be followed before any document exists.** Planning is the first and longest call of a run, with no item, snapshot or code document yet. So the
  planning part is a subject like any other (4.2), "active now" lists it from its first token, and following it opens the stream.
* **In the extension it is data** (3.1): the Squad manifest declares the feed and where it shows (the Run page, and the "active now" panel); the shell draws it
  with one generic **text stream** renderer (channels, follow the end, hold when the reader scrolls). The renderer names no squad idea, so it is Sub0Canvas's
  (FD2 carries the feed; the renderer is part of F1, which cannot show a worker working without it).
* **Visibility and privacy.** The hidden-tag rules (FD12) and the loopback token apply to the feed as to any read; a remote viewer gets none of it by default.

### 4.3 The viewer's states

A **follow selector** is data: any of `{run, part, role, conversation or session, actor, verbs}`; empty means anything. "Latest" is the empty selector. A part
includes its subtree once `partOf` links exist (F3); before that it matches exactly.

| State | The view moves? | Leaves it by |
|---|---|---|
| **following** *(selector)* | to the newest matching touch: its document, text revision, block and lines | any navigation, selection or scroll by the reader -> held; pin; unfollow |
| **held** | no. A chip shows "following X: n new", with what they were | **resume** -> following the same selector (jumps to its newest) |
| **pinned** *(frontier)* | no: nothing it shows changes, even when a late event arrives; "n changes since" on request (`since`, brief form) | unpin -> free at the tip, showing the delta since the pin |
| **free** | no: it reads the tip and marks what changed without moving | follow (any selector) |

* **Return to latest** is one action: follow with the empty selector. **Unfollow** goes to free.
* **Active now** lists each live subject with its current focus, verb and age; picking one follows it. Finished subjects stay listed for replay.
* **Several subjects at once** (a fork's sections): following one never jumps to another. Under the empty selector or a broad one, the view holds a focus for a
  minimum dwell (view policy, data) and reports "skipped n", so it does not flicker between lanes.
* **Replay** of a finished run is following through a scrubbed frontier: play, step by touch, step by turn. Across concurrent lanes the scrub moves each lane.
* **In the URL:** `follow=part:dev-fs` or `pin=<frontier>` (its text form, encoded), beside the existing turn, file and block, so a link reproduces a view (this
  takes over CG10).
* **A follow moves only the panes it was asked to move.** Typed text, open folds and the tree stay (R-AUTH-12). This needs keyed patching of the code and
  inspector panes: with today's full re-render, follow would be unusable on a large run **[I]**.

## 5. The task graph: a specialised view of a layer

### 5.1 Data first

The graph draws the `orchestration` layer and nothing else it invents: one item per node (key `squad/orchestration/<run>/<part>`), its **state** the item's state,
containment as `partOf` links, dependencies as `blocks` links, and persona, attempts, tokens, ceiling and the last failure in the item's `data` (which does not
make links to the node stale, 6.3). The oversight
nodes of unified 12.2 (architect, part owners, composition checks, QA, the arbitrator's marks) are there because they are parts. The journal stays the truth for job
state. **If something should be on the graph and is not in the layer, the fix is in the producer** (this is how "every activity is visible" stays testable).

### 5.2 The extension point

**A view spec is data** (`view-spec-1`), and it is the whole extension point through F4:

```json
{ "id": "squad.workGraph@1", "layer": "orchestration", "renderer": "graph@1",
  "contain": { "link": "partOf" }, "edges": [ { "link": "blocks", "direction": "target-first" } ],
  "title": "title", "lines": ["data.persona", "state", "data.attempts"],
  "badges": [ { "field": "data.deficiencies", "tone": "warn", "when": "nonzero" } ],
  "reads": ["requests", "deficiencies", "control"], "commands": ["squad.request.answer", "squad.run.cancel"] }
```

A spec may also bind a **live mark** (a named feed, matched to a node by key, shown as visibly live). Sub0Canvas ships the renderers: `list@1` (today's cards),
`graph@1` (the old portal's compound layered layout, moved and made generic: placement from structure alone) and a table. Two or more renderers of one spec
prove the seam; any layer with `partOf` or `blocks` links can use the graph. A renderer written by an extension is the **later level** of 3.1.

### 5.3 What an extension may and may not do

| May (in data) | May not | Held by |
|---|---|---|
| choose a renderer, grouping and which fields show | change the document except through a declared command | no script; the server's command classes |
| join declared layers through links and anchors | read a layer it did not declare, or fetch from the network | the shell's reads; the content security policy |
| bind badges and live marks to item data or a feed | show telemetry as if it were the document: live marks are visibly live and absent from a replay | the shell draws them |
| offer declared commands where they apply | draw its own confirmation, follow control or connection state, or hide the shell's | no script |
| filter and collapse | drop silently: hidden, collapsed, orphaned and broken counts are always shown | renderer tests |
| derive a figure the spec language names, labelled derived | invent or override an item's state, or keep facts that cannot be rebuilt from the data and the view state | renderer tests: a replay renders as live did |
| | move nodes because a status changed (layout follows structure; the old graph's good rule **[V]** `portal.js:112-113`) | renderer tests |
| | have item or model text rendered as HTML | the shell builds the DOM |
| | go past the view budget: windowed or collapsed, with what is left out counted | renderer budgets |

If script is admitted later, code in the shell's own realm cannot be held to this table by contract: it could read the token and call the provider itself. That
is why it needs isolation first (section 11, 6).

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

| | A. One physical store for everything | B. The graph in its own store | C. No stored links: the view joins by names and the journal | **D. One logical store per project, a merge of per-writer segments; partitions by identity space and lifetime** |
|---|---|---|---|---|
| backlinks and inboxes across graph, plan, requests | yes | only if merged with the others again, which undoes the split | no | yes |
| reading coherently | one log position | a frontier per store, to be reconciled | none | one frontier over the merged segments; one per code document |
| broken link detection | simple | only with both loaded; "missing" and "not loaded" look alike | impossible to tell from a naming change | simple for items; declared for cross-document references |
| size and retention (control, bench, reasoning) | grows without bound; one rebuild covers all | the graph stays small | cheap, wrong | heavy bodies by content id; temporary scopes dropped by rule |
| per-attempt code identity | **false**: attempt block ids are not one space | right | hidden | right, and explicit |
| fits "the canvas is the one working surface" | yes | splits it | no (it is what the old portal does) | yes |

**Recommendation: D. The graph is not a partition. It is a layer.** Its whole job is to join parts to agreements, requests, deficiencies and checks; a boundary
through those joins costs the backlinks and inboxes that make coherency cheap. What does need separating is separated on its real boundary:

1. **The durable store is logical per project**, by a read-time merge of per-writer segments across homes, never a move of data: Sub0Canvas's recorded decision
   (DECISIONS.md, the store in Sub0Squad) **[V]**. It holds `orchestration`, `plan`, requests and review, `deficiencies`, `proposals`, and the headers of
   `control`, `test`, `bench` and activity. **Segments are physical; links cross them freely.** A **run is a scope in it** (keys `squad/<layer>/<run>/<id>`, the
   writer namespace), which is what a page loads.
2. **Lifetime:** large texts by content id with a retention rule (CG11); temporary scopes (CG7), promoted before they are dropped. One writer per log segment
   already gives physical files without logical partitions.
3. **Identity space:** each code document owns its block ids. **Today** every attempt canvas is one. **Target:** one project canvas per run, with attempts as
   views and forks of it (`Session::fork` exists **[V]**), so a part keeps one block id for the run (U3, U4; section 11, 4).
4. **Across documents, never a bare block id.** A durable item points at code with a source anchor (path, revision, quote) and names the document it was made in;
   its block id is used only in that document. Elsewhere the resolver places it, and may answer `moved` or `orphaned`.
5. A view across projects (Home) is a **derived index** over many stores, never a place where truth is written. The provider process does the read-time merge
   and serves it; it writes only through commands.
6. An item in the store carries the layer `Anchor` (block id, path, line), which names no document or revision (`layer.hpp`) **[V]**: rule 4 needs a store and
   format change (FD11).

### 6.3 Finding stale and broken links

**Record what was seen.** `item.link@2` carries `seen`: a content id, computed by the store, over the fields of the target that `link-policy-1` names for that
link kind (by default title, detail and anchors). The target's `updated` stamp would not do: it changes on every `item.put`, a change of `data` alone included
(`lib/src/store.cpp:197-211`) **[V]**, so every link to a working graph node would read stale. Re-stating a link must be able to move `seen`: today
`Store::link` returns false for a link already stated **[V]**, so FD9 defines that a restatement with a new `seen` is an event. **Reconcile links** as layers
are reconciled: `putLinks(source, kinds, targets)` states what should exist and unlinks the rest.

**Health is derived, never stored:**

| Health | Meaning |
|---|---|
| ok | the target exists, and the named fields are as seen |
| stale | a named field changed after the link was made or last confirmed |
| retired | the target is dropped, or every anchor of it is orphaned |
| missing | no such item in the store the link belongs to |
| elsewhere | the target is in a document not loaded, or not in this export's or reader's scope: **not** broken, and shown as not checked. A private target reads the same: saying it was withheld would reveal that it exists (R-BB-10) |
| unversioned | the link records no `seen`: existence checked only |

Anchors report the resolver's own three (resolved, moved, orphaned).

* **What each kind demands is data** (`link-policy-1`): which layers may be at each end, whether the target must exist, whether staleness matters, whether the
  kind must be acyclic (`blocks`, `partOf`), and what is required (every requirement has a part that `implements` it).
* **When it is checked:** on a target's change, from the reverse index (cost: its backlinks, not the store); on every snapshot and in the viewer (badges, a
  **broken links** list); and for a whole saved run in `run coverage` (unified 12.3), which fails on a missing or required link on every fixture rung.
* **Who acts:** Sub0Canvas reports; it has no rules engine. Squad's reconcile (unified 3.7) refreshes `seen` when nobody depends on the difference, and raises a
  deficiency to the agreement's author when a dependant does.
* **Reading coherently:** every pane answers at one frontier. With a code document beside the store, the view holds one for each, shows both, and health is
  computed "as of" that pair.

## 7. What Sub0Canvas must gain

Each is a Sub0Canvas change under its own rules, made there first. **Their status is tracked in Sub0Canvas's [front door brief](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/sessions/canvas-front-door.md),
which is current if the two lists differ.** Sizes are as unified section 13 (small: Haiku-class; medium: Sonnet-class; large: split before
delegating). **FD2, FD4 and FD7 replace CG8 and CG9** (live follow: FD2 and FD4; generic layers: FD7), and **CG10, deep links, stays open as FD13**; CG1 to CG7 and CG11
stand. FD1a and FD1b are the page work of Sub0Canvas's V1a pulled forward, which its backlog must say.

| # | Work item | Size | Test seen failing first | Slice |
|---|---|---|---|---|
| FD1a | **Mountable shell:** a composable entry page, a router over the URL, panes mounted into a host instead of one global state on fixed ids | medium | a host page mounts the shell without `fixtures/demo.js` | F1 |
| FD1b | **Keyed patching** of the code and inspector panes | medium | an update leaves scroll, folds and typed text where they were | F1 |
| FD2 | **Provider seam:** a static provider (an opened folder; today's filter, `src/view.js:110`, drops every other file **[V]**, and `?bundle=` needs a served page) and an HTTP one: manifest, documents, changes after a frontier, state, connection state. A snapshot sequence that is not `turn-N` alone (a turn is one model call, and its snapshot is rewritten within it) | medium | a fixture provider appends a snapshot and an event after load and the page shows them without reload | F1 |
| FD3 | **`activity.touch@1`:** the kind's writer and reader with conformance vectors, the projection of touches per subject (C++), the selector over targets | medium | the vectors round-trip; a two-lane fixture gives each lane its own newest focus | F1 |
| FD4 | **Follow:** the states of 4.3, active now, dwell policy, the URL form with a frontier | medium | following lane A, an event of lane B moves nothing; a click holds and counts; a late event changes nothing under a pin | F1 |
| FD5 | **Extension registry:** `extension-1` as data: pages and panels composed of shell renderers; a fixture extension; the shell-code name check. Starts by settling the contract's home with Fabric (3.1) | medium | the fixture's page and panel appear with it and are absent without it | F1 |
| E7 | (already in Sub0Canvas's backlog) `events` over the store paged by frontier | as there | as there: a late event shifts no page | F1 |
| FD12 | **Hidden tags apply to `events`** and to anything the changes operation serves | small | a private item's put appears in no reply to a reader whose policy hides it | F1 |
| FD6 | **Commands:** schema and class, the shell's forms and confirmations, request ids, the envelope, structured refusals | medium | a `spend` command cannot be sent without the shell's confirmation | F2 (`answer`), F4 |
| FD7 | **Layers in full:** state, tags, links and data on layer items in the **one projection** (snapshot and `query-1`; a format change under "one current account", not a second reader of `store`); a backlinks operation; any layer drawn from its `layerMeta` | medium | a bundle with a `deficiencies` layer shows state and links; today the viewer shows neither | F2 |
| FD11 | **A store item's anchor can name its document and carry a source anchor** (6.2, 4) | medium | an item anchored in one attempt's document resolves, or reads orphaned, in another; never to a block that only shares the id | F3 |
| FD8a | **`view-spec-1`**, the renderer registry, `list@1` and the table, budgets | medium | one fixture draws by spec; an unknown renderer falls back and says so | F2 |
| FD8b | **`graph@1`** with badges and live marks | medium | one orchestration fixture draws as a list and as a graph; a status change moves no node | F3 |
| FD9 | **Link health:** `item.link@2` with `seen`, restatement, `putLinks`, `link-policy-1`, the derived health in C++, the report | medium | a change of a named field reads stale; a change of `data` or state leaves it ok; a target outside scope reads elsewhere, not missing; replay equals live | F3 |
| FD13 | **Deep links for sharing context** (was CG10; MOCK_SQUAD.md 7 item 6): a documented, stable link to a document, turn, block, layer item or frontier that **any** tool, message or document can carry, and that says what it cannot resolve. It builds on FD1a's router and FD4's URL form | small | a link made outside the viewer opens the named block and item; one whose target is gone says so and opens nothing else in its place | after F1; gates no phase |
| FD10 | **People:** a writer and actor filter in `SubscriptionQuery` (or VIEWS.md corrected), the first `PresenceProvider`, `presence@1` with its time to live | medium | an inbox selects one actor's events; presence expires and never reaches the log | F5 |

## 8. What stays in Squad

The daemon, the journal, scheduling, the ladder and policy; every command's execution, authorisation and preflight; harnesses and gates; engine telemetry
adapters; the work registry and evidence adapters; generated-site serving; **producing the layers and activity**; and the extension itself (pages, specs,
command schemas). Squad's work items. Squad links only the library's core today (no `Store`, no `Log`) **[V]**; the file log is Sub0Canvas's `app/` layer.

| # | Work item |
|---|---|
| SQ0 | the provider's server: concurrent, with 3.4's `Host`, token, `Origin` and policy rules, each with a test; `sub0squad open` |
| SQ1 | a `layered-doc-1` snapshot at **every** canvas commit, written atomically (the write today ignores its result, `src/canvas_agent.cpp:460`; whether it is atomic is **[U]**). The canvas executor: small. The fork executor has no block index at all **[V]**, so it needs its identity first: medium |
| SQ2 | `activity.touch@1` where reads are served and transactions applied or refused, to a per-attempt Sub0Canvas log in the layout the backbone's store phase will own (F1 **pulls that part of B3 forward**, with the library's `app/` log); the writer, resume and clock rules of 4.2 |
| SQ3 | the provider routes and the served shell; `web/canvas/` with the Squad extension |
| SQ4 | the pages: Run (inbox and `answer` commands, node detail, jobs, deliverables), Home, Evidence, Engines |
| SQ5 | the `orchestration` layer written by the daemon (backbone B4 step 3), with its links |
| SQ6 | `spend` and `steer` commands over the daemon, with what `do` prepares moved behind them |
| SQ7 | delete `web/portal.*`, the page and its routes, `tests/portal_page_test.js`; keep and extend the server tests (loopback, path checks, origins, tokens) |

## 9. Phases (forward only)

| Phase | Delivers | Needs | Deletes |
|---|---|---|---|
| **F1 follow a worker** (the first slice) | FD1a to FD5, E7, FD12; SQ0 to SQ3 with one read-only Runs page | the per-attempt log part of B3; nothing in U3 | the old Canvas tab |
| **F2 the run lives in the Canvas** | SQ4: Run, Home, Evidence, Engines; FD6 for `answer`; FD7, FD8a | F1; GW9 for Engines | the rest of the old portal (SQ7), once all four pages are in |
| **F3 graph and links** | FD8b, FD9, FD11; SQ5; the work graph | F2; SQ5 brought ahead of the rest of B3 (section 11, 3) | |
| **F4 controls** | FD6's rest, SQ6: New project, cancel, resume; a security review first | F2; U1's preflight and engine profiles; section 11, 1 | |
| **F5 the whole record** | `control`, `test`, `bench` (B5) with touches linked to them; transcripts and planning as views; deficiencies and proposals (U5); people and presence (FD10); windowed `query-1` | B3, U5, B5 | the side files B5 lists |

**FD13 (deep links)** sits outside the phase gates: it is kept open for sharing context in other work, reprioritised behind the shell, and provisionally follows
F1, whose URL forms it builds on. The owner set no place for it beyond that it is not dropped.

Between F2 and F3 there is no work graph: the old page goes with F2, and the Run page lists the parts. If that gap is not acceptable, SQ5 and FD8b move into F2
(section 11, 2).

**F1, testable with no model.** F1a, Sub0Canvas alone: a hand-written fixture of one run with two concurrent lanes (snapshots and touches, appended while the
page is open) and a fixture extension. F1b, Squad: scripted engines drive, through the real daemon, one workflow with **a canvas-executor item and a forked
item**. The two are needed because **forked sections cannot read yet** (a READ in a forked reply is refused, `src/fork.cpp:725-726`; unified GW18) **[V]**: reads
are followed in the canvas item, concurrent lanes in the fork. Done means, each seen failing first:

1. Both executors write a snapshot at every commit; there is a touch for every served read (canvas) and every applied or refused transaction (both).
   *(Today: no snapshot for a clean or forked attempt.)*
2. The provider serves it; the shell opens it from a Runs page the Squad extension contributes. *(Today: no route.)*
3. Following the canvas item, the view goes to each of its reads and edits **at the text it saw**, across files. Following one forked section, it goes to that
   section's edits and refusals and never to another's.
4. A click holds; "n new" counts; resume jumps; a pin stays byte-for-byte still while events arrive, late ones included; return to latest follows either lane.
5. A reload of the URL, after a provider restart too, restores the follow or the pin; the finished run replays the same sequence from its opened folder with no
   server.
6. Without the extension, the same folder opens in the plain viewer.
7. The provider refuses a request with a foreign `Host` or no token, and serves the token to nobody who lacks it.

**The old portal's end.** No parity checklist gates it. Its Canvas tab goes in F1 and the page in F2, after its pages have homes: the CLI covers status and
answers (`sub0squad status`, `project answer`) but has **no** cross-home work overview and no engine view (both exist only in the portal **[V]**), so Home,
Evidence and Engines are part of F2, not after it. Archived runs in old shapes are not converted.

**What this supersedes or re-aims:**

| Was | Now |
|---|---|
| unified 12.1: the portal keeps overview, inbox, engines and archive and **links into** the viewer | the viewer is the shell and those are Squad's pages in it |
| GW15: open one finished attempt in the served viewer, replacing the old one | F1: the same replacement, with the shell served and follow in place of a single attempt |
| unified 14, U5 deletes the old canvas viewer; 16 holds the switch until CG8 to CG10 | F1 and F2, with FD items in place of CG8 and CG9; CG10 (FD13) does not hold the switch |
| GW9: "the portal shows not reported" | the snapshot, floor and adapter stand; the display is the Engines page. Nothing is added to the old panel |
| [portal-access.md](portal-access.md): the portal joins in three steps (deep links, shell, items) | deep links no longer come first and are not dropped (FD13). A remote viewer stays a separate, **command-free**, field-allowlisted provider; its brief needs re-basing on this seam |
| backbone B4: "the portal and the viewer read" orchestration | one reader, the shell |
| Sub0Canvas D8: portal integration in that order: deep links, then the shell, then work items | the shell comes first; **deep links are kept open and reprioritised** (FD13), as the owner decided (section 11, 8). Recorded in Sub0Canvas's DECISIONS |

U0 to U2 and backbone phase 2's open evidence are unaffected and keep their order. SQ1 and SQ2 touch `src/canvas_agent.cpp` and `src/fork.cpp`, which other work
is changing: start after it lands and rebase.

## 10. Risks

| Risk | Guard |
|---|---|
| the shell turns into a framework before it shows anything | F1 builds only pages, panels and follow; specs and commands wait for their first real use, and each seam gets two implementations |
| a rewrite leaves the owner with no working view | the old page is deleted only when its four replacement pages are in; the graph gap between F2 and F3 is put to the owner |
| controls widen what a local web page can do (spend, send prompts off the machine) | 3.4's server rules from F1, command classes, off-machine consent per run, no extension script, no engine lifecycle, no command lines or paths; a security review before F4 |
| F2 is large (four pages and layers in full) | each page lands on its own; only the deletion waits for the last |
| following is unusable because the page re-renders everything, or large runs breach the viewer's budgets | FD1b's keyed patching is in F1; budgets measured by Sub0Canvas's K0 on a followed fixture; windowing in F5, sooner if measured |
| activity records grow, or cost the worker time | no texts in them; one per harness action; size measured on a recorded run in F1; no prompt changes |
| the viewer implies an order or a presence it does not know | lanes, not a made-up interleave; presence never replayed; "elsewhere" and "not checked" are said |
| a second truth appears beside the journal | the journal stays the truth for job state; the layer carries ids that join them, and `run coverage` compares |
| the project store grows too large | bodies by content id, retention scopes, one writer per segment, loads scoped to a run; partition later **only** on a measurement, along lifetime |
| Sub0Canvas absorbs Squad's concerns | the name check and the fixture extension, both in Sub0Canvas's tests |

## 11. Decisions only the owner can make

| # | Decision | Recommendation |
|---|---|---|
| 1 | May the Canvas **control** runs (start, resume, cancel), ending the read-only portal? | Yes, on loopback, with the classes and server rules of 3.4; no engine lifecycle; off-machine confirmed per run. Answering stays as today meanwhile |
| 2 | When the old portal goes, and which gaps are acceptable | Canvas tab in F1; the whole page at the end of F2, when Run, Home, Evidence and Engines are in; no side-by-side. Accept no work graph until F3 |
| 3 | Order: start F1 now beside U0 to U2; pull forward the per-attempt log part of B3 for F1, and the daemon's orchestration layer (B4 step 3) ahead of the rest of B3 | Yes: both need only the library's store and its file log, which are built; the scheduler subscription (B4 step 4) stays after B3 |
| 4 | One code identity space per run (a project canvas with attempts as views) or one document per attempt for good | One per run as the target, with U3 and U4; per-attempt until then, with 6.2's rule for crossing documents |
| 5 | May a person's live position be published for others to follow? (Following a user needs it.) | Off by default, switched on per session, local only, never logged, never sent to a remote viewer |
| 6 | May script from an extension, Squad's included, ever run in a shell that holds a command token? | Not through F4: extensions are data. Later only with an isolation design; third parties not before then |
| 7 | May where a person **looked** be recorded, so that it can be replayed? | No. Their answers and commands are recorded; their reading is not |
| 8 | Sub0Canvas's recorded portal order (D8) puts deep links first | **Decided (owner, 2026-12-01):** "keep this open as deep links for sharing context is of value for other work, so its not dropped, just reprioritised" (FD13). The store-per-project decision is kept |

**Answered (owner, 2026-12-02); where an answer differs from the recommendation, the answer is the plan:**

| # | Answer |
|---|---|
| 1 | Yes, on loopback. Also: a panel for setting up a new project, iterating on the prompt with a scoping agent session worker (new work, not yet in the phases) |
| 2 | The old portal is replaced in F1 (not the recommendation): Run, Home, Evidence and Engines are missing until F2 |
| 3 | Yes: start F1 now |
| 4 | One identity space per run is the target; per attempt until then |
| 5 | On by default, local (not the recommendation); still never logged or sent to a remote viewer |
| 6 | Squad's own extension may run script in the shell (not the recommendation); other extensions stay data. Accepted for development convenience (owner, later the same day). Later: isolation and security so third-party and user extensions can run script, and ideally the harness workflow extending itself with agent-written tools (Sub0Canvas backlog item 21) |
| 7 | No |

## 12. Technical choices to settle early

Not the owner's to make unless they want them. Under Sub0Canvas's rule not to stop at an open question, each is taken provisionally and recorded in its
DECISIONS.md section 9 when the work starts.

| Question | Provisional choice | What settles it |
|---|---|---|
| Where `extension-1`, `view-spec-1` and the provider seam are defined | Sub0Canvas, offered to Fabric as W7's content; no Squad copy | agreeing it against Fabric W7 and the MODULES.md panel contract, before FD5 |
| The provider's server: Fabric W4 or Squad's own | Squad's server made concurrent (SQ0), replaced by W4's transport when that is built | W4's schedule when SQ0 starts |
| Presence derived from claims, and `presence@1` | claims stay; `presence@1` only adds a position | FD10's design against BACKBONE.md and AUTHORING.md V5 |

## Done means

The owner has settled decisions 1 to 7 of section 11; the FD items are in Sub0Canvas's backlog ([its brief](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/sessions/canvas-front-door.md)); F1's seven checks pass with scripted agents only; and the design
is moved into the documents that own each part, with this brief given its Outcome.

## Environment and constraints

The standing rules of [../STATUS.md](../STATUS.md) sections 6 and 7 and Sub0Canvas's `AGENTS.md`. Ask before downloads, installs or credentials; agents start no
engine or real-model run and never touch the shared engine; new capability off by default in Squad; deterministic output; Sub0Canvas changes are made there first;
both repositories are public.

## 13. What the answers change, not yet carried into the sections above (Opus review, 2026-12-02)
Where sections 1 to 12 disagree with this list, the list holds.
* **Squad script runs in the shell** (answer 6), so "extensions are data only", "serves the token to nobody" (check 7) and the controls risk row no longer hold as
  written. F1 adds: run artefacts and generated pages are served from a **separate origin with no token**; the shell's content security policy allows only the
  build's own extension files; the extension loader says how first-party script is named.
* **The old portal goes in F1** (answer 2), not F2. Until F2 the inbox is answered from the command line (and an infrastructure pause makes that matter); `up`
  must start the new provider; the engine and host sampler and `/api/orchestration` need a new home before the deletion.
* **A new-project panel** (answer 1) has no phase yet; it spends model calls from the viewer.
