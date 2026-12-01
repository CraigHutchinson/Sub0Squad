# Design: planning adds detail by dividing the work

Status: design for the owner's review (written 2026-12-01, Opus). Nothing here is built. Backlog: [Planning adds detail by dividing the
work](../BACKLOG.md#planning-adds-detail-by-dividing-the-work-owner-2026-12-01). Evidence: the 2026-12-01 browser OS run, whose files are local
(`out/` is not committed): `out/runs/web-os/second/state/workflows/w-000001/` (`planner.json`, `planner/conversation.md`, `planner/doc/turn-N/`,
`plan.json`, `items/`).

## Owner's clarification after this design was written (2026-12-01): read this first

**Possible major rework, to settle before anything here is built** (the full entry is in [../BACKLOG.md](../BACKLOG.md), "the plan as a prose layer on the
canvas"). It questions this design's JSON `plan-2` and `plan-3` forms:

> The gap in the planning could be the json plan notation - this was prior to the Sub0Canvas backbone and ideally the planning is a prose/plan layer on the
> canvas instead of a fixed json. Ensure this is included on the follow up as its a potential major reworking that is needed.

**And, the same day, wider than planning** (the full entry is in [../BACKLOG.md](../BACKLOG.md), "One way of working for every discipline"):

> The sample delegation/split workflows should apply for all disciplines - so a coherant strategy should be found that works across
> planning,development,test,qa,architecture,design etc - they should share the thematic ways of working, its only the task at hand that differs.

> Clarification - The output was limited to 7000 and then 3500 tokens. Is the harness trying to plan the entire project as a single document? The idea is to
> employ a delegation - for example via skeleton/fold/split workflows so that the entire plan can be much larger than each part. But the overseer/architect is
> responsible for ensuring the plan remains coherent throughout the project

**Today (verified in `src/planner.cpp`):** yes. One planner conversation writes one `plan.json` (every item, card and gate) plus the stubs, in one reply. A
repair turn sends the whole numbered `plan.json` back and takes edits to it. Nothing folds or splits the plan; skeleton, fold and split are used on code at
build time, and a division of an item happens only after failures. So the whole plan must fit one reply, here 7,000 tokens, then 3,500 for edits.

**What the clarification changes in this design:** it recommended division as a separate `blocks` process, off by default
(its owner decision 1). Division through skeleton, fold and split is instead how planning is meant to work; the monolith stays only as an A/B arm until the
comparison is made. And coherence is a standing duty of the overseer or architect for the whole project, not a consolidation at the end of planning: it owns
the skeleton, judges proposed interface changes, and re-checks the plan as work lands ([living-delivery.md](living-delivery.md) section 7, and 3.6 for
escalation). The designs need revising to say so; not yet done.


## Goal

The planner should add detail by dividing the work, never by abbreviating it. An architecture is divided into blocks, each owned by a focused expert who
writes that block's work plan in a call of its own, with more detail than a single plan could hold; the experts collaborate only through explicit
interfaces. No hard-coded number limits how much detail a plan may have. A size threshold stays as a configurable lever, and crossing it ASKS FOR a
division or modularity pass. A deterministic consolidation harness merges the plans, finds duplication and contradictions, and measures how much detail is
new, because a token count rewards repetition. An A/B/C shootout decides whether the hierarchy beats today's single plan. This brief is the design and
the order of work; it changes no code.

## 1. The problem and the evidence

### 1.1 The run

Request: a browser-based operating system in a single HTML file: a desktop, start menu, taskbar with a live clock and date, a right-click menu,
draggable and resizable windows with minimize, maximize and close, at least five apps (calculator, notes, file manager, paint, settings with wallpaper and
theme), one or two playable games, and an original special feature with usage documentation. Process `planned`. Engine: Claude Haiku 5.5 at low effort
through the hosted-model bridge (profile `ctx=100000,slots=2`). **This says nothing about a local model.** The planner computed one slot (only
llama-server reports slots), so the 2.0x speedup bar was out of reach from the start. 8 turns, 91,025 prompt and 65,813 completion tokens, 277 s. The
run was stopped while building.

What each turn produced, measured from `planner/doc/turn-N/plan.json` and its `src/` files. "Bytes" is what `checkPlan` measures (`plan.toJson()`,
scaffold included); "contract" is the characters of every card's contract; "examples" counts every example line, and in brackets the distinct ones.

| Turn | Reply | Bytes | Items (modules) | Contract chars (testers) | Examples (distinct) | Reasons chars | Problem raised after it |
|---|---|---|---|---|---|---|---|
| 1 | whole plan | 16,437 | 6 (3) | 5,040 (4,232) | 38 (19) | 924 | size |
| 2 | edits | 15,952 | 6 (3) | 5,040 (4,232) | 38 (19) | 442 | speedup bar (valid) |
| 3 | edits | 18,083 | 8 (4: paint split out) | 5,126 (4,233) | 44 (22) | 508 | size |
| 4 | edits | 16,158 | 8 (4) | 4,629 (3,736) | 34 (22) | 241 | size |
| 5 | edits | about 15,900 | 8 (4) | 4,405 (3,736) | 34 (22) | 241 | speedup bar (valid) |
| 6 | edits | 17,786 | 10 (5: games split out) | 4,497 (3,744) | 39 (23) | 247 | size, and more than 8 items |
| 7 | edits | refused | 8 (4: paint merged back) | 4,396 (3,728) | 36 (21) | 271 | scaffold `src/paint.js` empty |
| 8 | edits | 16,137 | 8 (4) | 4,396 (3,728) | 36 (21) | 271 | size (turns exhausted) |

The accepted `plan.json` is **the turn-2 plan**: when no plan meets the bar, the planner keeps the valid plan with the best speedup, and a strict `>`
keeps the first of equal 1.00x plans (`src/planner.cpp:427`). Six turns after it changed nothing that reached the build.

### 1.2 What the size problem made the planner do

The owner's suspicion is right for this run: **the size problem produced compression, never division.**

* **Every split came from the speedup bar, every cut from the size limit.** Turns 3 and 6 split a module out because the bar asked; each split pushed
  the plan over 16,000 bytes, and the next turn compressed it. Turn 7 merged paint back to get under 8 items. The two numeric limits pulled in opposite
  directions for six turns.
* **At the level of rules the compression was mostly lossless.** A sentence-by-sentence diff of the tester contracts from turn 3 to turn 4 shows every
  behaviour rule surviving in fewer words ("Every function returns a NEW state and never mutates its input" became "Every function returns a NEW state,
  never mutates input"); the numbers, names and error cases are the same. The examples cut from developer cards were copies of the tester's (distinct
  examples stayed at 22).
* **Three real losses.** (a) The reasons were cut first (924 to 442 to 241 characters), and with them the only statement about the deliverable the
  request named: turn 1 said the single `index.html` "must be assembled from these modules" as "a follow-up outside this plan"; from turn 4 no line of
  the plan mentions `index.html`. (b) Cutting the copied examples lowered four developer gates from 4 to 3 tests, because `mendPlan` ties `minTests` to
  the example count (`src/plan_checks.cpp:73`). (c) Developer cards became pointers ("Export the same names as the tester's card, exactly", turn 5)
  instead of self-contained cards.
* **The largest loss came before any size problem.** The system prompt states three different limits: "a plan of more than 6 items is cut off and
  refused" (`src/planner.cpp:200`, which nothing enforces), "At most 8 items" (`:207`) and "under about 2500 tokens" (`:208`), while the check allowed
  16,000 bytes (about 4,000 to 4,600 tokens) and this engine had 7,000 reply tokens (`:257`). Turn 1's own reason says "6 items, the maximum". So the first
  plan already covered only pure logic helpers. Against the request: no item writes the page, any DOM or UI, or the usage documentation; 2048 is one row
  slide and minesweeper one neighbour count, not playable games; the desktop, taskbar and start menu exist only as menu-label lists.
* **Downstream, the testers added the detail the plan could not hold**, and a fixed cut hid it again. The three accepted test files have 41, 43 and 29
  tests from 7, 6 and 6 examples. The developer of `src/wm.js` was shown its 9,597-byte test file cut at 7,000 characters (`src/agent_card.cpp:190`): 15
  of the 41 tests never reached any section. That attempt failed (sections never accepted, 102 refused transactions, 71 thrash turns); the cut is a fact,
  not shown to be the cause.

### 1.3 What one run can and cannot say

It shows, for this run: the size message caused compression and no division; the item caps written in the prompt, not the size limit, removed the page
and the UI; the bar and the size limit fought for six turns; abbreviation lost the rationale and weakened gates while the rule text survived. It cannot
show a rate (one run, random seed), anything about a local model (a 35B may drop rules where Haiku dropped words), whether a divided plan would have built
more (never tried), or whether the truncated tests caused the failure. Turns 2 to 8 ran against an impossible bar, so they are not what a working bar
would produce. The hello-world smoke the same day is consistent with this: 8 of 13 calls went on the bar, and the accepted plan added a named greeting and a
usage error the request did not ask for ([BACKLOG.md](../BACKLOG.md)), which is padding, the opposite failure.

## 2. Every hard numeric boundary on plan detail

What remains physical is the engine: its context window per slot and its reply limit. Everything else is a choice, and should be derived from the engine
profile and the process configuration, or turned into a lever that asks for division. Line numbers are as read on 2026-12-01, while another session was
changing `src/planner.cpp` and the web harness. The reference profile is `ctx=8192` per slot
([EXPERIMENTS.md](../EXPERIMENTS.md) section 2); 16,000 bytes is roughly what the planner's reply budget there (`0.45 x 8192`, about 3,700 tokens) can carry,
which is presumably where the number came from. On this run's engine it was not physical.

| Where | Value | What it protects | What replaces it |
|---|---|---|---|
| `include/sub0squad/plan_checks.hpp:21`, used `src/plan_checks.cpp:172` | 16,000 bytes per plan; "keep it under ... (short cards, one-line examples, no filler)" | a reply that fits the reply limit on an 8,192-token slot | the **division lever** (section 4.4), in tokens, derived from the call's reply budget; crossing it asks for a division, never for less text |
| `plan_checks.hpp:20`, `plan_checks.cpp:170` | 8 items per plan | the first planner's 20 KB plan with lexer, parser and "misc" items; holding the plan together | the lever per level: a large project goes deeper, not wider. "No items of a file's internal parts" stays, as a rule without a number |
| `src/planner.cpp:200` | "more than 6 items is cut off and refused" | nothing: no code refuses 7 items | deleted |
| `src/planner.cpp:207`, `:208`, `:209` | "At most 8 items", "under about 2500 tokens", "At most 32 items; each work card at most about 1500 tokens" | reply size, card size | rendered from the same derived values the checks use, so the prompt cannot disagree with them |
| `src/planner.cpp:257`, `:363` | reply budget `clamp(ctx x 0.45, 2000, 7000)`; repair turns at most 3,500 | the reply fits the window | the engine profile's reply limit (a new optional `reply=N`, else the window minus the prompt and a margin), with no constant ceiling |
| `src/planner.cpp:159`, `:272`, `:276` | prose plan "under about 450 words", 1,800 tokens, refused under 200 characters | the prose step's reply | the lever (the prose step becomes the architect's, section 4.3) |
| `src/plan.cpp:192` | 32 items | a sanity bound in validation | a process budget, `budgets.maxItems` (already designed, [PROCESS_DESIGN.md](../PROCESS_DESIGN.md) 2.3), counted per level |
| `include/sub0squad/plan.hpp:72`, `:75`, `:79`; `include/sub0squad/triage.hpp:21`; `src/architect.cpp:217` | 1,500 tokens per work card | the worker's window: card, included files and reply must fit one slot | derived per worker call: window minus reply minus the included files; a card over it is a division request for that item |
| `src/plan.cpp:193`, `:201`, `:240` | scaffold at most 8 files, each 1 to 16,384 bytes | a stub that is really the implementation; a runaway reply | one stub per developer file (derived from the items); "a stub only returns neutral values" checked by content, as the C++ 30-line rule already does (`plan_checks.cpp:250`) |
| `plan_checks.hpp:17` | at least 3 worked examples | a floor on detail | kept (a floor asks for more detail, not less); later judged against the tester's test plan |
| `src/plan_checks.cpp:73`, `:192` | `minTests` at most `max(3, examples)` | a gate a small model can reach | count distinct examples per contract (after consolidation), so cutting copies cannot weaken a gate; later the test plan |
| `src/process.cpp:448`, `registry/processes/planned@1.json` | `--max-turns 8 --min-speedup 2.0`; bar at most `0.75 x slots` (`src/planner.cpp:286`) | parallelism | in the blocks process width is a property of the block graph and is reported, not a gate on planner turns (the BACKLOG's "evidence for a recorded decision") |
| `src/architect.cpp:151`, `:157`, `:180` | divide into "2 to 4" packages; "each card under 300 words"; 3 turns | the architect's reply | the lever; the number of parts follows from the interfaces, not a range |
| `plan.hpp:79`, `include/sub0squad/policy.hpp:54` | division depth 2 | runaway recursion | a cost budget (planning calls and wall time, recorded with the decision); depth is reported |
| `policy.hpp:106`, `src/policy.cpp:59` | a division costs 2,700 tokens; parallelism at most 4 | dividing only when it pays | the measured cost of divisions from the ledger; the parallelism from the engine's capacity |
| `src/division.cpp:71`, `:75` | a completed tester asks for 4 tests | a reachable gate | the part's test plan |
| `src/agent_card.cpp:190` | included files cut at 7,000 characters | the worker's window | a budget derived from the window, shown as a folded view (`draftView` exists) that keeps every test's name; a file that does not fit even folded is evidence the item is too big (a division request) |
| `src/briefing.cpp:16` | contract cut at 2,500 characters in a decider's briefing | the briefing's length | the derived budget, with the path of the full card |

Request text limits (`src/daemon_governance.cpp`: title 300, detail 4,000) and display clips of gate output are not plan detail and are left alone.

## 3. Principles

1. **Detail grows through division, never abbreviation.** When an artefact is too big for one call, it is divided into parts that are each written in a
   call of their own, and each part may then be more detailed than the whole was. No message from the harness asks for shorter text.
2. **Focused experts own blocks.** Each block has one owner (a model call with a specialist stance, its own context and its own artefact). An owner sees
   the architecture, its block and the interfaces of its neighbours, not their plans.
3. **Collaboration is through explicit interfaces.** A block uses another block only through an interface the architecture lists; a change to an
   interface is a proposal to its owner, settled and recorded.
4. **A threshold is a lever, not a limit.** It is configurable, derived from the engine by default, and crossing it starts a division or modularity pass.
   The decision it starts is recorded with its evidence (the size, the lever, what was divided).
5. **The only physical numbers are the engine's**, the window per slot and the reply limit, read from the profile. Cost guards (calls, wall time) stay,
   are named as cost guards, and never ask for less detail.
6. **Every requirement is traced.** A requirement that no block owns, or that no check covers, is a problem raised to the architect, never dropped in
   silence.
7. **Reuse first.** The plan form, plan checks, repair by edits, `Plan::amended`, `completeDivision`, the request inbox, disputes and `rearchitect`
   already exist; the design adds levels above them.

## 4. The design

### 4.1 Levels

| Level | Artefact | Written by | Reads | Checked by (deterministic) |
|---|---|---|---|---|
| 0 intent | the request and the owner's answers (the `clarified` stage) | owner | | |
| 1 architecture | `architecture-1` | the architect: one call, prose first then form ([CLEAN_SLATE.md](../CLEAN_SLATE.md) section 8) | the request | requirement coverage of the request, interface closure, ownership, files, DAG |
| 2 block plan | `block-plan-1`, one per block | the block's owner, one call each, in parallel on idle slots or one after another | the architecture, its own block, the interfaces it uses and provides | facts typed and traced, interfaces match the architecture, size against the lever |
| 2' sub-blocks | `block-plan-1` again, ids `wm.layout` | the owner of the sub-block | the parent block plan's interfaces and decisions | the same |
| 3 work items | plan-2 items rendered from the block plans (plan-3 facts, section 5.3) | the harness | | `Plan::validate`, `checkPlan`, the harness's scaffold check |

Blocks become coordinator items in the plan (persona `integrator`, already valid, `src/plan.cpp:212`), with their items as dotted children: exactly the
tree `Plan::amended` builds today when an item is divided, and the V of [PROCESS_DESIGN.md](../PROCESS_DESIGN.md) 2.4. A block's coordinator runs its
block's acceptance over its parts; the root's integration block runs the requirement-level acceptance.

### 4.2 What each artefact holds

**`architecture-1`** (small; one call can always hold it, because detail lives below it):
* `requirements`: `{id, text, quote, kind}`. `quote` is a verbatim span of the request (or of an owner's answer); `kind` is feature, constraint (a single
  HTML file) or quality. The harness checks each quote is in the request and that every clause of the request (split on sentence and list punctuation)
  is quoted by some requirement. Turn 1 of the run would have failed this on "document how to use it" and on "a single HTML file".
* `blocks`: `{id, title, purpose, owns: [requirement ids], provides: [interface ids], uses: [interface ids], files, deps, kind}`; `kind` is module,
  integration or documentation.
* `interfaces`: `{id, owner, names, summary}`: names and a one-line purpose only; the signatures are the owner's to write.
* `decisions`: `{id, text, why, rejected}`. This is where "the page is assembled from modules" lives, so cutting text can never remove it.
* `integration`: the block that owns each final deliverable.

Checks: every requirement has exactly one owning block; every used interface is provided by exactly one block; files are disjoint; the block graph is
acyclic; a harness with a single deliverable (the web page) has an integration block that owns it and depends on every block whose interfaces it composes.

**`block-plan-1`**, per block:
* the owner's stance line and block id;
* `facts` (section 5.3): the full signatures and data shapes of what it provides, behaviour rules, worked examples, error cases and acceptance checks,
  each traced to requirements;
* a test plan: the cases that cover the contract, each tied to facts (the BACKLOG's "test plan before tests");
* `items`: tester and developer items whose cards cite fact ids instead of copying text;
* `needs`: questions or proposals to other blocks' interfaces;
* `divide`: when the owner (or the lever) divides the block, the sub-blocks with their interfaces, in the same shape as the architecture's blocks.

### 4.3 The workflow: a `blocks` process

A new process beside `planned`, off by default, in `registry/processes/blocks@1.json`:

1. **clarify** (optional, as `clarified`).
2. **architect**: one call. Prose first, then the form, repaired by edits with the existing machinery (`documentView`, `applyReplyText`, the JSON mends).
   Problems are the checks above, worded as what to add or move.
3. **plan blocks**: one call per block, each with its own context (the architecture, its block, the interface entries it touches, the decisions).
   Blocks whose interfaces they use are already planned can see those signatures; others see the architecture's summary. Run in parallel on idle slots,
   or in dependency order (the shootout tests both, section 6).
4. **lever**: a block plan whose estimated tokens exceed the lever, or that no one call could render, gets a division request: "Block `wm`'s plan is about
   5,200 tokens and the division lever is 3,000. Divide `wm` into sub-blocks, each with the interfaces it provides and uses; each sub-block is planned by
   its own call. Keep every rule, example and check: each moves to the sub-block that owns it." Then the sub-blocks are planned (step 3), recursing while
   the lever asks, within the planning-call budget. A **modularity pass** is the same request at the architecture level, started when consolidation shows
   one block owning far more requirements or facts than its peers, or two blocks coupled through many interfaces.
5. **settle interfaces**: each `needs` entry becomes a `proposal` request (the existing kinds, `include/sub0squad/workflow.hpp:65`) addressed to the
   owning block. Its owner answers in one call with its block plan as context: accept (the interface's version goes up and the blocks that use it are
   re-planned), modify, or reject with a reason, which the asking owner receives as guidance (`applyGuidance`). What two owners cannot settle goes to the
   architect, bounded by a revisions budget (`budgets.maxContractRevisions`, designed in PROCESS_DESIGN section 8).
6. **consolidate** (section 5): merge, find duplicates and contradictions, check coverage. Contradictions go to the owners of both facts as repair
   problems; uncovered requirements to their owner; unowned ones to the architect.
7. **build** and **integrate**: unchanged. The items stage and its ladder run on the merged plan; the integration block is the last item.

**Integration and a single deliverable.** The integration block is planned like any other: its owner writes the page shell and the wiring (which
module's interface each window, menu and app calls), and its tests are the requirement-level checks ("the start menu lists five apps", "the clock shows
the time and date") on the harness's DOM stub. When the request asks for one file, the web harness assembles it deterministically after integration (ES
modules inlined into `index.html`, the gate re-run on the result), so blocks stay separate files and no model is asked to write a monolith. If the
integration block's plan crosses the lever it is divided like any other (shell, app registry, one view per app).

**Experts who own and collaborate.** An owner is a role, not a person: the specialist stance (`src/stance.cpp`) with "you own block X", its block plan as
its memory, and its inbox. During the build, a `CONCERN` raised by one of its items is answered by its owner's call with the block plan in context,
instead of by a generic planner (behind a switch; it costs calls).

**How this fits the existing division workflows.**

| Existing | Role in the design |
|---|---|
| `llm-planner` (`src/planner.cpp`) and `--prose` | the architect step reuses its turn loop, repair by edits and mends; the prose step becomes the architecture's prose |
| `decompose` (`src/architect.cpp`) and `Plan::amended` | a build-time division of a failing item is the same "divide this block" request, answered with a block plan fragment and applied by `Plan::amended` |
| `completeDivision` (`src/division.cpp`) | still completes a division a small model left with a part missing a developer or a tester |
| `sections` and `fork` (`src/fork.cpp`) | the lowest level: a file divided into functions. Facts tied to an interface name become the section cards of those functions (a later phase) |
| disputes, `reviseTests`, `rearchitect` | unchanged during the build; `rearchitect` of a block is the last rung for a block whose owner cannot settle its interfaces |
| request inbox (`raiseRequest`, `applyGuidance`) | carries interface proposals; the scope today names plan nodes, and blocks are nodes once they are coordinator items |
| `Plan::extended` (designed, PROCESS_DESIGN 2.3) | how the block stage adds items to the plan; built in phase 3 |

**New code:** the two artefacts and their checks, the block-planning stage, the lever, the consolidation harness, the plan-3 facts and card rendering, the
single-file assembly, proposals scoped to blocks.

### 4.4 The lever and the budgets

Configuration in the process's `planning` object, every value overridable on the command line:

* `divideAtTokens`: `auto` (default) or a number. `auto` is a share of the reply budget of the call that writes the artefact (`divideAtShare`,
  configurable; a starting value is a calibration, not a rule), so an artefact is divided before a reply could be cut off.
* `replyTokens`: from the engine profile (a new optional `reply=N`), else the window minus the prompt and a margin. Token counts use the engine's own
  count where it offers one, else the existing estimate (`WorkCard::estimatedTokens`, characters over 4).
* `modularityPass`: on or off.
* Cost guards, recorded with every decision they make: `maxPlanCalls`, `planWallSeconds`, `maxContractRevisions`, and a depth guard against loops. When
  a guard stops division, the plan proceeds with the detail it has and the record says so; no guard asks for shorter text.

## 5. The consolidation harness

A deterministic library and command, no model in its core: `include/sub0squad/plan_consolidate.hpp` and `src/plan_consolidate.cpp` (layer 2, pure rules
over data), `sub0squad plan consolidate <plan files or a workflow directory>`, writing `consolidation-1` JSON and a text report.

### 5.1 The unit of detail: a typed fact

| Type | What it is | Key for duplicates |
|---|---|---|
| `iface` | a signature: name, parameters, result | name and arity |
| `type` | a data shape (`{windows:[...], nextZ}`) | name and set of field names |
| `rule` | a behaviour rule of one interface | subject, normalised condition and effect |
| `example` | a worked example, `input = result` | normalised input and result |
| `error` | an error case: input or condition, and how it is reported | subject and condition |
| `accept` | an observable acceptance check | normalised text |
| `decision` | an architectural decision with its reason | normalised text |
| `case` | a test-plan case | subject and condition |
| `trace` | a fact's link to a requirement | (coverage only; not counted as detail) |

### 5.2 Extracting facts from plan-2 (today, heuristic)

* **Contracts**: split into sentences on `. ` and `; ` outside brackets and quotes. "Exports: a(x), b(y)" and the scaffold's stub signatures give
  `iface` facts; "State is {...}" gives a `type`; a sentence whose subject is an interface name is a `rule` of it; a sentence with throws, error, invalid
  or refused is an `error`.
* **Examples**: each line, split on `;` where it holds several (the run had three `slideRowLeft` examples on one line); the left of `=` or "gives" is
  the input.
* **Acceptance**: each line, with known template lines ("every test in the tester's file passes") counted as boilerplate, not detail.
* **Reasons**: `decision` facts.
* **Traces**: a heuristic match of fact words to request clauses; marked as heuristic in the report.

Its precision is measured against hand-labelled fixtures (section 5.6), and the report says which numbers came from heuristics.

### 5.3 The format change that makes extraction exact: plan-3 facts

The plan gains an optional top-level `facts` list: `{id, type, iface, text, input, result, req: [...], owner}`. Cards cite fact ids
(`card.facts: ["wm.r3", "wm.e1"]`); the harness renders `contract`, `examples` and `acceptance` from them, so a worker's card reads exactly as today and
no worker prompt changes. The tester's and developer's examples are then one fact cited twice, not two copies (19 of 38 example lines in turn 1 were
copies). Plan-2 still parses; a plan-3 fact citing an unknown requirement or interface is refused. Writing facts is more structure in a reply: the
shootout measures whether a small model can do it (valid-first-try rate), and the heuristic extraction stays for plan-2.

### 5.4 Normalisation and near duplicates

* Normalise: lower case, collapse white space and quotes, drop articles and filler words (a short list in the code, covered by tests), canonical number
  spelling, spaces removed inside literals, identifiers mapped to their interface.
* Exact duplicate: equal keys.
* Near duplicate: same type and subject, and word-trigram similarity above a threshold. The threshold is a measurement setting calibrated on the
  fixtures, never a planning limit.
* **Contradiction**: the same example input with a different result; an interface with the same name and a different arity or parameters in two block
  plans; one data shape with different fields; a rule pair with the same subject and condition whose numbers or literals differ (flagged for the owners,
  not decided by the harness); two blocks providing one interface.

### 5.5 Metrics

| Metric | Meaning |
|---|---|
| units, unique units | every fact, and after removing duplicates |
| duplication ratio | 1 minus unique over all |
| **new units of A over B** | unique facts of A whose key is not in B: the inferred quantity of new detail (a repair turn against the turn before; an arm against another; a division against its parent) |
| lost units of A over B | the reverse: what a repair or a compression removed |
| units per requirement | minimum and median over requirements, by type |
| uncovered requirements | requirements with no `accept`, `example` or `case` fact |
| untraced units | facts tied to no requirement: reported as cost (padding), never as credit |
| contradictions | count and list |
| detail per owner | unique units per block, and the largest against the median |
| interface closure | interfaces used but not provided, provided but never used |
| density | unique units per thousand tokens: reported, never a target |

On the run's turns this would have reported, for example: 19 duplicate example lines in turn 1, no lost rules from turn 3 to 4, one lost decision (the
page assembly) by turn 4, and uncovered requirements for the page, the UI and the usage documentation from turn 1 on.

### 5.6 Gaming and counter-measures

| Way to game it | Counter-measure |
|---|---|
| many trivial examples of one branch (`f(1)`, `f(2)`, ...) | examples are also grouped by input class (empty, zero, negative, boundary, error, ordinary), and both counts are reported; the downstream metrics decide |
| paraphrase to evade duplicate detection | normalisation, subject keys and trigram similarity; the paraphrase fixture in the tests |
| invented requirements (the hello-world smoke's named greeting) | a requirement needs a quote from the request or an owner's answer; untraced facts count as cost |
| detailed but wrong facts | contradiction checks; worked examples are checked by the gates; the shootout grades the integrated deliverable from outside (`validation/`) |
| boilerplate acceptance lines | a template list counted as zero |
| splitting work to look divided | detail per owner and interface closure; a block with no provided interface and no requirement is flagged |

No metric from this harness is the decision alone: the shootout's primary measure is downstream (section 6).

### 5.7 Tests and fixtures

`tests/test_plan_consolidate.cpp` (it links only layer 2; its fast cases carry the smoke label), fixtures in
`tests/data/consolidate/`: copies of the run's eight turn plans and its accepted plan, the hello-world smoke's plan, `docs/calculator-*.plan.json`,
`tests/data/plans/planner-wordcount.json`, and a hand-labelled `expected-facts.json` for turns 1 and 4. Written before the code:
* tester and developer copies of an example count once; a three-example line becomes three facts;
* "never mutates its input" and "never mutate input" are near duplicates; "returns w=max(120,w+dw)" and "returns w=max(100,w+dw)" are a contradiction;
* an interface with two parameters in one block plan and three in another is a contradiction;
* a requirement with no check is uncovered; a template acceptance line counts zero;
* new units of turn 4 over turn 3: no rule facts; lost units: one decision (the page assembly);
* extraction from the labelled turns reaches the precision the fixture states;
* plan-3 facts parse exactly and render cards identical to a hand-written plan-2 equivalent;
* the report is byte-identical across runs and independent of plan order; consolidating a consolidated plan changes nothing.

## 6. The shootout

### 6.1 Arms

| Arm | Shape | What differs |
|---|---|---|
| **A monolith** | today's `planned`: one planner call writes the whole plan, repaired by edits | control; with the false prompt numbers removed (phase 1), so the arm is not judged on a defect |
| **B parallel** | one call writes a thin item list (ids, files, dependencies, one-line goals); one call per item writes its card, in parallel ([CLEAN_SLATE.md](../CLEAN_SLATE.md) option F, E4) | width without an architecture |
| **C blocks, reasoned** | architecture, then block plans one after another in dependency order, each seeing the signatures of the blocks it uses; lever and consolidation on | structure as a precursor, not parallel |
| **D blocks, parallel** (the hybrid) | C's architecture, then all block plans at once, interfaces settled by proposals | parallelism inside an architecture |

The comparisons that answer the owner's questions: A against C (shape), C against D (parallel planning inside blocks), A against B (parallel without
architecture). Each arm bundles several switches; [EXPERIMENTS.md](../EXPERIMENTS.md) allows that when it is labelled, so it is.

### 6.2 Fixed variables, fixtures and seeds

* Same build, engine profile, sampling, seeds (`seed=` in the profile; each call's seed is derived from it), budgets and build process for every arm.
  The rendered system messages of every arm and turn are recorded and diffed before the runs, and each promising arm gets three distinct paired iterations.
* **Engine**: the local 35B on the shared llama-server is the reference. A hosted-bridge run needs the owner to ask for that run, every time; such runs
  are machinery checks, not evidence.
* **Fixtures** of three sizes, all from a bare request: hello world in C++ (small: C should collapse to one block and add nothing), the scientific
  calculator as a web page (medium, the sandbox request), and the browser OS (large).
* **Seeds**: 5 per arm and fixture for the planning-only stage (a rough figure), 20 on the pair that stage selects.

### 6.3 Separating planning quality from execution noise

Two stages. **Planning only**: run just the plan stages; score every plan with the consolidation harness and the checks. No build noise enters. **Execution**:
for each arm take the planning seeds' plans and build each plan twice with different build seeds. The spread between builds of one plan estimates
execution noise; the spread between plans and arms, beyond it, is the planning effect.

### 6.4 Measures and graders

* **Primary (planning only)**: uncovered requirements, and unique traced units per requirement.
* **Primary (execution)**: requirements the integrated deliverable meets, graded from outside the harness: `validation/grade_run.py` and
  `validation/grade_blackbox.py` for the calculator; for the OS a per-requirement checklist written before any run (a new script in `validation/`, using
  the harness's DOM stub and static checks; anything needing a real browser waits for the owner's decision on that download). Hello world: the existing grade.
* **Secondary**: contradictions, duplication ratio, untraced units, valid-first-try; items passing their gates first time, attempts per item, ladder
  rungs, disputes and proposals, rework (items re-run after an interface change); planning calls and tokens, total calls and tokens, engine ticks; wall
  time as context only.
* Rates with 95 % Wilson intervals; a difference counts when the intervals do not overlap (`scenario compare`).

### 6.5 Decision rule

* After planning only: an arm goes to execution if, on at least two of the three fixtures, it has no more uncovered requirements than A and more unique
  traced units per requirement, and on hello world no more untraced units than A.
* After execution: C or D becomes the default of a real-model run if, on the medium and large fixtures at 20 seeds, it meets more requirements with
  intervals that do not overlap A's; or, if both saturate, meets as many with fewer total tokens. It must be no worse on hello world. Otherwise A stays, and
  the result and its cost are recorded in [EXPERIMENTS.md](../EXPERIMENTS.md).

### 6.6 Rough cost

Planning calls per run: A about 4 (one plan and repairs; up to 8 were seen), B about 15 to 25 on the OS (one per item), C and D about 15 to 25 on the OS
(an architect, 6 to 8 blocks, a few divisions, settlements and repairs), and about 2 to 4 on hello world. Planning only: 3 fixtures x 4 arms x 5 seeds = 60
runs, roughly 700 calls; at about 2,000 output tokens a call and 12 tokens a second over four slots, about 30 hours of engine time. Execution on the
medium fixture: 4 arms x 5 plans x 2 builds = 40 builds at 30 to 190 minutes each, so 20 to 120 hours; the large fixture only after the medium one
says it is worth it. Agents do not start these runs (STATUS section 7): the owner starts them, or a session the owner sends to run them.

## 7. Phases

Each phase writes its tests first, ends with the quick tier passing, and keeps new behaviour off by default.

| Phase | What | Files | Tests first | Acceptance | Leaves out |
|---|---|---|---|---|---|
| **0 measure** (no model calls) | the consolidation harness over saved plans | `include/sub0squad/plan_consolidate.hpp`, `src/plan_consolidate.cpp`, `src/cli_tools.cpp` (`plan consolidate`), `tests/test_plan_consolidate.cpp`, `tests/data/consolidate/`, `CMakeLists.txt`, `cmake/Layers.cmake`, `cmake/TestTiers.cmake` | section 5.7 | the report on the run's eight turns reproduces section 1's measurements (19 duplicate examples in turn 1, no rule lost from turn 3 to 4, the page decision lost by turn 4, the page, UI and documentation uncovered); byte-identical reruns | plan-3, any model call, any change to the planner |
| **1 honest limits** | every number in section 2 derived from the engine profile and the process, the prompt rendered from the same values, the size problem worded as a division request (behind `planning.lever`, off), per-turn consolidation in `planner.json`, folded included files | `src/planner.cpp`, `include/sub0squad/plan_checks.hpp`, `src/plan_checks.cpp`, `include/sub0squad/plan.hpp`, `src/plan.cpp`, `include/sub0squad/engine.hpp`, `src/engine.cpp`, `src/agent_card.cpp`, `src/briefing.cpp`, `tests/test_planner.cpp`, `tests/test_plan.cpp`, `tests/test_agent.cpp`, `docs/INTERVENTIONS.md` | the prompts rendered for two engine profiles differ only in derived numbers and never disagree with the checks; no problem text contains "keep it under" or "short"; a 7-item plan within the lever is accepted; a 9.6 KB test file under a smaller budget shows every test name; cutting copied examples does not lower a gate | recorded planner replies in `tests/data/` give the same plans; the contradictory prompt lines are gone, catalogued as an intervention with a detector (a prompt-consistency test) | hierarchy; the lever only rewords and records |
| **2 plan-3 facts** | the `facts` list, card rendering from fact ids, exact extraction | `plan.hpp`, `src/plan.cpp`, `src/plan_consolidate.cpp`, `src/plan_checks.cpp`, tests | plan-2 parses as before; plan-3 renders the same cards as its plan-2 equivalent; unknown references refused; consolidation of plan-3 is exact | the plan form is documented where it lives (`plan.hpp`; there is no `PLAN_FORMAT.md`) | prompts asking a model for facts |
| **3 architecture and blocks** | `architecture-1`, `block-plan-1`, the `blocks` process, the lever's division requests, `Plan::extended`, the integration block | new `include/sub0squad/architecture.hpp`, `src/architecture.cpp` (layer 2), new `src/block_planner.cpp` (layer 4, model calls through a `ChatFn` as `fork.cpp` does), `src/process.cpp`, `registry/processes/blocks@1.json`, `src/workflow.cpp`, `src/plan.cpp`, `tests/test_architecture.cpp`, `tests/test_planner.cpp` | recorded architect and block replies for the calculator and the OS give a valid merged plan; a request clause no requirement quotes is a problem; an unowned requirement goes to the architect; a block over the lever gets a division request worded as section 4.3 says; a single-deliverable harness without an integration block is refused | a mock-engine run of `--process blocks` from recorded replies reaches an integrated mock project (`test_executors` style) | interface settlement; model runs |
| **4 owners and interfaces** | proposals scoped to blocks, answered by the owner's call; interface versions and stale marking; owners answering their items' `CONCERN`s (switch) | `src/workflow.cpp`, `src/daemon_governance.cpp`, `include/sub0squad/workflow.hpp`, `src/block_planner.cpp`, tests | an accepted proposal re-plans the blocks that use the interface; a rejected one delivers its reason; a spent revisions budget becomes `rearchitect` of the block | the same mock run with a recorded interface dispute settles it | design revisits at the root (PROCESS_DESIGN section 8 rows beyond this) |
| **5 single deliverable** | the web harness's deterministic single-file assembly after integration | `src/harness_web.cpp`, `src/web_templates.cpp`, `tests/test_platforms.cpp` | an integrated multi-module project inlined into one `index.html` passes the same gate | the OS's integration block owns one file | other harnesses |
| **6 shootout** | section 6, planning only then execution | `experiments/` (driver and checklist), `validation/` (the OS grader), `docs/EXPERIMENTS.md` | the graders and the driver on recorded plans, no model | the result and its cost recorded; the default decided by the rule | |

Phase 0 needs no decision from the owner and costs no model calls; phases 1 to 5 need none either (recorded replies only); phase 6 needs the owner.

## 8. Risks

* **Cost.** More calls; on 5 to 8 tokens a second a hierarchy can cost hours. Blocks plan in parallel on idle slots, the architecture text goes first in
  every block prompt so the slot cache serves it, and the lever is derived so a small request stays one call.
* **Interface drift** between blocks planned apart (CONTEXT_AND_PLANNING's P3). The architecture names every interface once; consolidation flags
  contradictions; proposals settle them with versions.
* **A small model may not write a usable architecture.** Prose first, deterministic checks, repair by edits; if C fails at the architect on the 35B, the
  shootout says so and A stays.
* **Goodhart on units.** Units are never the decision alone; the primary measure is the graded deliverable.
* **Over-division of small requests.** The lever only acts above a size; untraced facts are reported; hello world is a fixture with its own rule.
* **Heuristic extraction errors** distort phase 0's numbers: hand-labelled fixtures, reported precision, then plan-3.
* **The integration block becomes the new monolith.** It is a block like any other and is divided when it crosses the lever.
* **Grading the OS** may need a real browser (a download): start with the DOM stub and static checks, and ask.
* **Overlap with work in progress**: phase 1 edits the lines of `src/planner.cpp` that another session is changing (slots, the bar), and phase 5 the web
  harness it is changing (the page item). Start each after that work lands.
* **Hosted results mislead**: none counts as evidence for a local model.

## 9. Decisions for the owner

| # | Decision | Recommendation |
|---|---|---|
| 1 | Add `blocks` as a separate process, or change `planned`? | A separate process, off by default, until the shootout decides. |
| 2 | The lever's default: derived from the reply budget (`auto`), or a fixed token number? | `auto`, overridable per process and per run. |
| 3 | Plan-3 facts written by the model (more structure per reply)? | Yes, optional beside plan-2, with valid-first-try measured in the shootout. |
| 4 | Keep any absolute guard? | Keep cost guards only (planning calls, wall time, revisions, a loop guard), each recorded when it acts; remove every detail cap. |
| 5 | The speedup bar in the blocks process? | Drop it there: width is reported from the block graph. Whether 2.0 stays for `planned` is the BACKLOG's open question. |
| 6 | A single-file deliverable: a deterministic inliner in the harness, or a model writing one file? | The inliner. |
| 7 | The OS as a shootout fixture, with its grader in `validation/`; may grading use a headless browser (a download)? | Yes to the fixture; start with the DOM stub and static checks; ask before any download. |
| 8 | Block owners answer their items' concerns during the build (more calls)? | Yes, behind a switch, measured in phase 4. |
| 9 | Engine time for the shootout (about 30 hours planning only, 20 to 120 more for execution on the medium fixture), local 35B only? | Approve the planning-only stage first; hosted-bridge runs only for checking the machinery, each asked for by you. |

## Done means

Phase 0's report reproduces section 1 from the saved plans with no model; the numbers of section 2 are gone from the code and prompts or derived from
the engine; the `blocks` process runs end to end on recorded replies; the shootout's result is in [EXPERIMENTS.md](../EXPERIMENTS.md) with its cost, and
the default follows its decision rule.

## Environment and constraints

The owner's standing rules ([STATUS.md](../STATUS.md) sections 6 and 7): nothing leaves the machine and frontier stays off; a hosted-bridge run only when
the owner asks for that run; no downloads or installs without asking; agents start no engine, daemon or real-model run; builds at `-j2`, one at a time;
commit as you go and confirm before pushing; never stop or retune the shared llama-server on port 8092.
