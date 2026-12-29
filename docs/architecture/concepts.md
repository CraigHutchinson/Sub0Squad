# Concepts: the one home of the model and its words

Status: **accepted by the owner, 2026-12-16** ([decision 18](../core/decisions.md#active-adrs)); the reasoning and the evidence for every row
are in the [concept review](concept-review.md). This page is the root the other documents link to: when a word here disagrees with another
page, this page wins and the other page is corrected in the final documentation pass. Built so far: the on-disk renames of increment C (C0 to
C2); the rest follows the review's increment list (C3 to C6) and increment B.

## 1. The containment tree

A tree of **scopes**, not of stores. Journal, ledger, run store, engine health and the inbox are installation files; a workflow, node and pass
see a per-workflow projection of them.

```
installation          one daemon and state directory: registry (kits, processes, prompts, fixtures, mends), engines and their
│                     health, journal, job store, ledger, run store, inbox (the owner's view of open requests)
├── project           long-lived owner intent: id, request history, remembered answers, idea register (canvas layer), product pointer
│   └── workflow      one run of one process against the project: spec (process copy and hash, kit snapshot and hashes, budget
│       │             envelope, engines and routes), plan, requests, decisions, product/
│       └── node      the root node (the workflow's own loop), then plan nodes by dotted id; contract with revisions; node type; work kind
│           └── pass  pass N: one way through frame, shape, critique, decide (, delegate, integrate)
│               └── job   one supervised process: spec, actor (role, discipline, engine), result; journaled
│                   └── run   one execution of a job; a lost run is re-run, a retry is a new run
└── campaign          a set of workflows run for measurement (proving, shootout, scenario matrix); beside projects, never inside one
```

Outside the tree, by design: **session** (a working sitting of the owner or an agent) and **canvas** (the Sub0Canvas document store every
level writes into: a surface, not a level). A **layer** is a named view in a canvas document (`issues`, `concerns`, `ideas`).

On disk today (`<workflow>` is `<state>/workflows/<id>`): `plan.json`, `kits/` (the kit snapshot), `nodes/<id>/pass-N/` (a pass of a node;
the root's passes are in `root/pass-N/`), `nodes/<id>/accepted.files` (what the node last had accepted: a path and a content id a line, the texts in `store/.bodies/`) and `product/` (the built output). The
state directory carries a format marker and each workflow directory carries one too: older state is refused with a message naming the
replacement, never converted (decision 18, item 3).

## 2. The three axes

| Axis | Question | Is | Chosen by |
|---|---|---|---|
| **Kit** | what is made and how it is checked | data: artefact kinds, instruments, judge numbers, runner, briefs; later node types and disciplines | triage (the root kit), the plan (per node) |
| **Process** | how nodes loop | data (`process-2`): stages, moves, budgets, acceptance floor, stop rules; domain-free | the owner (`--process`), else the kit's default, else the installation default |
| **Executor** | who does a job, and with what | an actor: **role** (the seat), **discipline** (the domain way of working) and **engine** (the model server); the executor (`session`, `canvas`, `fork`) is how the author's turns run | the process (`author.executor` per work kind), the routes and ladders |

**Kits do not own processes** (decision 18, item 4). A kit nominates a default process and the processes it offers, by `name@version`.
Where no registry process fits, a kit may *introduce* a new process by extension: a namespaced `process-2` file inside the kit that uses only
the existing closed stage-tool list. A process never names a node type, a kit or a discipline; the owner's `--process` choice wins over the
kit's default, which wins over the installation default, and the spec records which one chose. Implementation: C4 and C6.

**Node types sit over the derived work kind and never restate it** (item 1). The work kind (`tests`, `code`, `mixed`, `compose`) stays
derived from a node's files and children; a kit's node type adds what files cannot say (discipline, instruments, review disciplines) and is
checked against the files, never believed over them. A plan that names no type gets the kit's default type for the derived work kind.

**Review nodes** nest one deep (item 5): a review node has a subject and owns no product files, and a subject may not itself be a review
node. Built in increment B, with the critique rubric it needs.

## 3. Terms: one word each

**Use** is the word for the concept. **Retired** words stop being used for it (code may keep one as a proper name until its rename; the
backlog list in section 5 names those).

| Concept | Definition | Use | Retired |
|---|---|---|---|
| Installation | the daemon, its state directory and the registry | installation | (none) |
| Project | the long-lived owner-level thing: request history, answers, idea register, product pointer | project | project as the built output, as a kit id, as a workflow |
| Workflow | one run of one process against a project | workflow | project (for this) |
| Campaign | workflows run together for measurement | campaign | (none) |
| Node | a unit of work with a contract, in the tree; the root node is the workflow's own loop | node | item, task, work item |
| Pass | pass N of a node: one way through its stages (write "pass N"; "passed" is a verdict) | pass | attempt |
| Job | one supervised process with a spec; journaled | job | (none) |
| Run | one execution of a job | run | run as a workflow or a proving case |
| Stage | one of the six loop stages: frame, shape, critique, decide, delegate, integrate | stage | (none) |
| Step | a root step of a process (a job with `when` and `done`); "build step" in design documents | step | (none) |
| Move | an entry of the decide stage's ordered list on a failing gate | move | ladder, rung (for this) |
| Process | domain-free data saying how nodes loop (`process-2`) | process | (none) |
| Kit | how one kind of deliverable is scaffolded, checked, authored and reviewed (data) | kit | (none) |
| Node type | a kit-declared kind of node over a derived work kind | node type | TestNode, WorkNode as class names |
| Work kind | what a node's files and children make it: tests, code, mixed, compose (review is proposed) | work kind | persona, tester, developer, integrator as kinds |
| Role | the seat a job fills in the loop: author, reviewer, arbitrator, harness (planner, designer, clarifier at the root) | role | persona |
| Discipline | the domain way of authoring or reviewing a node type: a name and a text (who the author is, what its piece is) | discipline | stance (for this), lens, craft |
| Standing | the authority a worker is told it has: `baseline`, `specialist`, `closed` (experiment E1) | standing | stance |
| Actor | role, discipline and engine of one job, derived | actor | worker, agent (as "who") |
| Executor | how an author's turns run: `session`, `canvas`, `fork` | executor | (none) |
| Engine | one model server endpoint with a profile | engine | model server, provider (except for provider faults) |
| Ladder, rung | the engine ladder: per role, ordered rungs of engines | ladder, rung | ladder for moves; rung for proving levels (say proving level) |
| Slot | an engine server's parallel decoding slot | slot | slot for a hole in a skeleton (say hole) |
| Runner | compiled code that runs a kit's tests | runner | harness (as a thing) |
| Harness | only the mechanical role and the adjective | harness | (none) |
| Instrument | a kit file no node may edit (helpers, build files) | instrument | check |
| Gate | the harness job that runs a kit's instruments on a pass's output | gate | (none) |
| Judge, verdict | the pure function from an observation to a verdict; the gate's record | judge, verdict | (none) |
| Review, critique | the reviewer's record of a pass; critique is the stage | review, critique | review as a QA step |
| Check | one actor's recorded answer to a finding, with its evidence and what it rested on ([findings](findings.md)) | check | (none) |
| Holder, holders | the actor that has to answer a finding now; a finding type's ordered list of who may be asked | holder, holders | ladder (for this) |
| Carried | a finding a plan was accepted with, held by one node's author until its reviewer closes it | carried | (none) |
| Decision | the decide stage's record and an arbitration's ruling | decision | (none) |
| Plan | the flat projection of the node tree | plan | (none) |
| Contract, card | one node's revisable part of the plan; the card is its model-facing part | contract, card | (none) |
| Request | the owner's words (and a question raised to the owner, a journaled record scoped to a node) | request | task (as a concept) |
| Product | a workflow's built output, `<workflow>/product/` | product | project, deliverable (as a directory) |
| Ledger, journal | the installation's spend record per job run; its durable event log | ledger, journal | (none) |
| Fixture | a named, embedded known-answer case for scripted proof | fixture | (none) |
| Tier | an engine tier (`stub`, `local`, `frontier-stub`; the ledger records `hosted` for an engine off this machine) | tier | tier for test sets (say test tier) or proving levels |
| Session | a working sitting; also the proper name of the `session` executor | session | session as a level |
| Hole | a typed gap in a skeleton (the [slot model](../sessions/slot-model.md)) | hole | slot |

Known warts, kept honestly: the `stage.NAME.*` predicate reads root *steps* by name; the plan-file field `items` and the field
`card.contract` stay until C3's plan-5; `tester`, `developer`, `integrator` remain printed words in prompts until the discipline texts (C5).

## 4. Relationships: owns and references

| Level | Owns | References |
|---|---|---|
| Installation | registry, engines and health, journal, job store, ledger, run store, inbox | (nothing above it) |
| Project | request history, remembered answers, idea register, pointer to its accepted product | kits and processes by id |
| Workflow | spec, plan, requests, decisions, kit and process snapshots, `product/` | its project, its campaign (if any), the installation's ledger and journal (filtered to it) |
| Node | contract with revisions, node type, `nodes/<id>/` and its accepted output | its kit (by node), its children (by id), dependencies (by id) |
| Pass | records of the pass: scope, gate verdict, review, decision, `out/` | the node's contract revision it ran against |
| Job | spec, actor, result; a run directory per execution | its pass, the engine it ran on |
| Campaign | the comparison of its workflows | workflows across projects (never owned by one) |
| Kit | artefact kinds, instruments, judge numbers, node types, disciplines (later) | the processes it nominates (by `name@version`) |
| Process | stages, moves, budgets, stop rules | work kinds and roles only; never a node type, kit or discipline |

### Role boundaries: Designer, Planner, Reviewer, Architect

| Role | Stage & scope | Owns | Does not own |
|---|---|---|---|
| **Designer** (`llm-designer`) | Root `shape`, before planning (`designed@2`) | Top-down architectural decomposition in `design.md`: cohesive module boundaries, shared core, `Provides`/`Needs` DAG, user-visible `Observable`s, `Check`s, and `Split` (`write` vs `divide`). | Kits, file paths, scaffold stubs, worked examples, gates, or runtime recovery. |
| **Planner** (`llm-planner`) | Root `shape` (`planned@2`, `designed@2`, `iterative@2`) | Authoring the executable `plan-4` and neutral scaffolds: choosing Kit(s), concrete file paths and dependencies, self-contained node cards (`context`, `contract`, `acceptance`, `examples`, `gate`), and harness `limitations`. | Independently judging its own plan's semantic soundness, or steering runtime recovery once execution starts. |
| **Reviewer** (`llm-reviewer`) | `critique` stage (read-only, fresh context) | Independent judgement against the request, contract, and harness evidence — without seeing the author's transcript. Emits `VERDICT`, `STATEMENT` coverage, and traced `FINDING`s. Covers both **node review** (passing code/assets) and **plan review** (auditing `plan-4` before delegation; open planning-quality slice). | Editing files, rewriting contracts, or choosing runtime recovery moves. |
| **Architect** (`llm-architect`) | Runtime `decide` stage during `delegate`/`integrate` | In-flight structural evolution and dispute resolution once work is underway: `repair-review` (triage on repeated gate failures preserving near-passing drafts), `decompose`, `revise`, `answer`, `arbitrate`, `referee` (the first failure of a test no draft has passed: product, test or card line at fault), and `rearchitect`. | Initial upfront architecture (`Designer`), initial plan creation (`Planner`), or routine passing-gate quality review (`Reviewer`). |

## 5. Owner decisions of 2026-12-16 and the rename backlog

The five corrections of the review are accepted (decision 18, item 1). Renaming is not a priority: a rename is done in the files a commit
touches anyway, and the rest waits on this list.

- **Done in C2 (on disk):** `items/` to `nodes/`, `attempt-N` to `pass-N` (reverses [loop-core](loop-core.md) B2), `<workflow>/project/` to
  `<workflow>/product/`, with a format marker so old state is refused.
- **Backlog (words and symbols not yet renamed):** `item` to `node` in code, tests and documents outside the touched files (`JobSpec::item`,
  `LedgerRecord::item`, `WorkItem`); `attempt` to `pass` likewise (`JobSpec::attempt`, `attempts`); `JobSpec::role` to `kind`; the plan-file key
  `items` to `nodes` and `card.contract` to `card.interface` (C3, plan-5); `stance` to `standing` and `discipline` (C5, `--stance` becomes
  `--standing`); CLI `project submit|status|wait|watch` to `workflow ...` once C6 adds the project entity; `TriageResult::projectType`;
  `project-answers.json` into the project; the `review` step of `reviewed@2` to `qa`; the `ladder` word for moves in loop-core; the slot
  model's "slot" to "hole" in its own page; "rung" for proving levels; `task` stays as a plan field until a later plan format; `brief-1` keeps
  its name for now.
- **Not now:** routing by discipline, any kit-shipped process file (the format allows it; the first kit that needs one adds it), review nodes
  with a subject (increment B).
