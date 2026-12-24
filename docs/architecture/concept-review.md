# Concept model: design review

Status: **review only, no code changed** (queue item 1 of [backlog.md](../core/backlog.md), 2026-12-16). Opus-class review of the owner's proposed
concept model: the containment tree, the three axes, node types as kit data, kit-owned processes and the term table, ahead of queue
item 2 (`concepts.md` and the node-types increment). `discipline` is the settled name for the domain way of authoring or reviewing a node
type; this review checks it for clashes and does not reopen it. Positions marked **(provisional)** follow "Automate with best judgement"
([status.md](../core/status.md#5-standing-rules)); section 10 lists what must be the owner's. Counts are whole-word, case-insensitive `grep -ow`
occurrences at `main` `f67a7e0`, as code (`src/`, `include/`) / tests / docs / registry, unless a row says otherwise.

## 0. Verdict

The model is **right in its spine and needs five corrections before it is written down as `concepts.md`**. The spine (one node loop at
every depth, the root node is the workflow, a pass is one way through the six stages, a job is one supervised process) is already what the
code does ([loop-core.md](loop-core.md)), so the tree names what exists rather than inventing it. The three axes are the right cut. What is
wrong is mostly where things are *stored* versus where they are *scoped*, one rename that would merge two different things (stance is not a
discipline), and the coupling between kits and processes, which as proposed would let domain words leak into the one domain-free part.

The five changes recommended (each argued below):

1. **The tree is a tree of scopes, not of stores.** Journal, ledger, run store, engine health and the inbox are installation stores; a
   workflow, node and pass *see* a projection of them. Add **run** under job (a job's executions), put **campaign** beside project, and keep
   **session** out of the tree (section 2).
2. **A node type sits over the derived work kind; it never restates it.** Work kind stays derived from files (step 9's guard); the type adds
   what files cannot say (discipline, instruments, review disciplines) and is checked against the files, never believed over them. A plan may
   omit types: the kit's default type per work kind applies (section 3).
3. **Split `stance`; do not rename it.** Today's `stance` (`baseline | specialist | closed`) is an experiment arm about the worker's
   *standing* (E1), not a domain text. The discipline replaces the work-kind word and role sentence inside it; the arm keeps its own name
   (section 5).
4. **Processes stay global and domain-free; a kit nominates them.** A kit names a default and the processes it offers; a process never
   names a node type, a kit or a discipline. Kit-shipped process files are allowed only in the same `process-2` format, namespaced, over the
   closed tool registry (section 4).
5. **The "who" axis is an actor: role, discipline and engine. The executor is a "how".** `author.executor` already lives in the process;
   moving it to "who" would put a turn mechanism beside a persona. And **project** becomes a real, minimal entity with an id, which forces
   the CLI's `project` verbs (which act on workflows) to be renamed (section 2, section 6).

## 1. The proposal, restated

Top-down: **installation** (daemon, model servers, registry of kits, processes, prompts, fixtures) > **project** (long-lived: request,
idea register on a canvas layer, history, product) > **workflow** (one run of a process against the project: node tree, ledger, budgets,
kit snapshot) > **node** (root node = workflow; children = plan items; contract with revisions) > **pass** (attempt-N) > **job** (author,
gate, reviewer). Axes: **kit** (what), **process** (how), **executor with a discipline** (who). Node types are kit data with `author:` and
`review:` disciplines; review is a role in every loop and becomes a node with a **subject** when large; kits own processes and triage
picks the kit's default; `<workflow>/project/` becomes `product/`.

## 2. The containment tree (question 1)

### 2.1 Corrected tree

```
installation          one daemon and state dir: registry (kits, processes, prompts, fixtures, mends), engines and their health,
│                     journal, job store, ledger, run store, inbox (the owner's view of open requests)
├── project           long-lived owner intent: id, request history, remembered answers, idea register (canvas layer), product pointer
│   └── workflow      one run of one process against the project: spec (process copy + hash, kit snapshot + hashes, budget envelope,
│       │             engines and routes), plan (the flat projection of the node tree), requests, decisions, product/
│       └── node      root "" (the workflow's own loop), then plan nodes by dotted id; contract with revisions; type; work kind (derived)
│           └── pass  pass N: one way through frame, shape, critique, decide (, delegate, integrate); records scope, review, decision
│               └── job   one supervised process: spec, actor (role:discipline:engine), result; journaled
│                   └── run   one execution of a job (runDir(id, run)); a lost run is re-run, a retry is a new run
└── campaign          a set of workflows run for measurement (proving, shootout, scenario matrix); beside projects, never inside one
```

Outside the tree, by design: **session** (a working sitting of the owner or an agent, and the `session` executor's name: see section 6),
**canvas** (the Sub0Canvas document store every level writes into: a surface, not a level).

### 2.2 What is missing or misplaced

| Thing | Proposed level | Recommended | Why (evidence) |
|---|---|---|---|
| Ledger | workflow | **workflow store** (`bench` layer), summed across workflows | `bench` items (`ledger-1`) in each workflow's run store (`readStoreLedger`; there is no ledger file); records carry `workflow, item, attempt, run`. Budgets read a projection (`WorkflowSettings::ledger`, loop-core 5.9). Cross-workflow totals (installation spend, engine use) are the sum over the workflows' stores (`project status`). |
| Journal | absent | **installation store** | `<state>/journal/`; every workflow and job record is in it; state is derived from it. It is the durability boundary and must be named. |
| Engine health | absent | **installation** | Already placed there by the [legacy audit](legacy-audit.md) (P8): cooldowns are shared by every workflow. |
| Inbox and requests | absent | **request**: workflow record scoped to a node; **inbox**: installation view | Requests are journaled per workflow with a node scope; the inbox groups them across workflows for the owner. |
| Limitations | absent | **root node of a workflow** (plan-level) | `PlanLimitation` is declared by the planner on the plan and raises requests (GW22). |
| Remembered answers | absent | **project** | Today `<state>/project-answers.json`, one per state dir: installation-wide despite its name. Owner decision 6 chose that scope before a project existed; with projects it moves to the project. |
| Request | project | **both**: the project keeps the request history; a workflow keeps the request text it ran from | The workflow's copy is the one its plan and acceptance clauses (`R1` ...) trace to; the project's is the owner's evolving intent. |
| Plan vs contract | node | **plan** is the workflow's flat projection of the tree (`plan.json`); **contract** is one node's part of it, revised | loop-core B1. The tree is not stored twice. |
| Snapshot | workflow | **workflow**, and widened to processes and discipline texts | Kits are snapshotted into `<workflow>/kits/`; the process is copied into the spec. Discipline texts must be too (section 5), or a re-run cannot be reproduced. |
| Product | project | **workflow output**; the project holds a pointer to its accepted product | Each workflow writes `<workflow>/project/` today. The next workflow on a project starts from the pointer as `given` files. |
| Idea register | project | **project**, written by nodes of its workflows | iterative-workflow section 8: open entries outlive a run. Not built (increment B). |
| Run | absent | **under job** | `RuntimePaths::runDir(id, run)`, `LedgerRecord::run`: a job has runs. Without the level, "run" keeps meaning four things (section 6). |
| Campaign | absent | **beside project** | `portal_work` keys `(project, campaign)`; `scripts/campaign.py`. A campaign compares workflows across projects; it must not be a project. |
| Session | absent | **outside the tree** | 68/37/127 (`session`), 18/14/158 (`sessions`): executor name, briefs, shim session leader, hosted-run permission scope. None is a level of work. |
| Pass vs attempt | "attempt-N" | **pass** everywhere, including paths | B2 kept `attempt-N` to avoid churn; the node rename (`items/` to `nodes/`) touches every same reader, so the churn is paid once (section 7). |

**Is the tree complete?** With the rows above, yes for increment B's needs. One open seam: the **root node's second pass** (re-planning the
whole set from below, loop-core 2.3 item 2) is a pass of the root, so it needs no new level, only `budget.passes.root > 1`.

## 3. Node types (question 2)

### 3.1 Replace, extend or sit beside work kinds?

**Extend, by sitting over them.** The four work kinds (`tests`, `code`, `mixed`, `compose`) are *derived* from a node's files and children
(`workOf`); step 9 deleted the stated `persona` because a stated value could disagree with the files. A node type must not repeat that
mistake, and it does not have to: the type carries what the files cannot say, and constrains what they can.

| Fact | Source of truth | A type may |
|---|---|---|
| Work kind | files and children (`workOf`) | **constrain** it: `work: ["tests"]`. A node whose derived kind is not in the list is refused at plan validation, naming both. Never set it. |
| Discipline (author, review) | the type | declare it |
| Gate instruments and judge numbers | the kit | name a subset of the kit's instruments to run, or tighten judge numbers (`defaultMinTests` up); never loosen, never add a runner |
| Process parameters | the process | narrow through the existing `narrow` keys only (C2: inherit or narrow, never widen) |

So the disagreement problem is closed by construction: there is one source for the work kind, and the type is a check on it, the same shape
as today's plan check "a test file is under `tests/`". **A plan need not name a type**: the kit declares a default type per work kind, so a
planner that writes no types gets today's behaviour, and hello world stays byte for byte (P2).

### 3.2 What a kit declares (kit-2, provisional)

```json
"nodeTypes": {
  "module":     {"work": ["code", "mixed"], "author": "web-developer",   "review": ["code-review", "ux"],
                 "gate": {"minTests": 1}, "narrow": {}},
  "test-suite": {"work": ["tests"],         "author": "web-test-author", "review": ["test-review"]},
  "assembly":   {"work": ["compose"],       "author": "integrator",      "review": ["code-review"]}},
"defaults": {"tests": "test-suite", "code": "module", "mixed": "module", "compose": "assembly"},
"disciplines": "@dir:disciplines",
"processes": {"default": "planned@2", "offers": ["planned@2", "iterative@2"]}
```

A discipline name resolves in the kit's own `disciplines/<name>.md`, then in the domain-free base set `registry/prompts/disciplines/`. A
type's `review` list is ordered: the first is the reviewer's own discipline, the rest are what [iterative-workflow.md](iterative-workflow.md)
section 11 calls **lenses** (a question block in the same review, not another job). This retires "lens" as a separate concept: a lens *is* a
review discipline in a secondary seat. **Domain-free and unchanged:** the work kinds, roles, stages, moves, the acceptance floor, the
test-intent rule, budgets, termination, the predicate language, the journal records.

### 3.3 How gate, judge and test-intent attach

- **Gate:** still the kit's one flow (`kit_gate`), one per pass. The type selects which of the kit's instrument files are in scope and may
  tighten judge numbers; it cannot name a command (ADR 8) or a runner.
- **Judge:** unchanged and pure. The type's tightened numbers enter `JudgeRules` before `JudgeRules::id()` is taken, so the verdict records
  the effective rule set (and the type) and replay stays exact.
- **Test-intent rule:** attaches to the **work kind**, not the type (loop-core 5.7): it judges the tests the node wrote this pass. A type
  cannot switch it off; a kit-wide `testRule` other than `intent` stays refused.

### 3.4 Is TestNode a node type?

**Yes, a type constrained to work kind `tests`** (`test-suite` above), with its own author discipline. It is *not* the review role: a
reviewer judges a pass's output and writes `review-1`; a test author writes test files that another node's gate runs. Writing tests inside a
`mixed` node stays the author's discipline duty. The owner's "tests are a node type" therefore holds without bringing back the tester
persona: the type adds the domain text, the files still decide that the node writes only tests.

### 3.5 Review nodes with a subject, and the stop rule

A review grows into its own node when its work is large (a review that writes probe tests, drives the app, captures screens). Recommended
rules (provisional):

1. A review node has a `subject` (a node id) and **owns no product files**; its derived work kind is a fifth kind, **`review`**, derived from
   the presence of `subject` as `compose` is from children. It writes `review-1` and may write probe tests under its own pass directory,
   which never enter the product.
2. **Stop rule: depth one.** A subject may not be a review node. Disagreement with a review goes to the arbitrator (panel 2, `dispute`),
   never to a review of the review. This bounds the recursion with an existing mechanism.
3. Promotion is a process predicate (`critique.promoteWhen`, over node facts such as `node.complexity` and the estimate), and the review
   node's budget comes from the subject's parent reserve (`reservePercent`), so promotion cannot widen spend.
4. Independence is a fact of the job (B8) and stays so: a review node's author is a reviewer actor; it cannot be the subject's author.

**Build it in increment B**, with the critique rubric it needs, not in the node-types increment.

## 4. Kit-owned processes (question 3)

The owner's axis says a process is domain-free; "a kit owns its processes" pulls the other way. Resolution:

| Question | Recommendation (provisional) |
|---|---|
| Declared | A kit **nominates**: `processes.default` and `processes.offers`, by `name@version`. A kit may also ship process files under `processes/` in its directory, in the plain `process-2` format, with the id `<family>/<kind>/<name>@<v>`. Nothing in the format gains a kit word. |
| Resolved | Owner's `--process` beats the kit's default, which beats the installation default (`standard`). Resolution is recorded in the spec with its reason (`owner`, `kit web/app@1 default`, `installation default`). An owner override outside `offers` is allowed and recorded as such (the owner may run anything installed). |
| Versioned | A process keeps `version`; a kit pins `name@version`. A changed process is a new version; a pinned kit keeps its old one. |
| Snapshotted | Already: the whole process is copied into `workflowSubmitted`. Add its content hash beside the kit hashes, so a run record names both. |
| Triage | Triage picks the root kit (today `TriageResult::projectType`, a kit id), then that kit's default process. A child of another kit runs under the workflow's one process (`child.process: inherit`, the only value in increment A); a child kit's default is not applied inside a tree. |
| Two kits share | By naming the same global process, not by copying it. A shared process lives in `registry/processes/`; a kit-shipped one is the kit's own and namespaced, so two copies can never collide. |
| Node-type compatibility | **Nothing to check, by design:** a process names no node type, a kit names no process step. Executors stay keyed by work kind (`author.executor.code`, `.tests`). If a process ever needs a domain hook, it names a work kind or a role, never a type. |
| Security | A kit-shipped process is data over the closed stage-tool registry: it cannot add a tool, a move or a predicate atom, and its root budget is still capped by the owner's `--budget-*`. Kit processes from outside follow in-house first ([tool-box.md](tool-box.md)). |

Writing a novel or making a 3D asset is then a kit (artefact kinds, node types, disciplines, instruments) plus a process chosen for it,
possibly shipped by the kit. Where such a process needs a root step no tool does (for example a concept-art step), that is a new closed
tool, a code change, as a new runner is (ADR 2, ADR 8).

## 5. Executor and discipline (question 4)

### 5.1 The clash: `stance` is not a discipline

`stanceText(stance, work, shape)` (15 references) renders `registry/prompts/stance/` and mixes three things:

| Part of today's text | What it is | Where it goes |
|---|---|---|
| `baseline`, `specialist`, `closed` frames, push-back, the `CONCERN` syntax | the worker's **standing**: the A/B arm of experiment E1 (`--stance`, recorded in agent metrics) | keeps its own name; recommended **`standing`** (the prompt already says "YOUR STANDING"): `standingText`, `registry/prompts/standing/` |
| `{{who}}` (tester, developer, integrator from `workWord`) and `role-sentence.md` | the **discipline**: who the author is and what its piece is | `disciplineText(discipline, work, shape)`; base texts in `registry/prompts/disciplines/` (`author`, `test-author`, `integrator`, `reviewer`), kit texts override by name |
| shape (`files`, `canvas`, `section`) | executor mechanics | stays a parameter |

Renaming `stance` to `discipline` wholesale would put `baseline | specialist | closed` under the discipline name and leave no word for
the arm. That is the one real problem found with the settled name; the name itself stands. The planner also takes `--stance` (the
specialist planning arm): it moves with standing.

Other uses of "discipline", checked: [project.md](../core/project.md) "any request, any discipline" and "one cycle for every discipline"
mean a field of practice: consistent. [iterative-workflow.md](iterative-workflow.md) section 11 "other disciplines as lenses": consistent once
a lens is a review discipline (section 3.2). Ordinary English uses ("CI discipline" in status.md, "prompt discipline" in experiments.md,
"fresh-build discipline" in project.md, a comment in `planner.cpp`) are harmless but should be reworded in the consistency pass so a grep
for the concept is clean. "Craft" survives only in the metric name "Craft Score" ([metrics.md](../proving/metrics.md)), which is no clash.

### 5.2 Where discipline texts live, and how they meet the rest

- **Kit names, kit holds:** a kit's disciplines are files in the kit directory, so they are inside its content hash and its snapshot
  (`<workflow>/kits/`). The base set is in `registry/prompts/disciplines/`, embedded and covered by the prompt census. No discipline text in
  code.
- **Prompts** ([prompt-sources.md](prompt-sources.md)): a discipline is one more prompt file in the strict Mustache subset, rendered into
  the system block after the work-neutral text (cache-first, [prompts.md](../tooling/prompts.md)). A kit's text cannot use partials outside
  its own directory and the base set (no reach into `worker/` or `standing/`).
- **Prompt composer** ([prompt-composer.md](prompt-composer.md), design only): a discipline is a `static`-stability section of the system
  message, so it never breaks the cached prefix between turns. Nothing in the composer design changes.
- **Engine routes and ladders:** route keys stay roles (`author`, `test-author`, `reviewer` ...). Routing by discipline (`author:web-test`)
  is a later option, not part of the increment: it would multiply ladder rows before anyone has measured that it helps.
- **Executors:** `session`, `canvas` and `fork` are *how* a turn is run, set per work kind by the process (`author.executor`). A discipline is
  orthogonal: every executor renders it. `fork` sections get the discipline's section form (today's `plain-section`/`specialist-section`
  pair already proves the shape).
- **Slot model:** unrelated to disciplines; see the "slot" row of the term table for its name clash.
- **The actor:** `actorOf` today gives `author:<engine>`. It becomes `role:discipline:engine` when a discipline is set
  (`author:web-test-author:qwen3-6`), still derived (B6), so the ledger and the node view show who did what.

## 6. Term table (question 5)

One row per ambiguity. **Use** is the one word; **Retire** names the words to stop using for this concept (the code may keep them only as
proper names, marked). **Disagreement** counts are code / tests / docs / registry.

| Concept | Definition | Level | Use | Retire | Where the code and files still disagree |
|---|---|---|---|---|---|
| Node | a unit of work with a contract, in the tree; the root node is the workflow's own | node | **node** | item, task (for this), work item | `item` 1422/547/114/87, `items` 368/420/85/33, `WorkItem` 154/105/17/0 vs `node` 767/357/388/122. Plan JSON key `items` in 118 plan files (tests/data, fixtures); `items/` path literal lines: 105 src, 831 tests, 40 validation, 10 scripts. `JobSpec::item`, `LedgerRecord::item`. Plus `d.items` meaning *delivered* items in three runners. |
| Request, task | the owner's words; `task` is the planner's restatement field | project, workflow | **request** | task (as a concept) | `task` 232/184/58/27 (`--task`, `${task}`, `plan.task`). Recommend keeping `plan.task` as a field until a later plan format, not churned here. |
| Pass | pass N of a node: one way through its stages | pass | **pass** | attempt | `attempt` 1010/551/123/6, `attempts` 115/30/31; `attempt-N` path literal lines 64 src, 18 include, 189 tests. "pass" also means a passing verdict (527 code): write "pass N" with its number, and "passed"/"passing" for verdicts. |
| Job | one supervised process with a spec; journaled | job | **job** | (none) | `JobSpec::role` holds the job's kind (`agent`, `gate`, `review` ...), its comment still says `planner \| agent \| gate \| integrator`: rename the field `kind` (role is the actor's seat). |
| Run | one execution of a job | run | **run** | run as "a workflow" or "a proving case" | `run` 713/553/436/71. Proving records say "run 8" for a workflow: write **workflow** there, or "campaign run" for a proving case. |
| Stage | one of six loop stages (frame, shape, critique, decide, delegate, integrate) | pass | **stage** | stage as "a root job" | The `stage.NAME.*` predicate reads root **steps** by name (B4, kept for goldens): an honest wart, listed in concepts.md, not renamed. |
| Step | a root step of a process (a job with `when`/`done`); also a numbered build step of a design doc | workflow (root node) | **step** (process); "build step" in design docs | (none) | `step` 210/304/219/23: the design-doc sense dominates docs. Qualify in prose. |
| Move | an entry of the decide stage's ordered list on a failing gate | node (decide) | **move** | ladder (for this), rung (for this) | loop-core calls the move list "the ladder" (sections 0, 9): retire that use; "ladder" is the engine ladder. |
| Process | domain-free data saying how nodes loop (`process-2`) | installation (registry), copied per workflow | **process** | (none) | Kit-shipped processes do not exist yet: no disagreement. |
| Workflow | one run of one process against a project | workflow | **workflow** | project (for this) | The CLI verbs `project submit\|status\|wait\|watch` act on a workflow (`cmdProject`); `wizard.cpp` sets a check named `project` for a workflow. |
| Project | the long-lived owner-level thing: request history, answers, register, product pointer | project | **project** | project as "the built output", "project type", "a workflow" | `project` 204/205/134/51. Five senses today: the CLI verb (a workflow), `<workflow>/project/` (output: 13 src, 25 tests, 26 scripts and validation, 2 web path lines), `TriageResult::projectType` (a kit id), `project-answers.json` (installation-wide), `plan.project` (a short name: the one use that fits). |
| Product | a workflow's built output, `<workflow>/product/` | workflow | **product** | project (for this), deliverable (as a directory) | `product` 0/0/6/0: new word. Runner delivery lists say "Project sources". |
| Campaign | a set of workflows run for measurement | beside project | **campaign** | (none) | `campaign` 7/0/29/0, consistent. |
| Session | a working sitting; also the `session` executor's proper name | outside the tree | **session** for sittings only | session as a level | `session` 68/37/127/18. Executor `session` stays a proper name in code font. |
| Role | the seat a job fills in the loop: author, reviewer, arbitrator, harness (and planner, designer, clarifier at the root) | job (actor) | **role** | persona | `persona` 0/3/59/0: docs only (history in loop-core, iterative-workflow, backlog). |
| Work kind | derived from files: tests, code, mixed, compose (and `review`, proposed) | node | **work kind** | persona, tester/developer/integrator as kinds | `tester` 131/477/115/47, `developer` 75/550/86/51, `integrator` 11/86/21/21: still the printed words (`workWord`, `{{who}}`, kit briefs, tests). `coordinator` 29/10/29/1 for a branch. |
| Node type | kit-declared kind of node over a work kind | node (from kit) | **node type** | TestNode, WorkNode as class names | new (`node type` 0 in code). |
| Discipline | the domain way of authoring or reviewing a node type: a text and a name | kit (declares), actor (uses) | **discipline** | stance (for this), lens, craft | `stance` 143/50/35/9 is the E1 arm (section 5.1); `lens(es)` 0/0/21/0 (iterative-workflow 11); `discipline(s)` 1/0/17/0 loose. |
| Standing | the authority a worker is told it has (E1 arm: baseline, specialist, closed) | workflow setting | **standing** (provisional) | stance | `--stance` on `do`, `replay`, `llm-planner`, `llm-agent`; `agent.json` key `stance`. |
| Actor | role, discipline and engine of one job, derived (`actorOf`) | job | **actor** | worker, agent (as "who") | `worker` 138/67/152/13 (`registry/prompts/worker/`, fork), `agent` 308/225/112/0 (`llm-agent`, `mock-agent`: tool names, keep). |
| Executor | how an author's model turns run: `session`, `canvas`, `fork` | process (`author.executor`) | **executor** | (none) | consistent; the owner's axis puts it under "who": it is a "how". |
| Engine | one model server endpoint with a profile | installation | **engine** | model server (as a term), provider (except for provider faults) | consistent (`engine` 694/1138/338/77). |
| Runner | compiled code that runs a kit's tests (`IRunner`) | installation (binary) | **runner** | harness (as a thing) | `harness` 177/88/184/33 names the runner, the gate, the kit and the role `harness` by turns. Keep **harness** only as the role name (mechanical actor) and the adjective; a kit is the data, a runner the code. |
| Daemon | the installation's one scheduler process | installation | **daemon** | (none) | consistent. |
| Tool | an entry of the closed stage-tool registry (`mock-planner`, `llm-agent`, `kit-gate` ...), `JobSpec::tool` | installation | **tool** | tool for MCP verbs (say "MCP tool") | `tool` 113/65/227/30; docs mix tool box, MCP tools and stage tools. |
| Instrument | a kit file no node may edit (helpers, build files) | kit | **instrument** | gate instrument as "a check" | `instrument(s)` 16/10/13/0, consistent with `KitFile::Role::instrument`. The owner's "gate instruments" should mean these files plus the runner's checks. |
| Kit, part, tool box | kit: how one kind of deliverable is scaffolded, checked, authored and reviewed (data); part: a made thing reused; tool box: the library of both | installation | as named | (none) | `part` 179 is mostly ordinary English; the concept has no code yet. |
| Gate | the harness job that runs a kit's instruments on a pass's output | job | **gate** | (none) | consistent (`kit-gate`, `regate`). |
| Judge | the pure function from an observation to a verdict | (function) | **judge** | (none) | consistent. |
| Verdict | the gate's record (`verdict-1`) | pass | **verdict** | (none) | consistent. |
| Review | the reviewer's record (`review-1`) of a pass; **critique** is the stage | pass | **review** (record), **critique** (stage) | review as "QA step" | `reviewed@2`'s `review` step runs `qa`: a root step named review that is no review. Rename the step `qa` in the process file (a byte change to one process; goldens of `reviewed` move). |
| Decision | the decide stage's record (`workflowDecision`), and an arbitration's ruling | pass | **decision** | (none) | consistent. |
| Plan | the flat projection of the node tree (`plan-4`) | workflow | **plan** | (none) | consistent. |
| Contract | one node's revisable part of the plan: goal, card, gate, constraints, budget, `rev` | node | **contract** | (none) | **`card.contract` is a field named contract inside the contract** (19 code sites). Rename it `card.interface` in the next plan format. |
| Card | the model-facing part of a contract (`context`, `contract`, `acceptance`, `include`, `notes`, `examples`) | node | **card** | (none) | consistent. |
| Brief | model-facing standing text from a kit (`brief`, `planBrief`, `discoveryBrief`); also the clarify output `brief-1` and a session brief in docs | kit; workflow | **brief** (kit); **settled request** for `brief-1` (provisional) | brief for `brief-1` | `brief` 128/51/50/20; `brief.present` predicate. Owner's call whether `brief-1` is renamed. |
| Ledger | the record of spend per job run, `bench` items of each workflow's run store | workflow | **ledger** | (none) | consistent (the installation's totals are their sum). |
| Journal | the installation's durable event log, the state's source | installation | **journal** | (none) | consistent. |
| Ladder, rung | engine ladder (`ladder-1`): per role, ordered rungs of engines | installation, per workflow spec | **ladder**, **rung** | ladder for moves; rung for proving levels | `ladder` 123/129/104/3, `rung(s)` 135/81/53/2: three ladders (engines, moves, proving L0 to L5 and T0 to T5). Proving: **proving level** L0 to L5 (provisional). |
| Slot | an engine server's parallel decoding slot | installation (engine) | **slot** | slot for a hole in a skeleton | `slot(s)` 228/86/81/16; [slot-model.md](../sessions/slot-model.md) means a typed hole: call it **hole** (it says "holes in a skeleton" itself). |
| Canvas, layer | the Sub0Canvas document every level writes into; a **layer** is a named view in it (`issues`, `concerns`, `ideas`) | surface, not a level | **canvas**, **canvas layer** | (none) | `canvas` 363/239/796/18 also names the `canvas` executor: proper name in code font. |
| Fixture | a named, embedded known-answer case (`fixture-1`: plan, reference files, defects, acceptance runs) for scripted proof | installation (registry) | **fixture** | fixture for kit-designer goldens and mutants unless in `fixture-1` | `fixture(s)` 157/170/199/34; the kit designer's goldens and mutants should *be* `fixture-1` cases so one reader serves both. |
| Tier | engine tier (`stub`, `local`, `frontier-stub`) | job | **tier** | tier for test sets (say "test tier") and proving tiers T0 to T5 (say "proving level") | `tier` 184 in code, consistent there; docs overload it. |

**Biggest decisions in the table:** node over item (and pass over attempt) everywhere including paths and JSON keys; project made real,
so the CLI's `project` verbs become `workflow` verbs; standing split from discipline; harness kept only as the mechanical role; "ladder"
kept for engines only.

## 7. The smallest foundational increment (question 6)

One increment, **size L** (about the size of loop-core steps 2 to 4 together), seven units, each a commit that builds and passes the full
tier. Clean room where a unit is mostly literals; no legacy: an old form is refused naming its replacement, and nothing reads both.

| Unit | What | Files (main) | Proof |
|---|---|---|---|
| C0 | `docs/architecture/concepts.md`: the tree of section 2, the axes, the term table of section 6, a level column added to the legacy audit's tables and [process-design.md](process-design.md) | docs only | `test_cli_docs` |
| C1 | **One layout unit.** `WorkflowLayout` in `paths.hpp` (L0): `nodeDir(id)`, `passDir(id, n)`, `rootPassDir(n)`, `productDir()`, `kitsDir()`. Every literal moves into it with **no change of bytes on disk** | `paths.{hpp,cpp}`; the 26 sources that join `"items"`, `"attempt-"` or `"project"` today (`kit_gate`, `workflow_jobs`, `loop_engine`, `fork`, `canvas_agent`, `llm_agent`, `portal*`, `recall`, `replay`, `coverage`, `orchestration_layer`, the three runners ...) | all tests unchanged; a new guard in `test_topic`'s retired-word check: no path literal `"items"`, `"attempt-"` or `"project"` outside `paths.cpp` |
| C2 | **The renames, in the layout only:** `nodes/<id>/pass-N/`, the root's `nodes/root/pass-N/`, `product/`; `JobSpec::item`/`attempt` to `node`/`pass`, `JobSpec::role` to `kind`; `LedgerRecord` the same. A `layout-2` marker in each workflow dir and a format line in the state dir: the daemon refuses an older state dir ("written before layout-2: move it aside"); `kit replay`, `recall` and `coverage` refuse an older workflow dir the same way | `paths`, `job_spec`, `ledger`, `journal` readers, `daemon*`, `portal*`, `scripts/`, `validation/tiers/` | goldens regenerated as **one reviewed diff** that changes only path and key strings (a script checks the diff maps by the rename table and nothing else) |
| C3 | **plan-5:** `items` to `nodes`, optional `type` per node, `card.contract` to `card.interface`; plan-4 refused ("write plan-5"). The 118 plan files rewritten by a one-off script that is not kept | `plan.{hpp,cpp}`, `plan_checks`, `plan_lint`, planner, architect and triage prompts (the plan schema text: three copies, see the `minTests` experiment in the backlog), fixtures, `tests/data` | `test_plan` (type refusals: unknown type, derived work kind outside the type's `work`); prompt census re-recorded and reviewed once |
| C4 | **kit-2:** `nodeTypes`, `defaults`, `disciplines/`, `processes`; kit-1 refused ("write kit-2"). The five built-in kits gain types and disciplines that reproduce today's words | `kit.{hpp,cpp}`, `kit_snapshot`, `registry/kits/*/`, `kit show` | `test_kit` (parse, refusals, a type naming a missing discipline, a type loosening judge numbers); content hashes change once |
| C5 | **Standing and discipline:** `stance.{hpp,cpp}` split into `standing` and `discipline` units; `registry/prompts/stance/` to `registry/prompts/standing/` plus `registry/prompts/disciplines/`; `stanceText` to `standingText` and `disciplineText`; `--stance` to `--standing` (old flag refused); the actor gains the discipline | `stance.*`, `agent_card`, `canvas_agent`, `fork`, `planner`, `architect`, `reviewer`, `llm_agent`, `replay`, `cli*`, `test_stance` (renamed `test_standing`, plus `test_discipline`) | **the census is byte-identical** for every default type: the default disciplines are today's `{{who}}` word and role sentence |
| C6 | **Process resolution and a project id:** triage's kit, then its `processes.default`, then `--process` (owner wins), recorded with reason and process hash in the spec; `WorkflowSpec::project` (from `do --project NAME`, else the plan's `project`), answers moved to `<state>/projects/<id>/answers.json`; CLI `project submit\|status\|wait\|watch` to `workflow ...`, `project answers` stays a project verb | `triage`, `workflow`, `cli_project` (split: `cli_workflow`), `paths`, `clarify`, `wizard`, docs `cli-card.md`, `cli-reference.md` | `test_triage`, `test_loop_process` (resolution order), `test_cli_docs` parity, `test_wizard` |

**Not in the increment:** review nodes with a subject (increment B, with the rubric), the idea register and the project's product pointer
(increment B), routing by discipline, `task` to `request` in the plan, any kit-shipped process file (the format allows it; the first kit
that needs one adds it).

**Migration, no legacy kept:** state dirs, workflow dirs and recorded runs from before C2 are refused, not converted. Run records under
`out/runs/` (browser OS runs 1 to 9) become unreadable to `kit replay`; the tester-rule replay record in
[experiments.md](../proving/experiments.md) stays valid as a record but cannot be re-run. A one-off conversion script outside the product is
possible; whether to write one is the owner's (section 10).

**Risks.** (1) Golden churn hiding a behaviour change: answered by the rename-only diff check in C2. (2) Census churn from the plan schema
text in C3: one reviewed re-record; the `minTests` disagreement stays a separate experiment. (3) The portal serves files from
`project/` (`portal.cpp`, `portal_provider.cpp`) and the front door shows `triage.projectType` (`web/squad-boot.js`): change them in the
commits that rename those. (4) Hosted CI's older GCC and Node
(run the full tier locally first). (5) The census proof in C5 is what keeps the discipline change honest: if it is not byte-identical, the
change is a prompt experiment, not a rename. (6) Windows paths: `pass-N` is shorter than `attempt-N`, so no new length risk.

## 8. Edge cases and best practice (question 7)

- **Failure and resume.** Nothing in the increment adds state: type and discipline are read from the kit snapshot and the plan, which are
  already journaled with the workflow. Resume stays at stage grain (loop-core 5.11). The one new failure is a format refusal at daemon start
  (C2), which must name the directory and the action, and must happen before any job is adopted.
- **Budget.** A type may narrow only through `narrow` keys and may only tighten judge numbers; it never widens a budget or an independence.
  A discipline costs prompt tokens: it is measured in the ledger's `tokensSystem` column, so a long kit discipline shows up as cost.
- **Versioning and compatibility.** Kit `@n` pins its types and disciplines; a process is pinned by `name@version`; the workflow records the
  hashes of the process, every kit and every discipline text used. Because processes never name types, the only cross-check is plan to
  kit (a node's `type` exists in its kit), done at plan validation and again when a revision arrives.
- **Security (a kit is data, not code).** Discipline texts are model-facing text that a kit (possibly squad-authored by `kit/designer@1`)
  supplies: treat them as untrusted input to the model, never as harness rules. A kit cannot add a tool, runner, move, predicate atom or
  command (ADR 2, ADR 8); cannot loosen a judge number, the test-intent rule or reviewer independence; cannot widen a budget. A kit from
  outside stays behind in-house first and owner trust ([tool-box.md](tool-box.md)). An `unproven` designer kit's disciplines are reviewed by a
  person before promotion, as its briefs are ([kit-designer.md](kit-designer.md) section 8).
- **Observability.** The node view gains type, discipline and actor per node; `kit show` lists types, disciplines and offered processes;
  `process show` names who chose the process and why. A run record carries process, kit and discipline hashes, which is what queue item 3's
  provenance asks for.
- **Canvas layer.** Unchanged by this increment. Increment B's `ideas` layer belongs to the project (section 2.2) and is written by nodes; a
  review node's findings land in the same layers as a review job's.
- **The designer kit.** `kit/designer@1` is the first real user of node types: `kit-manifest` and `fixture-set` types with `kit-author` and
  `fixture-author` disciplines and a `kit-review` review discipline. Rewriting it in C4 tests the declaration on a kit that is not a
  programming language. Its fixtures should be `fixture-1` cases (term table, "fixture").

## 9. Recommendation and order of work

Adopt the model with the five changes of section 0. Order:

1. **Owner decisions** of section 10, items 1 to 4 (they change file formats and the CLI).
2. **C0** (concepts.md), then **C1** (layout unit, no bytes change), then **C2** (renames), then **C3** and **C4** together in sequence
   (plan-5 then kit-2), then **C5**, then **C6**. Each a commit with the full tier green; C2 and C3 each carry one reviewed golden diff.
3. Then queue item 3 (model smoke tests): its provenance records the hashes C4 to C6 add, so running it after the increment makes its
   records comparable with later ones.
4. Increment B: review nodes with a subject, the idea register on the project, lenses as review disciplines, node views in the front door.

## 10. Decisions for the owner

1. **Standing versus discipline:** keep the E1 arm under its own name (recommended `standing`) and use `discipline` only for the domain
   text, rather than renaming `stance` to `discipline` wholesale.
2. **CLI:** rename the `project submit|status|wait|watch` verbs to `workflow ...` (old verbs refused), so `project` means the long-lived thing.
3. **Pass in paths:** rename `attempt-N` to `pass-N` in the same increment as `items/` to `nodes/` (recommended; reverses loop-core B2).
4. **Old records:** refuse pre-increment state dirs and run records with no conversion (recommended), or write a one-off conversion script
   outside the product so `out/runs/` stays replayable.
5. **Review nodes:** depth one (a review's subject is never a review) and built in increment B.
6. **Kit processes:** kits nominate global processes and may ship namespaced ones; a process never names a node type.
7. **Smaller names:** `card.contract` to `card.interface`; the slot model's "slot" to "hole"; proving "rungs" to "proving levels";
   `reviewed@2`'s `review` step to `qa`; `brief-1` to a settled request or kept. Each may be taken or left without affecting the rest.
