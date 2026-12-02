# Follow-up session: the unified workflow (one cycle for every discipline, the plan on the canvas, kept work)

Status: open (written 2026-12-01, Opus planning session): the design for the owner's review and **the one consolidated plan** of the owner's concerns of
2026-12-01. Nothing here is built. Backlog: every 2026-12-01 entry of [../BACKLOG.md](../BACKLOG.md) points here. Its phases are merged with the backbone
plan's ([canvas-backbone-adoption.md](canvas-backbone-adoption.md), "Order of work"). Detail that stays in the earlier designs, which this one
supersedes where they disagree: [plan-decomposition.md](plan-decomposition.md) (evidence of the second run, the inventory of numeric limits, the
consolidation harness, the shootout arms), [living-delivery.md](living-delivery.md) (evidence of the third and fourth runs, the review of where work is lost,
fault classes and signatures, the deficiency record, salvage, the micro ladder) and [generic-harness.md](generic-harness.md) (the topic inventory and the table of
daemon-driving mistakes). Evidence: the browser OS runs under `out/runs/web-os/` (local, not committed): `second`, `third`, `fourth` (hosted bridge) and `local1`
(the local engine, read while it was still running).

**Marks.** **[V]** verified, with a file and line or a run path (line numbers as read on 2026-12-01; Sub0Canvas at `5fecbb8`, braces@4); **[I]** inference;
**[U]** unknown. Every run cited is one run on one model: it says nothing about another model, and no rate.

## Goal

One way of working that resolves all of the owner's concerns of 2026-12-01 as one package: **one delegation cycle** that planning, architecture, design,
development, test and QA all use, with only the task differing; **the canvas as the one working surface**, where file, folder, view, line and block are
abstractions and a deliverable's physical layout is the harness's projection; **the plan as documents on the canvas**, not fixed JSON; budgets derived from the
engine with no hard numeric boundaries; work kept, faults recorded and arbitrated by a model, and results reported honestly; a generic harness with switchable
engine profiles and telemetry; a safer, cheaper daemon workflow; one canvas viewer. This brief designs and orders the work; it changes no code.

## 1. The owner's concerns and where each is resolved

Quotes are verbatim in [../BACKLOG.md](../BACKLOG.md) and in the earlier briefs; short forms here.

| # | Concern (short) | Resolved in | Phase | Groundwork |
|---|---|---|---|---|
| 1 | The Engines panel must be extensible: many inference options, not only llama-server | 11.3 (neutral snapshot, client floor, adapters) | U1 | GW9 | **Built in part (2026-12-02):** the portal's engine sample says `status` (`ok` | `not-reported` | `unreachable`) and its page shows "not reported" for a server that is up but answers `/slots` with another status; `engineProbeStatus` is pinned in `test_portal`. Not built: the neutral snapshot, the client floor and the adapter seam.
| 2 | Plan size refusal compresses instead of dividing; more detail through division; token lever; no hard numbers; A/B monolith, parallel, architectural blocks; a consolidation harness that removes duplication and infers new detail | 3 (the cycle), 7 (the lever), 14.3 (shootout arms A to D), plan-decomposition section 5 (the consolidation harness) | U0, U4, U8 | GW1b, GW2, GW6b |
| 3 | "at most 8 items" is the wrong sort of limit: more division is wanted | 7.1 (no detail caps; cost guards only); the prompt line that still contradicts it [V `src/planner.cpp:208`] | U0 | GW2 |
| 4 | Next priority: no project-specific assumptions (sizing, scope, topic); a parallelism ceiling the model reports, hard limit, justified serial for hello world, its own T0 exercise; a safer, token-efficient daemon workflow | 11.1, 7.3, 11.4 | U0, U1, U8 (T0 exercise) | GW1, GW7, GW10 |
| 5 | We own Sub0Canvas: make the fixes there, delegated to a Haiku or Sonnet worker by size | 13 (each gap a sized package) | U0, U3 | GW11 |
| 6 | Soft faults pass with a follow-up; discarding done work is a harness failure; a canvas layer for issues; planning is ongoing and code is its strong form; modularisation, shared components, dependency order; common blocks raised to a reshape; a SCRUM-like team of experts | 8, 3.7 (coherence and reconcile), 10 | U2, U5, U7 | GW5, GW6a, GW13 |
| 7 | Hello world by micro-delegation, a size-delegation lever at system-prompt level, auto-derived, pushed for the test to line and part-of-line grain | 7.2 (grain), 14.2 (fixture ladder) | U6 | GW12 | **Built in part (2026-12-02):** `tests/test_ladder.cpp` with `tests/data/ladder/l0-hello.plan.json`: hello world planned through today's planner with a scripted engine (a valid plan, one planning call); it asserts today's behaviour that U2 flips (two items, no recorded grain or ceiling). Not built: the run through the daemon with faults F1 to F9, and the L1 to L3 data. **L1 data written (2026-12-02):** `tests/data/ladder/l1-hello.pending.plan.json` (function grain: three items), valid, scaffold compiles, pending (`test_ladder`). L2 and L3 need the slot model and are not written.
| 8 | The plan failed on the same 16000 many times (refusal now removed) | 8.1 (S6: a harness limit never refuses a plan); fixture from the fourth run | U2 | GW5 | **Built in part (2026-12-02):** the local1 read-refusal fixture was already in `test_planner` (row 96); the 502 at the planner is now pinned in `test_ladder` (today: exit 2 at the first 502, one request, no plan). Not built: the 502 mid-ladder in a workflow, the pack class through a seam, the soft-check loop, the tester's read of an invisible module.
| 9 | Check for stale running or failed sessions, or wait for other work (contention) | 11.4 (preflight: stale state, held locks, engine busy; wait or refuse naming the holder) | U1 | GW7d | **Built (2026-12-01, the run-state half):** `sub0squad preflight [--engine ..] [--wait SEC]` runs `doctor`, then refuses (exit 1) naming what holds the machine: another build of the daemon, workflows or jobs running in this state directory, an engine with every slot busy (`--wait` polls, bounded). `test_e2e` pins busy and idle. Also (2026-12-02): a process holding `daemon.lock` while nothing answers is reported as a hung daemon (`test_e2e`); a dead process's lock needs no check, since the system releases it. `scripts/run-request.sh` calls it before `up` (2026-12-02; the script is syntax-checked only, since running it starts a real-model run, which an agent does not do). Other state directories (2026-12-02): with `SUB0SQUAD_HOME` set, preflight notes a sibling home whose `run-info.json` names a running process (`test_e2e`); the default home scans nothing, since its parent is the user's own directory. Done for the layout `out/runs/NAME` uses.
| 10 | Make a link failure shout and make an old build obvious | built: `cmake/CheckBuildCurrent.cmake`, `cmake/CheckNotInUse.cmake` [V generic-harness C]; the preflight reuses them | done; U1 | GW7d |
| 11 | Squad uses the latest Sub0Canvas via `CPM_Sub0Canvas_SOURCE` | done ([../STATUS.md](../STATUS.md) section 6) | done | |
| 12 | This run on the local Inkling 2 Mini at 127.0.0.1:8092; an easy hosted or local switch later | `local1` read (section 2); named engine profiles 11.2 | U1 | GW1a, GW8 |
| 13 | Who waives: a model arbitrator with the planning excerpt and the issue; self-healing by default; escalate when a heal is not viable and recurs | 8.3 (owner's decisions as settled; the rest proposed) | U2 | |
| 14 | 7,000 then 3,500 token caps: is the plan one document? Divide by skeleton, fold and split; the architect keeps it coherent | 2 (verified: yes), 3, 7.1 | U0, U4 | GW1b |
| 15 | The same delegation and split way of working for every discipline | 3.8 (the claim and where it breaks) | U4 | |
| 16 | The plan as a prose or plan layer on the canvas, not fixed JSON (potential major rework) | 5 | U3 | GW11 |
| 17 | Fit today's review tasks into the canvas backbone plan | 14 and [canvas-backbone-adoption.md](canvas-backbone-adoption.md) | all | |
| 18 | Run this planning session; start the groundwork once the plan lands | this brief; section 15 | | all |
| 19 | A file is less rigid on the canvas: file, view, line, block and folder are abstract; the squad works in one unified way and the layout is a harness detail; Sub0Canvas gaps delegated; temporary canvases with self-cleanup for working documents and notes; use and extend Sub0Canvas's own viewer instead of the portal's old one (**critical**) | 4, 9, 12.1, 13 | U3, U5 | GW11, GW14, GW15 |
| 20 | (later follow-up) The planned work graph shows work packages but no integrator or QA oversight; unclear whether such an item was planned | 12.2 (answered from source: not planned; what the graph will show) | U5 | |
| 21 | For the full backbone: test that every activity is canvas-visible (intermediate thinking, problem resolution and so on); a holistic code cleanup; control, test and bench layers | 12.3 (inventory, the three layers, the coverage test, the cleanup, size and retention) | B5 (with U5) | GW16 |
| 22 | The tester is openly defined with push back, delegating requests back for inclusion; all communication and flows are two-way and emphasised as such | 3.9 | U2 (first slice), U4, U5 | GW17a, GW17b, GW17c |

## 2. What the local run shows (`out/runs/web-os/local1`, read while running)

Engine `inkling=http://127.0.0.1:8092/v1,model=Inkling 2 Mini,ctx=94208,slots=1`, the run's `--max-tokens 24000` (`out/runs/web-os/run.sh`) [V]; the browser OS
request, process `planned`, fork executor. New findings, beside those of the hosted runs (living-delivery section 1, plan-decomposition section 1):

| Finding | Evidence |
|---|---|
| **The run's 24,000 never reached the planner.** The planner stage passes no `--max-tokens`, so the planner capped its reply at `clamp(ctx x 0.45, 2000, 7000)` = 7,000 and every turn with a document at 3,500, on a model whose reasoning counts against the reply | [V] `state/jobs/j-000001/run-1/spec.json` argv; `src/process.cpp:447`, `registry/processes/planned@1.json`; `src/planner.cpp:257`, `:363`; `include/sub0squad/engine.hpp:60` (completion tokens include reasoning) |
| **The planner was asked to plan the whole project in one reply**: turn 1 of both planner jobs was refused as "cut off at the token limit: make the plan smaller (fewer or shorter items and cards)" | [V] `j-000001` and `j-000002` `stderr.log` |
| **The prompt contradicts itself**: "There is no limit on the number of items, and more small items with full detail are wanted" and, two lines later, "Keep the whole reply SMALL: under about 2500 tokens ... Each work card at most about 1500 tokens" | [V] `src/planner.cpp:206`, `:208`, `:209`; `planner/conversation.md:39-40` |
| **JSON refusals in the failed first job**: turn 3 `INCOMPLETE_ARRAY_OR_OBJECT`, turn 5 `UNCLOSED_STRING`; 8 turns, 809 s, no valid plan | [V] `j-000001/run-1/stderr.log`, `exit.json` |
| **READ requests the planner does not offer**: four of that job's turns were `=== READ: plan.json LINES a-b ===` and nothing else, each refused as "the reply holds no edit blocks" | [V] `planner/turn-4.txt`, `-6`, `-7`, `-8` (left from the first job: the retry had 3 turns [I]); no READ handling in `src/planner.cpp` [V] |
| **The retry was accepted**: 3 turns (cut off; no item writes `index.html`; an edit), 558 s, 14,030 prompt and 16,724 completion tokens, 10 items, 5 ready at once on 1 slot | [V] `workflows/w-000001/planner.json`, `j-000002` |
| **The ledger records both planner jobs as 0 tokens** (the defect seen in the third run) | [V] `state/ledger.ndjson`, rows `j-000001`, `j-000002` |
| **Testers failed with "no reply was kept"**: `test-shell`, `test-page`, `test-games` attempt 1 (and `test-games` attempt 2): "6 call(s), 0 transaction(s) refused; last finish stop" | [V] `items/*/attempt-*/failure.json` |
| **Why, in `test-games` attempt 1**: plan turns alternate with reads of `src/games.js`, the module the tests are for, which is **not on the tester's canvas**; the agent's record shows 0 reads served. One read line held two requests (`=== READ: src/games.js ====== READ: src/games.js ===`) | [V] `items/test-games/attempt-1/conversation.md:53,271,492`, `agent.json` (`canvas.reads` 0). Sub0Canvas `parseReadRequests` skips the first request of such a line and reads the second as an outline request [V `lib/src/outline.cpp:235-256`]; that the path was then unanswered because it is not on the canvas is [I] |
| Other refusals: a skeleton with `constructor` declared twice; a skeleton cut off at the token limit; a skeleton with `export` inside a body; a tester gate "only 6 of 15 tests fail against the stub" | [V] `items/dev-apps/attempt-1`, `dev-special/attempt-1`, `-2`, `test-games/attempt-4` `failure.json` |

What it says: the hosted runs' main faults recur on a local model (the whole plan in one reply, a numeric limit the prompt states and the engine does not have,
a reading affordance that one role offers and another does not). What it cannot say: whether a divided plan would do better on this model (never tried), or any
rate. The run was still building when read.

### 2.1 The games tester, traced after it failed

`test-games` failed after five attempts, with frontier off. All [V] from `items/test-games/` and the sources unless marked.

| Attempt | What happened | Cost |
|---|---|---|
| 1 | Three plan turns, three turns that only asked to READ `src/games.js` (and once the DOM helper). Nothing written | 316 s; 10,701 in, 9,864 out |
| 2 (retry) | The same | 237 s; 10,995 in, 7,217 out |
| 3 (rearchitect) | Rewrote the work card. Its whole input was the old card: **no failure reason, no reply, no gate output, no worked example** | about 50 s |
| 4 | Wrote tests; refused at 0 of 8, 2 of 10 and 6 of 15 failing on the stub. Its READs were answered "not one of the files of this item" and logged as "2 region(s) shown" | 666 s; 24,459 in, 21,398 out |
| 5 (think, thinking on) | Refused at 8 of 17. The ladder was then spent | 2,037 s; 18,252 in, 36,516 out |

Without attempt 3 that is about 54 minutes of the one slot and 74,995 output tokens, about a third of the engine's output when the item failed (206,060).

**The check could not be passed honestly.** Four things that are each reasonable alone:
1. **The contract hides what it promises.** Pong exposes a score only, yet the paddle "shifts". Nothing states what ends a snake game or scores a point.
2. **The harness demands a quiet placeholder.** The planner is told every stub returns "a neutral value" and never throws, "so the tester's tests fail against it instead
   of crashing" (`src/planner.cpp`, `src/plan_checks.cpp`; the web check: "bodies that do nothing and never throw", `src/harness_web.cpp`). The planner's stub
   returns score 0 and status `'playing'`, **which are the correct starting values**.
3. **The gate wants 7 in 10 tests to fail on that stub** (`src/harness_common.cpp`). No behaviour the contract fully states differs from the stub, so [I] no test
   that keeps to the contract can fail on it.
4. **The rewritten card forbade the only way through** ("Do not invent unspecified rules (food, collision, scoring increments ...)") while keeping "tests fail
   against the stub".

**What the 8 failing tests were:** rules nobody stated (the snake dies within 5,000 steps one way; the pong score changes within 500 steps). Rerun by hand on
copies: on the stub, 9 pass and 8 fail, the gate's count; on a different, allowed implementation whose snake wraps at the walls, **the same 9 and 8**. Had the
tester reached 7 in 10 with more of these, the developer would have been held to invented rules. On a stub that throws, all 17 fail, so the file would pass
the gate, invented rules and all: **failing on a stub shows only that a test calls the module, whichever stub it is.** It does not show that the test is right.

**Also in the harness:**
* **A READ before the first file exists is not answered at all** (`src/canvas_agent.cpp`: reads need a file on the canvas). The worker is told "no transaction
  in the reply", with no reason, and asks again. This alone lost attempts 1 and 2.
* **The worker can never read the stub or the DOM helper**, while its task text says to "inspect the relevant implementation" for open behaviour.
* **The refusal gives a count only.** It does not say which tests passed on the stub or why that matters.
* **Failure reasons stop at the ladder.** Attempts 1 and 2 failed on reads; the response was a new card from a rewriter that could not know it.
* **Consequence:** `dev-games` can never start. The workflow carries other branches on, then ends `failed` (`src/workflow.cpp`), and `integrate` needs every item
  accepted, so [I] the accepted parts will not be composed into any deliverable.

**What it teaches the design:** a worker needs a way to say "this cannot be done as specified" (3.9); a check must be shown satisfiable, or yield to that
answer; whoever repairs a card must be given the evidence; every request gets a reply that says why; and one failed part must not leave nothing to use
(8.2). The 3.2 placeholder that raises `not implemented` would let this check pass and is no measure of a test either.

## 3. The one cycle

### 3.1 The unit of work: a part

A **part** is one block of one canvas document: a function or method in code, a heading section in a Markdown document, a test function, a test-plan case
section (section 4 says what a document is). Every part has:

* an **identity**: the block id the Sub0Canvas block index gives it (functions, and Markdown headings [V `lib/src/block_index.cpp:561-562`, `lib/src/blocks.cpp:392-441`]);
* **one owner**: a role call (a stance with "you own part X") that holds a write claim on the block while it works (Sub0Canvas `claims.hpp` [V]);
* an **agreement**: what its parent said it must be (a signature, a heading's first paragraph, the fact lines of section 5.2), written by the parent's owner;
* a **check**: how this part alone is judged (section 3.8), and the parent's composition check that judges it in place;
* a **state** in the `orchestration` layer: unwritten, outlined, written, committed-unjudged, accepted, accepted-with-deficiency, stale.

The root part is the request itself: its agreement is the owner's words (and the `clarified` answers), its owner the architect.

### 3.2 The steps

| Step | Who | What happens | Built today as |
|---|---|---|---|
| **1 outline** | the part's owner | writes its part as a skeleton: the children's places and each child's agreement (code: `@@ signature` lines; a document: one `## id` heading per child with its agreement paragraph and fact lines). The harness expands it: each child becomes an unwritten placeholder (code: a stub that raises `not implemented: name`; a document: a section holding only its agreement and the marker `(unwritten)`) | `expandSkeleton` for code [V Sub0Canvas `outline.hpp:49-62`]; nothing for documents |
| **2 fold** | the harness | renders each child's view: its own block open, its parent's agreement for it, its siblings as signatures or agreement paragraphs (folded), the requirement quotes it traces to, the deficiencies and proposals anchored to it, and read-only neighbours it may need (the module a test is for). Sized from the derived budget (7.1) | `sectionView` for code [V `outline.hpp:39`]; a forked section's view |
| **3 decide and delegate** | the owner, then the harness | for each child, the owner says in its outline reply **write** (fits one call under the lever and has a check) or **divide** (with a reason). A child over the lever (7.1) is divided whatever the owner said; a pinned grain (7.2) forces the floor. Each child becomes a part with its owner (a new call), admitted up to the effective parallelism (7.3) | the fork's sections (`src/fork.cpp:617-637` [V]); division only after failures (`src/architect.cpp` [V]) |
| **4 write** | each child's owner | writes its own block (a canvas transaction on its block only); may outline instead when its reply says it must divide (the recursion) | canvas and fork executors |
| **5 compose** | the canvas | the parent's document IS the composition: children land in place as transactions, refused or rebased on conflict naming the holder (Sub0Canvas `Canvas::apply` [V `canvas.hpp:73`]). A physical deliverable is a projection of the canvas (section 4), never a model's job | the fork's assembly; the integrator |
| **6 check** | the harness (and a gate job) | the child's own check, then the parent's composition check on the composed part (tests of the module; the consolidation report of a plan document; the whole product's acceptance at the root) | gates, plan checks, the integrator |
| **7 keep coherent** | each owner for its subtree; the architect for the whole | on every landing, reconcile (3.7): what landed against its agreement; a difference nobody depends on updates the agreement (code is the strong form); one a dependant relies on is a proposal or a deficiency routed to the agreement's author | nothing ([V] living-delivery section 7 is design) |

**What a child returns:** its block's text (one transaction), optional `CONCERN` and `PROPOSE` blocks (recorded before the reply is read, `takeConcerns`
[V `src/stance.cpp`]), and, when it divides, its outline instead of its body. Nothing else: no JSON, no summary of what it did (the canvas log says).

**When it stops:** a part is a leaf when its own writer can write it within the lever and it has its own check; or at the pinned grain floor; or when a cost guard
(planning calls, wall time) acts, which is recorded as a deficiency (`stopped-by-guard`), never as "done".

### 3.3 Dividing further

Division is the same step at every depth: an owner that cannot write its part within the lever writes its outline, and its children are parts. A plan's block
divides into sub-blocks exactly as a module divides into functions and a function (at statement grain) into slots. Depth is reported, never capped; the guard
against loops is the cost guard (the planning-call budget) plus a refusal of a division whose children are the parent restated (same agreement text).

### 3.4 A stuck part: classification, arbitration, escalation

When a part's writer cannot get past a refusal, the evidence (living-delivery 3.2 and 3.3: the signatures S1 to S6) classifies it first: **H** harness,
**I** infrastructure (pause, no attempt), **P** plan (the agreement cannot be met), **C** contract between parts, **M** model. Then (8.3): an H fault is
quarantined mechanically and stays loud; P, C and repeating M faults go to the **arbitrator**, whose input is the **planning excerpt** (the part's agreement
and its parent's section, as the fold shows them) and the **issue** (the refusal, what was tried, the signatures). Verdicts: heal (amend the agreement),
waive (accept with a deficiency), uphold (repair, with the reason in the card), escalate. **Escalation climbs the ownership tree**: the parent's owner (a
reshape of its outline), then the architect (a reshape of the architecture), then the owner of the project. Because every part in every discipline has a
parent agreement, the same arbitration serves a plan section the harness refuses, a test the developer disputes and a function that cannot be written.

### 3.5 Width

The children an owner outlines form a dependency graph (fact lines `Needs:`, section 5.2). The owner reports the **ceiling**: how many of its children can
really proceed at once, with its reason. The harness admits at most `min(ceiling, engine slots free, ready width)` (7.3).

### 3.6 Agreements between siblings

A sibling's agreement is visible to every sibling (folded); its body is folded too, and shown to whoever asks to read it (section 6; owner, 2026-12-01).
A child that needs a sibling's agreement changed writes a `PROPOSE` addressed to the agreement's author; its owner answers
in one call (accept: the agreement's version goes up and users are marked stale; modify; reject with a reason delivered as guidance). Two owners that cannot
settle go to their common parent's owner.

### 3.7 Coherence as work lands

* **Reconcile** after every acceptance (deterministic, no model): read what the code or document now declares (Sub0Canvas outline; `contractFunctions` in
  `src/contract.cpp` [V]) and compare with its agreement. Equal: nothing. Different and unused: the agreement follows the code (a silent revision). Different
  and used by a dependant: a `C` deficiency to the agreement's author.
* **Versions**: every agreement carries a revision; a part accepted against an older one is `stale`, re-gated (a gate job, no model call), redone only if it fails.
* **Reshape triggers** (to the subtree's owner, recorded with evidence): a cluster of deficiencies on one part; an accepted common-block proposal; a contradiction
  the consolidation report finds; an uncovered requirement; a part over the lever.
* **Common blocks** (living-delivery section 8): a worker's `PROPOSE: common <name>` or a mechanical duplicate found across accepted canvases becomes an item of the
  `proposals` layer; the owner of the common parent judges it; accepted, a new part is ordered ahead of the pending parts that would use it, and accepted users get a
  soft "migrate" deficiency, never a forced redo.
* **The architect** owns the root document, every interface agreement between top-level parts, and the reshape decisions those need. It is called only when one of
  the triggers above names its level: coherence is a duty with a subscription (its inbox, section 6), not a standing call.

### 3.8 Per discipline: only the artefact, the fold, the agreements and the checks differ

| Discipline | Artefact (canvas documents) | Fold (what a child sees) | Agreements | Checks: a part / the whole |
|---|---|---|---|---|
| Architecture | `plan/architecture.md`: requirements (each with a quote), parts (top-level blocks), interfaces, decisions | each part's section open, the others as their agreement paragraphs | interface names and owners; file and folder ownership; the requirement each part owns | a part: its fact lines parse, quotes are in the request / the whole: every request clause is quoted, every requirement owned once, interfaces closed, the graph acyclic |
| Design | `plan/<part>.md` design sections, and the code skeleton (`@@` lines, headers) | the part's interfaces open, the neighbours' signatures | signatures and data shapes | a part: the skeleton expands and compiles / the whole: signatures match the architecture's interfaces |
| Planning | `plan/<part>.md` work sections: goal, files, needs, facts, examples | the section open, the part's design and the siblings' agreements folded | the facts a tester and a developer will both be held to | a part: fact lines parse, examples well formed / the whole: the derived plan validates (`Plan::validate` [V]); the consolidation report (coverage, duplicates, contradictions) |
| Development | source files | one function open, the neighbours as signatures | the signature and the facts it implements | a part: compiles inside its region (`src/fork.cpp:757-761` [V]) / the whole: the module's tests |
| Test | `tests/<area>.plan.md` (one section per case), then the test file (one test per case) | the contract facts open, the module's skeleton read-only, never its bodies | the cases the plan promises; the facts each case covers | a part: the case fails against the stub / the whole: every fact covered by a case, every case by a test, the tester gate |
| QA | `qa/<area>.md`, one section per requirement, items in the `review` layer | the requirement, its parts' states, their deficiencies | the acceptance criteria | a part: the verdict cites its evidence / the whole: every requirement has a verdict; graded from outside (`validation/`) |

**Where the claim holds:** outline, fold, decide, write, compose, check, keep coherent, the lever, the grain, the ceiling, ownership, claims, deficiencies,
arbitration and escalation are one mechanism with one implementation; a discipline is a row of this table (data: a fold policy, an agreement form, a check).
**Where it breaks, stated:**
1. **Writing is a rule, not only a fold.** A tester writes tests and a developer writes code (catalogue rules; `src/plan.cpp` personas [V]): a write rule
   per discipline, kept as data in the same row. **Reading is not restricted** (owner, 2026-12-01): the fold chooses what is shown unasked, and whatever is
   asked for is given. A test is still derived from the contract, not copied from what the code happens to do.
2. **Some parts cannot be judged alone.** A statement slot, a design paragraph, a QA section: their own check is weak or none, so they are `committed-unjudged`
   until the composition check runs. The cycle allows it; the report names it.
3. **QA composes upwards.** Its whole-check is the product, which needs every other discipline's parts; it is the last consumer, not a parallel one.
4. **The root has no parent agreement:** its agreement is the owner's request, so the arbitrator may never heal it (8.3).

### 3.9 Every flow is two-way (concern 22)

Each edge the cycle draws downward (outline to part, agreement to writer, test plan to test, gate to attempt) has a return edge, and the return is a normal
result, not an error path.

* **Openly defined.** Every role's system message says what it receives, whom it can ask, how (`CONCERN` to question, `PROPOSE` to ask for something to be
  added), and what comes back. It is rendered from the same one table as the canvas operations (section 6), in every stance. It is the owner's direction that
  this is part of the role; its wording is still compared A/B (rendered prompts diffed).
* **A request has a life:** raised (kind, the thing it is about, evidence, what would settle it) -> **delivered** to the owner of that thing (the agreement's
  author; the planner or architect for a contract; the gate's owner for a check, which is the harness, so it becomes a catalogue row) -> **answered**:
  `included` (the agreement is revised, 3.7 versions, and whoever depends on it is marked stale), `declined` with a reason, or `passed-up` (3.4) -> the answer
  is in the requester's next fold. A request nobody has answered stays open on the graph and in the run report; it never ends as a clean pass.
* **Blocking or not** is the requester's claim. A requester that cannot go on says so and its part waits without spending attempts (8.2 keeps its work);
  otherwise it carries on with what it can do, and the answer reopens only what it touches.
* **No forced invention.** A check must accept "this cannot be done as specified, because ..., and here is what would make it possible" as a result that
  routes a request. It is not a failed attempt.
* **The tester, openly:** its piece is the tests AND the question of whether the contract can be tested. For every fact it owes a test or a request. A fact
  with no way to observe it (local1: the paddle shifts, and no getter shows it) is a `missing` request to the contract's owner for an observable, not a
  reason to invent an assertion. The stub check counts facts covered by a test that can fail, and facts under an open request are listed apart; the fixed
  share of tests that must fail goes.

**First slice (U2, before the full cycle):** the same loop with today's parts: the tester raises on the workflow's request records, one planner call answers
by amending the item's contract (the plan amendment the workflow already makes) or declining, and the tester's next attempt carries the answer.

**First slice built (GW17c), off by default** (`leaf.allow.requests` in the process file). A tester attempt that failed and had raised a concern (any kind but
`better-idea`) reports it as its job's result, so it reaches the journal. The engine records the decision `request`, raises a `question` request from that item,
and starts an `answer` job: the card rewriter's job in a new mode, given the card with its worked examples, the request and the latest failed check. It includes
(a new card, in the same override file a rewrite uses) or declines with a reason. The answer is recorded on the request as `planner` and reaches the tester,
and the items that depend on it, in their next prompt. Neither the asking attempt nor the answer job spends a rung; two requests per item, then the ladder
decides as before. If the planner gives no answer the ladder goes on, the request stays open, and a run that then succeeds says "NOT a clean pass".
Not yet: requests from developers or about anything but the asking item; requests from an attempt that passed; the share of tests that must fail on the stub is
unchanged; `PROPOSE`; delivery by owner (every request goes to the planner's job); no real-model run has used it.

## 4. The canvas as the one working surface (concern 19)

> Also for the perspective of the Sub0Canvas a 'file' is less rigid, as the 'single html file' rule on the existing plan doesn't fit without proper
> Sub0Canvas concepts applied - this is a critical aspect that a file/view/line/block/folder are abstract so it should be possible to have the squad stick to
> working in a unified file manner - it becomes a harness detail abstraction etc. There will liekly be requiremnts and work to be delegated to improve the
> sub0canvas as/if gaps are identified. This may also need extension to consider canvas temporary and self-cleanup for working documents, temporary notes and
> so forth which could be needed for tracking work progress. The portal currently embeds an old concept of the canvas viewer - the canvas project has its own -
> we should use and extend as needed as to unify the apporahc.

### 4.1 Today: the file is the unit of everything [V]

* An item owns a list of **paths** (`WorkItem::files`, disjoint across items: `include/sub0squad/plan.hpp:41`); a gate names test **files**; a dependency means "the
  other item's files are accepted" (`src/harness_common.cpp:455`, `src/workflow.cpp:718`); conflicts are refused by path in validation (`src/plan.cpp`).
* The web harness refuses a plan with no developer item writing `index.html`, and for a single-file request asks that "one item writes all of index.html with its
  CSS and script embedded, and it loads no module" (`src/harness_web.cpp:177-182`). One item then owns the whole deliverable: the monolith the cycle exists to
  avoid. Plan-decomposition proposed an inliner after integration (its phase 5); it is not built.
* The integrator's serve check follows what the page loads (`src/harness_web.cpp:229-232`); stubs are per file (`:170-175`).

### 4.2 The design: work on canvas blocks; the deliverable is a projection

* **Workers address blocks, never physical files.** The unit of ownership is a part (a block id, or a subtree of blocks); a file is one kind of container, a folder a
  prefix of paths, a view a rendering, a line an address inside a view. An item's allowlist becomes a set of parts (with their containers), checked by the canvas
  claim on each block (Sub0Canvas `claims.hpp` [V]: block claims follow merges and splits).
* **Canvas documents are organised for the work**, one container per natural unit: `src/os/wm.js`, `src/os/apps/notes.js`, `src/os/style.css`, `src/os/shell.html`. A
  request for "a single HTML file" is a **projection rule** of the deliverable, not a plan rule: the harness's projector composes the canvas containers into
  `index.html` (style and script elements embedded, modules inlined in dependency order) deterministically, and the gate and the integrator judge the projection.
  The same canvas could be projected as separate files for another request. No model writes the monolith and no planning rule mentions it.
* **The projection is a source map.** Every byte of a projected file records the canvas block and revision it came from. A check that runs on the projection (a
  browser test, a syntax error at `index.html:812`) is mapped back to the block that wrote line 812 and becomes an `issues` item anchored there, so the fault
  lands on its owner and the arbitrator sees the right excerpt. A fault in projector-written bytes (the joins, the wrapper) is H by signature S1.
* **Address stability:** parts are addressed by block id and name (`SYMBOL id`), never by line; line numbers appear only in a view and are re-derived each
  turn. A projected file's line numbers are never shown to a worker as an address.
* **Composition order and dependencies** come from the agreements (`Needs:`), not from file names; the projector's order is the dependency order, and a cycle is
  a planning problem raised to the owner.

Today's per-file assumptions and what replaces each:

| Assumption [V] | Replaced by |
|---|---|
| item file lists, disjoint by path (`plan.hpp:41`, `plan.cpp` validation) | a part set per item, disjoint by block claim; a file is the container of its parts |
| "one item writes all of index.html" (`harness_web.cpp:177-182`) | the projection rule `single-file` of the web harness; the check is that every requirement is reachable in the projection |
| gates name test files | gates name test parts (a test section or a test function) in their containers; the harness projects them to runnable files |
| contract sections per function declaration of a file (`src/fork.cpp`) | parts with agreements; the fork's sections are the code case of parts |
| the integrator composes accepted files | the projector composes accepted parts; the integrator gates the projection |
| dependencies wait on accepted files (`harness_common.cpp:455`) | dependencies wait on accepted agreements (a dependant may start on an agreement with a deficiency that blocks nothing it uses, living-delivery 5.5) |

### 4.3 What Sub0Canvas has and lacks for this [V unless marked]

| Need | In Sub0Canvas today | Gap (work package in section 13) |
|---|---|---|
| a file as one container among many | `Canvas` is a flat map of path to revisions (`canvas.hpp:63-92`); `QueryDocument` keeps a folder tree for queries (`query.hpp:83-89`) | none for the squad's use; folders stay path prefixes |
| HTML with embedded CSS and JS as one document | `.html` is not a known extension, so the brace fallback outlines it (`lib/src/blocks.cpp:454-466`): no element or embedded-script blocks. Injections are designed only (BLOCK_DISCOVERY.md, tree-sitter row) | **CG4** an HTML provider with embedded `<script>` and `<style>` regions as child blocks (or keep HTML out of worker documents: 4.2 makes the containers separate, so this is needed only for checks mapped onto a projected page) |
| a composed or virtual document (a projection of several containers, with a source map) | none | **CG5** a projection: an ordered composition of blocks into one text with a map from every output line back to (path, block id, revision) |
| views of a Markdown document by heading | the `markdown@1` provider exists, headings are blocks; but `foldedView`, `sectionView` and `answerRead` take `bool python` and use the brace heuristic, not the path's provider (`outline.hpp:35`, `:39`, `:47`) | **CG1** path-based views and reads |
| nested sections | `markdown@1` headings are a flat list whatever their level (`blocks.cpp:433-437`) | **CG2** nesting by heading level |
| addressing a section by name | `SYMBOL` takes one whitespace token (`lib/src/canvas.cpp:308-309`) and matches the text after the last `:` (`canvas.cpp:80`) | convention: a heading's text is the part id alone (`## dev-fs`), title on the next line; **CG3** tests that pin it |
| a part not yet written (a plan names `term()`) | name anchors designed (BACKBONE.md 3.2, slice B4) but `Anchor` has no `name` (`layer.hpp:12-21`) | **CG6** name anchors |

## 5. The plan as documents on the canvas, not fixed JSON

### 5.1 What a plan is

A plan is a set of Markdown documents on the run's canvas, written and edited with the same forms as code: `plan/architecture.md` (the root) and one
`plan/<part>.md` per top-level part, each section a part of the cycle. A small example of one work section:

```markdown
## dev-fs
File system module: paths, folders and the capsule format that saves the whole tree.
Persona: developer
Parts: src/os/fs.js
Needs: test-fs
Covers: R7, R8
Tests: tests/fs.test.mjs
Example: pack({}) = "CAPSULE1|00f8|{}"
Example: splitPath('/a/b') = ['a', 'b']
Every function returns a new state and never mutates its input. ...
```

### 5.2 The typed facts the machine still needs, and where each comes from

| Fact | Derived from | Checked by |
|---|---|---|
| item id | the section's heading text (a block of `markdown@1`) | unique within the run's plan documents |
| role (persona) | a `Persona:` fact line, or the document's discipline | known persona |
| what it may write | `Parts:` (containers or block names); later the block claims the harness takes | disjoint claims |
| dependencies | `Needs:` lines; also stored as `blocks` links between plan items | known ids, acyclic |
| requirement traces | `Covers:` lines; stored as `implements` links to requirement items of `plan/architecture.md` | every requirement covered |
| gate | `Tests:` lines plus the discipline's gate kind from the harness | the harness knows the kind |
| examples and rules | `Example:` lines; the prose is the contract | consolidation (duplicates, contradictions: plan-decomposition 5.4) |
| owner | the write claim on the section, recorded in the `orchestration` item | one holder |
| state, revision | the canvas revision of the section; the `plan` layer item's state | |

A fact line is `Key: value` on one line, keys from a small closed list, case-insensitive, lists comma-separated. A deterministic **projector** reads the documents'
outlines and fact lines and builds the existing `Plan` struct as derived data (so `Plan::validate`, the lint, the workflow and the harnesses keep working
unchanged at first), and the `plan` layer items (key `plan/<workflow>/<id>`) with their links. Nothing in the plan is model-written JSON.

### 5.3 How small models write it reliably

* **No document-wide syntax**: a broken fact line is one refusal naming that line in that section; the rest of the section and the document stand. There is no
  closing brace a cut-off can lose (local1's `INCOMPLETE_ARRAY_OR_OBJECT` and `UNCLOSED_STRING` cannot occur).
* **No line numbers**: a writer edits its section with `=== EDIT: plan/os.md SYMBOL dev-fs ===` (the whole section); the harness lays out the headings (the
  outline step), so the model never creates structure it must later address by line.
* **One section per call** when the lever asks (section 7): a plan larger than any reply is many sections written by many calls (concern 14).
* **Tolerant reading**: unknown keys are prose; a misspelt known key (`Need:`) is a refusal with the right spelling; an `Example:` without `=` is a refusal.

### 5.4 Migration and what is deleted

1. U3a: the projector and the plan documents, with the JSON form as a second arm (`planning.form = json | canvas`, off by default); the planner prompt's
   document form rendered from the same key list the projector reads.
2. U3b: A/B on the fixture ladder (14.2) and the calculator, same seeds (14.3 arm E).
3. When the canvas form is no worse on hello world and better or equal on the calculator: it becomes the default and the JSON form is **deleted**: the
   plan-2 prompt section (`src/planner.cpp:190-196` [V]), the JSON mends and `repairJson` uses for plans, repair turns that edit numbered `plan.json`, the
   planner's "the reply holds no edit blocks" path, `docs/calculator-*.plan.json` (re-written as `.plan.md` fixtures), and plan-decomposition's `plan-3` facts.
   `Plan` stays as the internal derived struct until the cycle (U4) replaces its readers with parts; `Plan::toJson` stays only as a record format of what ran.

## 6. Canvas operations, offered the same way to every role

One affordance table, rendered from one source into every role's system message (planner, architect, owners, testers, developers, the arbitrator), so no role
offers less and no wording drifts:

| Operation | Form | Today |
|---|---|---|
| view | the harness's folded rendering of the role's fold (given, not asked) | per executor, different wording |
| read a part | `=== READ: <container> SYMBOL <id> ===` | workers only; not the planner [V local1] |
| read lines | `=== READ: <container> LINES a-b ===` (lines of the current view only) | workers only |
| outline of a container | `=== READ: <container> ===` | parsed by Sub0Canvas [V `outline.cpp:255`]; whether answered depends on the executor |
| read a layer item | `=== READ: ISSUE n ===`, and the same for `DEFICIENCY`, `PROPOSAL`, `PLAN` | `ISSUE` only (canvas executor) |
| write a part | `=== EDIT: <container> SYMBOL <id> ===` (replace or create) | code only in practice |
| write lines | `=== EDIT: <container> LINES a-b ===`, `AFTER n` | yes |
| outline children | the same EDIT, with `@@` lines (code) or `## id` headings with agreements (documents) | `@@` skeletons only |
| new container | `=== FILE: <container> ===` | yes |
| raise | `=== CONCERN ===`, `=== PROPOSE: ... ===` | CONCERN only |
| a working note | `=== NOTE ===` (section 9: a temporary, scoped note) | none |

Rules that are the same for every role: several requests on one line are split (local1); **a read of anything on the project's canvas is answered with it**
(owner, 2026-12-01), and a read that names nothing there is answered with what there is; no read is ignored; reads do not use a turn; the read allowance is a
cost guard recorded when it acts. What is outside the canvas (the host's files, the outside graders) is not readable.

## 7. Budgets and the delegation record

### 7.1 Budgets derived from the engine

The engine profile (11.2) gives `ctx` (per slot), optional `reply` (the server's or provider's reply limit), optional `reasoning` (the server's reasoning budget, or
`auto`), and `slots`. For every call the harness derives:

* **reply budget** = `min(reply, ctx - prompt - margin, run's --max-tokens)`; on a model that reasons, `visible = reply budget - reasoning reserve`, the
  reserve measured from the engine's reported reasoning (`ChatResult::reasoningChars` [V `engine.hpp:60`]) or the server's budget;
* **context budget** for the fold = `ctx - reply budget - system - card`;
* **the division lever** `divideAt` = a share of the *visible* reply budget of the call that would write the part (`divideAtShare`, a calibration, overridable;
  or an absolute token count). A part whose estimated size crosses it is divided (3.3); the message asks for a division and never for less text.

Every number a prompt states is rendered from this one record, so the prompt cannot disagree with the checks (a prompt-consistency test). Cost guards stay, named
as cost guards and recorded when they act: planning calls, wall time, read allowance, revisions budget, waiver budget. No limit on detail, items or depth remains
(plan-decomposition section 2 is the inventory each number is removed from).

### 7.2 The delegation grain

`delegation.grain`: `auto` (default) | `whole` | `module` | `function` | `statement` | `expression` (living-delivery 9.1). `auto`: the owner chooses the coarsest
grain at which each part fits one call under the lever and has a check, and reports it with its reason. A pinned grain (a test, `--grain statement`) is stated in
the system prompt as one rendered paragraph and enforced on the outline. Hello world with `auto` is `whole`; pushed, it is micro-delegation (concern 7).

### 7.3 The parallelism ceiling and justified serial

The owner of a part reports `ceiling` for its children with its reason; the harness admits `min(ceiling, free slots, ready width)` and never more (a hard limit,
concern 4). A ceiling below the ready width needs a reason (recorded); a ceiling above it is cut to it and noted. **Justified serial** is `ceiling: 1` with a reason,
accepted in the same turn. Reporting 1 cannot avoid division: division follows the lever (size), the ceiling only limits concurrency. The speedup bar and its
Monte Carlo stop being a gate (`--min-speedup` deleted); the lint's slot-fill report stays as evidence in the record.

### 7.4 One record

Each outline writes one `delegation-1` decision, journalled with the brief: `{part, grain, grainReason, ceiling, ceilingReason, divideAt, derivation{ctx, reply,
reasoning, visible, share}, children[{id, write|divide, reason}], pinnedBy}`. Grain says what a unit is, the lever refines a unit that is too big, the ceiling
says how many run at once: one record, three forces, no competing bars.

## 8. Faults, kept work, deficiencies, arbitration, honest results

The mechanisms are living-delivery's; this section fixes how they fit the cycle and what is settled.

### 8.1 Classes and signatures

H, P, M, C, I with signatures S1 (the error is in harness-authored text, which now includes projector-written bytes), S2 (invariance), S3 (breadth), S4 (the
model's text passes alone), S5 (infrastructure), S6 (a harness limit, not a defect) (living-delivery 3.1 to 3.3). S6 covers the fourth run's eight size
refusals (concern 8) and local1's cut-off plans: a plan whose only problems are soft proceeds with its best version and a deficiency, never with nothing.

### 8.2 Kept work

Living-delivery section 4: the best refused candidate per part; tests run on what is accepted when a part is missing (`PARTIAL: 37 of 41`); a division inherits
the parent's accepted parts (the fork joins the other executors); a division never answers an H fault and may not contradict accepted tests; infrastructure
faults pause instead of costing attempts; a salvage report at every stop. In the cycle, salvage is natural: a part is a block, a division is an outline over the
same blocks, so accepted children are kept by identity.

### 8.3 Arbitration

**Settled by the owner (living-delivery 3.6):** a fault from an agent planner's mistake that the worker cannot satisfy needs no user validation to waive; a model
arbitrator judges it with the planning excerpt and the issue as input; self-healing by default; escalation when a heal is not viable and recurs.
**Proposed here** (open, section 17 decision 3): the arbitrator is a fresh call (its own context); verdicts heal, waive, uphold, escalate; a heal is proved by the
same checks and gates; escalation climbs the ownership tree (3.4); it cannot pass a hard fault, change accepted tests or change the owner's request (a heal
that would is not viable, so it escalates); an H fault's waiver never closes its harness-defect row; I faults are never arbitrated; it costs nothing on a run with
no stuck part.

### 8.4 Deficiencies and honest results

The `deficiency-1` record (living-delivery 5.1), journalled as the truth and projected to a `deficiencies` layer once the store exists (U5); before that a
`deficiencies.json` projection and the portal's view. `succeededWithDeficiencies` and `paused` states, distinct exit codes, a report whose first line says
`ACCEPTED WITH N DEFICIENCIES (k harness defects)`, graders and tier gates that never count a deficiency as a pass (living-delivery 5.4).

## 9. Working canvases: temporary documents with self-cleanup (concern 19)

Workers and owners need scratch: a plan turn's notes (today's `=== PLAN ===`, carried in memory by `src/canvas_agent.cpp:851-863` [V]), a progress list, an
owner's working outline, a reconcile diff. Today these live in conversation text and vanish, or are written as files nobody reads.

| Scope | Lifetime | Holds | Promoted before cleanup |
|---|---|---|---|
| turn | until the next turn | the reply's plan, read answers | nothing (it is carried once) |
| attempt | until the attempt ends | `NOTE`s, the best refused candidate, a scratch clone of the view | refusals and candidates to the attempt record; a note naming a defect becomes a deficiency |
| part (item) | until the part is accepted | the owner's working outline, progress notes | the final agreement to the plan document; open notes to deficiencies or proposals |
| run | until the run ends | the progress board, arbitration drafts | every decision to the journal; open items to the salvage report |

**Rules:** nothing durable lives only in a temporary scope (a deficiency, a decision or accepted work is promoted first, by a deterministic step); cleanup is done by
the harness at the scope's end, recorded as one event per scope (`dropped` with reason `scope-ended`), never by a model; a crash or budget stop leaves temporary
items in the log, and resume either re-attaches them (the scope is still open) or promotes and drops them (the scope ended); temporary items are tagged and hidden
from durable views by default.

**What exists in Sub0Canvas [V]:** a session's pending edits in a `ScratchLayer`, never logged (`view.hpp:214-230`, `session.hpp:208-215`); scratch clones of a view
(`ForkOptions::withPending`, `session.hpp:162-171`); session expiry by an idle limit (`SessionLimits`, `Workspace::sweep`); claims with a time to live
(`claims.hpp`); `private/` tag prefixes hidden from queries unless named (`store.hpp:165-167`); an item state `dropped`. **What it lacks:** a scope or lifetime on
layer items and documents (a temporary document that the store drops at its scope's end with an event, and a promotion step that moves an item to a durable layer
keeping its key and links): **CG7**.

## 10. Roles: a SCRUM-like squad without paid ceremony

| Role | In the cycle | Model calls |
|---|---|---|
| Product owner | the owner: the request, clarified answers, accept-as-known, escalations that reach the top | 0 |
| Architect (overseer) | owns the root part and the top-level interfaces; coherence for the whole; reshapes on triggers | one outline call at the start; then only on a trigger |
| Part owners (experts) | own a subtree: outline, decide write or divide, answer proposals and concerns from their children | one call per outline, per proposal |
| Writers | leaf parts: code, tests, plan sections, QA verdicts | one per write and repair |
| Arbitrator | a stuck part's verdict | only when a part is stuck |
| Scrum master | the harness and daemon: folds, admission, mends, fault signatures, pauses, cleanup | 0 |

A sprint is a wave of ready parts up to the ceiling; its review is the composition check plus reconcile (deterministic); stand-ups are inboxes (subscriptions on
the layers an owner owns); a retrospective is the harness's draft catalogue rows and the scorecard. Any further ceremony is a model call that needs an A/B first.

**Hello world stays cheap:** the architect's one call outlines two parts (tester, developer) with `grain: whole, ceiling: 1` and a reason, and, because both fit
under the lever, writes their sections in the same reply (the outline step may write leaves inline). Then one tester call and one developer call: three calls,
the minimum today, with no arbitration, no reshape and no manager call.

## 11. Generic harness, engine profiles, telemetry, daemon safety

### 11.1 No project-specific assumptions

Generic-harness part A's inventory (topic, size, scope) stands as the list. A test fails when shared code names a fixture's topic, with an allowlist of today's
offenders that may only shrink (as the layering test's tolerated list). Behaviour first (the integrator's `build/calc_cli '2^3^2'`, triage's word lists), then prompts
(the calculator teaching example), then sizes (section 7).

### 11.2 Engine profiles: one word to switch

Named profiles in `registry/engines/<name>.json` (shared, committed, no secrets) and an optional user file: `endpoint`, `model`, `kind`, `ctx`, `slots`, `reply`,
`reasoning`, `offMachine` (true for any hosted model or bridge), `telemetry` (adapter name, default `probe`). `--engine local` or `--engine haiku`; the long inline
form stays for tests. A run with `offMachine` refuses to start unless the owner's per-run go-ahead is given on the command line (`--allow-off-machine`), and the
ledger and the report say "prompts left the machine" (today any loopback engine is `local` and "nothing was sent anywhere": [V] `src/cli_project.cpp:160`).

### 11.3 Engine telemetry for any inference option

As proposed in the backlog entry: one neutral snapshot with every field optional and "not reported" for unknowns; a floor the squad's own client measures for any
OpenAI-compatible engine (health, requests in flight, token rates, time to first token); adapters for what only a server knows (llama.cpp first, moved as it is;
one second adapter for the engine the owner runs next); the same adapter answers capacity for planning, so the portal and admission cannot disagree
([engine-capacity-discovery.md](engine-capacity-discovery.md) folds in here).

### 11.4 The daemon workflow: safe and cheap

Generic-harness table C, plus concerns 9 and 10: `project wait` on an unknown id fails at once listing the known ones; `down` ends every job and child it started and
says which; the bridge exits with its parent; a committed runner script that stops on a failed `do`, closes standard input and never pushes; compact `project status`
(state, items, turns, calls, spend, calls left, the last problem; details on request). **The preflight** (`sub0squad preflight --engine NAME`): the binary is current
(`CheckBuildCurrent`), not held (`CheckNotInUse`), no daemon of this state directory is running or stale (`run/daemon.lock`, `control.sock`), other state
directories' running or failed runs are listed, the engine answers, its slots are free or busy (telemetry): **wait** (bounded, printing who holds it) or **refuse**
naming the holder. Every mistake gets a catalogue row with a detector and a fixture ([../INTERVENTIONS.md](../INTERVENTIONS.md)).

## 12. One canvas viewer, oversight on the graph, every activity on the canvas (concerns 19, 20, 21)

### 12.1 One canvas viewer (concern 19)

*Later the same day: [canvas-front-door.md](canvas-front-door.md) (for the owner's review) goes further, with the viewer as the shell; its section 9 lists what
it supersedes here and elsewhere.*

**Today [V]:** the portal embeds its own canvas viewer (`web/portal.js:423-560`: reads `canvas.json` and `canvas/<path>.rN` from an attempt, polls every second, shows
one file at one revision and the log); Sub0Canvas has its own viewer (`index.html`, `src/view.js`, `src/model.js`, tests `test/*.test.js` run by `npm test`) that reads
`layers/turn-N.json` and accepts a bundle by URL (`?bundle=`, `src/view.js:624-626`).

**Design:** the portal serves Sub0Canvas's viewer (its files, from the local checkout the build already uses, embedded at build time as the portal's page is today)
and points it at the attempt's layered document through a read-only, loopback URL; the portal keeps the workflow overview, the inbox of requests and deficiencies,
the engines panel and the archive, and links into the viewer for any attempt, part or layer item. (Which of those pages survive is open: the old portal needs no legacy support (owner, 2026-12-01), and how it becomes a view on the canvas is its own design task: [canvas-front-door.md](canvas-front-door.md) 2.1, for review.) What the Sub0Canvas viewer lacks for this is added there:
**CG8** live follow of an attempt in progress (re-fetch the newest turn; the portal's one-second poll), **CG9** the squad's layers rendered (deficiencies,
proposals, plan, orchestration) as generic layers with their `layerMeta`, **CG10** a deep-link scheme (MOCK_SQUAD.md 7 item 6 already plans one). Then the
portal's canvas viewer is **deleted** (`web/portal.js` canvas section, its HTML, `test_portal_page` cases moved to the viewer's own tests). The portal's
guarantees stay: loopback only, read-only, nothing fetched from the network.

### 12.2 Integration and QA oversight on the work graph (concern 20, a later follow-up)

> For a later follow up - I should note that the current daemon planned work splits out to work packages but the work graph has no integrator/qa oversight
> visible on the graph. If such an item was planned is unclear.

**Answered from source [V]:** in the `planned` process nothing like it was planned. Its stages are `plan` (the model planner), `build` (the items) and
`integrate`, a stub-tier tool job `harness:integrate` with no model (`registry/processes/planned@1.json`). The only QA step in any process is the `review` stage of
`reviewed@1`, a rule-based scan (duplicated code, a helper declared twice, long functions) that "never changes acceptance" (`src/process.cpp:430-436`,
`include/sub0squad/qa.hpp`); `planned` does not include it. The planner's prompt asks for tester and developer items only (`src/planner.cpp:203-206`); an
`integrator` persona appears only as the container of a division (`src/plan.cpp`, `web/portal.js:117`). The portal's graph draws a planning node and the plan's
items (`web/portal.js:293`, `:365`), never the stages, so the integration job is not on it, and there is no coherence owner anywhere to draw.

**In the unified workflow:** the graph is drawn from the `orchestration` layer (backbone B4), whose nodes are parts, so oversight is on it by construction: the
**architect** as the root node (its coherence duty and the reshapes it decided), each **part owner** as a container node over its children, the **composition
check** of every container (the integration of that part, and at the root the integration of the product, with the projection of section 4) as that container's
own state, the **QA** parts (3.8) as nodes that depend on the parts they judge, and the **arbitrator's** verdicts as marks on the parts they concern. A plan that
has no QA part for a requirement is an uncovered requirement (a deficiency), so "was it planned?" is answered on the graph. Built in U5, after B4.

### 12.3 Every activity on the canvas (concern 21)

> For the full canvas backbone we should add that we shall need to test that every activity is canvas-visible, be it intermediate think, problem resolution
> etc - current canvas view some work is not visible as it sits outside a node/canvas so we should ensure that there is a hollistic code cleanup and control,
> test, bench layers.

**What sits outside any canvas today** [V from the run trees under `out/runs/web-os/local1/state/` and `third/state/`, and the named sources]:

| Activity | Where it is now |
|---|---|
| planner turns, its prompts, replies and refusals | `workflows/<w>/planner/conversation.md`, `turn-N.txt`, `planner.json`, `doc/turn-N/plan.json` and `src/` (snapshots of files, not canvas revisions) |
| a worker's prompts, replies, reasoning text and verdicts | `items/<i>/attempt-N/prompt.txt`, `reply-N.txt`, `conversation.md` (one per section in the fork: `conversation-<name>.md`); reasoning is kept only in the conversation text (`ChatResult::reasoning`, `include/sub0squad/engine.hpp:61`) |
| think and plan turns | the canvas executor's carried plan, in memory and in `conversation.md` (`src/canvas_agent.cpp:851-863`) |
| refused, unreadable and empty replies | `conversation.md` verdicts and `failure.json`; the canvas holds only committed transactions (`canvas.json`, `canvas/*.rN`) |
| issues seen by a worker | `layers/turn-N.json` only when the issue layer is on and only in the canvas executor (present in `test-games/attempt-4`, absent in the fork's `dev-shell/attempt-1`) |
| a fork's skeleton, sections and rounds | `fork.json`, `conversation-skeleton.md` |
| gate runs and test results | `gate.txt`, `failures.txt`, `out/` |
| ladder decisions, disputes, divisions, rearchitect, escalations, guidance | the journal (`journal/journal-*.ndjson`), `dispute.txt`, `failure.json` |
| mends applied, concerns raised | the mend log in the attempt; `concerns.md` |
| model calls' cost and timing | `ledger.ndjson` (with the planner's tokens missing), `agent.json`, job `events.ndjson`, `stderr.log`, `stdout.log`, `shim.log` |
| live streaming | `live.txt` (read by the portal) |
| integration and QA | the integrate job's log; the `review` stage's log |

**The rule:** every model call and every harness decision of a run is an item reachable from a part node of the `orchestration` layer. The journal stays the
truth for job state (backbone decision); every journal decision is also an item linked from its part, so the two are joined, never merged.

**Three layers (in the store of B3 and B4):**

| Layer | One item per | Holds | Links |
|---|---|---|---|
| `control` | model turn (any role), harness decision (admission, ladder rung, division, mend, quarantine, pause, cleanup), arbitration verdict, escalation, reconcile | kind, role, the prompt by content id, the reply, the reasoning text by content id (retention below), the verdict (accepted, refused with the reason, unreadable, cut off, empty), the decision and its evidence | `partOf` the part; `causes` to issues and deficiencies; `repliesTo` the previous turn |
| `test` | check run (a part's own check, a composition check, a gate, a projection check, a QA verdict) | the command's kind (never a command line from a plan), counts, each test's result, the projection's source map reference | `tests` the part; `causes` issues |
| `bench` | model call and job | engine profile name, off-machine flag, prompt, completion and reasoning tokens, cached tokens, time to first token, decode rate, wall time, cost when reported | `partOf` the control item of its turn |

Views replace the side files: a conversation is rendered from `control` items (the Sub0Canvas viewer and a text renderer for `sub0squad` commands), the ledger and
the portal's cost figures from `bench`, the gate report from `test`.

**The coverage test (mechanical):** `sub0squad run coverage <state dir>` enumerates every model call (the engine client records one bench item per call, and for
a saved run the counts in `conversation*.md`, `agent.json`, `fork.json` and the bridge logs), every journal record and every job, and checks each is reachable from
a part node by links; anything unaccounted is listed and fails the command. It **fails first** on a saved run (local1: the planner's 11 calls and every
`conversation*.md` turn are unreachable, since there is no store) and in a scripted test on today's code; it passes when B5 is done. In the fixture ladder (14.2) it
runs on every rung, faults included, so an activity added later without a node fails the build.

**Size and retention (with section 9):** prompts are stored once by content id (a system prompt repeated over turns costs one copy; Sub0Canvas keeps texts by content
id in its query document [V `query.hpp:115`], the store has no text store: **CG11**); reasoning text is the largest item (local1's tester turns spent up to 6,998
completion tokens, mostly reasoning [V `test-games/attempt-1/conversation.md:576`]): kept whole in the attempt scope, then by run policy either kept (an archived
run, `--keep-thinking`) or reduced to its content id, length and its last part at scope end, recorded as such, never silently. The bench and control items without
their large texts are kept for the run's life; cleanup follows the scope rules of section 9.

**The holistic cleanup (no legacy), as B5 lands:** writers of `prompt.txt`, `reply-N.txt`, `conversation*.md`, `planner/turn-N.txt` and `planner/doc/turn-N/`
are removed (rendered views instead); `agent.json`, `fork.json`, `failure.json`, `concerns.md`, `dispute.txt` become items; `live.txt` becomes the streaming
reply of a control item in its turn scope (the viewer follows it, CG8); `ledger.ndjson` becomes a projection of `bench` (or is removed when no reader remains);
the portal's readers of those files are removed with its old canvas viewer (12.1). Job logs (`stdout.log`, `stderr.log`, `shim.log`) stay as process records of
the runtime, linked from the job's bench item.

## 13. What Sub0Canvas must provide

Each gap is a package for a Sub0Canvas worker (concern 5: Haiku-class for small, Sonnet-class for medium), made there first and used here from the local checkout
(`CPM_Sub0Canvas_SOURCE`, [../STATUS.md](../STATUS.md) section 6), in the order the squad needs them. Files are as read at `5fecbb8`.

| # | Package | Size | Files | Test seen failing first | Done when | Needed by |
|---|---|---|---|---|---|---|
| CG1 | Views and reads chosen by path: `foldedViewFor`, `sectionViewFor`, `answerReadFor` use the path's provider (Markdown headings fold and open by name) | medium | `lib/include/sub0canvas/outline.hpp`, `lib/src/outline.cpp`, `test/` C++ unit test | `sectionViewFor("plan/a.md", text, {"dev-fs"})` shows `dev-fs` open and the other headings folded; today the brace heuristic folds nothing | the three take a path; old `bool python` forms kept only where callers remain, then removed (no legacy) | U0 (GW4), U3 |
| CG2 | `markdown@2`: headings nested by level (children), a section's span includes its sub-sections | medium | `lib/src/blocks.cpp` (`MarkdownProvider`), golden outlines | a `##` with two `###` under it has two children; today three siblings | provider bumped and recorded; block ids of existing documents carried (`block.carry@1`) | U3 |
| CG3 | `SYMBOL` addressing of a heading: replace and create a section by its id, and refuse an ambiguous one | small | `lib/src/canvas.cpp`, tests | `EDIT plan/a.md SYMBOL dev-fs` replaces exactly that section, including when a sibling heading has the same leaf after `:` | pinned by tests; the convention documented in `docs/CANVAS.md` | U3 |
| CG4 | HTML outline provider: elements with an `id`, and `<script>` and `<style>` bodies as child blocks outlined by their own providers | medium | `lib/src/blocks.cpp`, `lib/include/sub0canvas/blocks.hpp`, goldens | a page with one script function gives a block for that function; today the brace fallback | `.html` detected; mapping a page line to its embedded block | U3 (mapping faults on a projected page) |
| CG5 | Projections: compose an ordered list of blocks (or containers) into one text with a line map back to (path, block id, revision), and map a diagnostic's line back | medium | new `lib/include/sub0canvas/projection.hpp`, `lib/src/projection.cpp` (a private `projection.hpp` exists in `lib/src/` for another purpose: check before naming) | an error at projected line 812 maps to the block that wrote it; projector bytes map to none | deterministic, byte-identical reruns | U3 |
| CG6 | Name anchors: an item anchored to a block not yet written resolves when it appears (BACKBONE slice B4 remainder) | medium | `lib/include/sub0canvas/layer.hpp`, `resolver.hpp`, `lib/src/resolver.cpp` | a deficiency on `term()` before `term()` exists is waiting, then resolved | B4's check on name anchors | U5 |
| CG7 | Scoped (temporary) items and documents: a scope tag with a lifetime, a sweep that drops them with an event, and a promotion that moves an item to a durable layer keeping key and links | medium | `lib/include/sub0canvas/store.hpp` (or a new reducer file as B2 and B3 did), tests | ending scope `attempt/3` drops its notes with one event each and leaves promoted ones; replay equals live | the policy as data, as `ClaimPolicy` is | U5 |
| CG8 | Viewer: follow a live attempt (re-fetch the newest turn on an interval) | small | `src/view.js`, `src/model.js`, `test/` | a test fixture adds turn 3 after load and the view shows it | `npm test` green | U5 |
| CG9 | Viewer: any layer rendered from its `layerMeta`, state, tags and links (the squad's layers need no special code) | medium | `src/view.js`, `src/model.js`, fixtures | a bundle with a `deficiencies` layer lists its items with state and links | | U5 |
| CG10 | Viewer: deep links to an attempt, a turn, a block, a layer item (kept open as FD13 of [canvas-front-door.md](canvas-front-door.md), which replaces CG8 and CG9) | small | `src/view.js` | a URL opens the named item | | U5 |
| CG11 | A text store by content id for item bodies (prompts, replies, reasoning), referenced from item `data`, with a retention policy (keep, or reduce to id, length and tail, recorded) | medium | new reducer file and header beside `store.hpp` (as B2 and B3 did), `content_id.hpp`, tests | 50 turns with one system prompt hold 50 copies in a snapshot; after, one | replay equals live; a reduced text says so in its item | B5 |

Not a gap: folders (path prefixes; the query folder tree exists), claims on blocks, subscriptions and inboxes, the event store, source anchors and the resolver, the
canvas transactions: all built [V headers named in sections 4 and 9].

## 14. The consolidated phase plan

Each phase is independently landable, writes its tests first and sees them fail, keeps new behaviour off by default (except arbitration and self-healing, owner
3.6), ends with the quick tier passing, and deletes what it replaces. Recorded replies and scripted agents only, until the A/B phase: no agent starts a real-model
run (STATUS section 7). "B" columns refer to the backbone phases of [canvas-backbone-adoption.md](canvas-backbone-adoption.md).

| Phase | What | Depends on | Test seen failing first | Deletes |
|---|---|---|---|---|
| **U0 honest limits and uniform reads** | derived budgets (7.1) and the run's `--max-tokens` reaching the planner; the prompt rendered from the record; READ offered to the planner and split per line; the ledger's planner tokens; measurement tools (salvage report; consolidation phase 0); regression fixtures; Sub0Canvas CG1 | nothing | the planner's argv carries the run's max tokens; a prompt-consistency test; local1's READ turns answered; the third run's salvage numbers reproduced | the 7,000 clamp and the 3,500 edit cap (`planner.cpp:257`, `:363`); "under about 2500 tokens", "at most about 1500 tokens" (`:208-209`); the 7,000-character include cut (`src/agent_card.cpp:190`) |
| **U1 the daemon and the engine** | preflight with stale state and contention; `down`, `wait`, status, runner; named engine profiles with `offMachine`; telemetry snapshot, floor, llama.cpp adapter; the topic test | nothing (parallel with U0) | `wait` on an unknown id returns at once; a mock engine with no `/slots` shows the floor, not "unreachable"; the ledger says prompts left the machine for an off-machine profile | the uncommitted run scripts' inline engine lines; the portal's llama-only snapshot |
| **U2 faults and kept work** | living-delivery phases 2 to 6: I pauses; H detection with S6 in the planner; deficiency records and states; scripted arbitrator verdicts; partial gates; salvage across divisions | U0's fixtures | the pack-class fixture, the 502 fixture, the fourth run's planner fixture, local1's tester fixture: each fails as today, then passes | the policy path that decomposes on `sections-missing` without a class; the overseer's own engine-fault rule; disputes raised by I or H failures |
| **B2 close, B3 store** (backbone) | phase 2's open evidence; the per-attempt `Store` (verdict byte-identical), then its log on disk | U0 | as in the backbone brief | as there |
| **U3 the plan on the canvas, projection** | plan documents and the projector (5); fact lines; SYMBOL editing of sections; the deliverable as a projection with a source map (4.2), the web harness's `single-file` rule; Sub0Canvas CG2 to CG5; `planning.form` arm | U0, B3, CG1 to CG5 | a recorded hello-world plan document projects to the same `Plan` as its JSON twin; a recorded OS plan with no `index.html` item still projects one page; a syntax error at a projected line lands on its block | after the A/B (U8): the plan-2 prompt and JSON plan repair (5.4); the web harness's "one item writes all of index.html" rule |
| **U4 the cycle** | outline, fold, decide, compose, check, reconcile (3) for planning (architecture and part plans), then test (test plans), then development (sections become parts), then QA; the lever, grain, ceiling and the `delegation-1` record (7); proposals between siblings; the consolidation report on plan documents | U2, U3 | recorded replies for hello world give 3 calls with `whole, 1`; a part over the lever gets a division request; an interface proposal re-plans its users | `--min-speedup` and the bar as a gate; the architect's "2 to 4" division prompt (`src/architect.cpp:151-180`); `Plan::amended` once divisions are outlines over parts |
| **B4 orchestration** (backbone) | the orchestration layer from the daemon; then a scheduler subscription | B3 | as in the backbone brief | the direct calls the subscription replaces |
| **U5 layers, temporary scopes, one viewer** | `deficiencies`, `proposals`, `plan`, `review` layers in the store, re-anchoring and name anchors; scoped temporary items and cleanup (9); owners' inboxes; the portal serving Sub0Canvas's viewer; CG6 to CG10 | B4, U2, U4 | a deficiency follows its function across an edit; ending an attempt drops its notes and keeps a promoted one; the portal opens an attempt in the Sub0Canvas viewer | `deficiencies.json` as anything but a projection; the portal's canvas viewer (`web/portal.js:423-560`) |
| **B5 every activity on the canvas** (backbone, with U5) | the `control`, `test` and `bench` layers (12.3); the coverage test as a gate on every fixture rung; the holistic cleanup of side files; the graph drawn from `orchestration` with oversight nodes (12.2); Sub0Canvas CG11 | B4, U5 | `run coverage` fails on local1 and on a scripted run of today's code | `prompt.txt`, `reply-N.txt`, `conversation*.md`, `planner/turn-N.txt`, `planner/doc/`, `agent.json`, `fork.json`, `failure.json`, `concerns.md`, `dispute.txt` writers; `live.txt`; the ledger as a separate truth |
| **U6 micro-delegation** | the grain lever at `statement` and `expression` (slots laid out by the harness), scripted rungs H0 to H3 with faults F1 to F9 | U4 | H2 with F1 raises one H deficiency and composes the rest | |
| **U7 planning from code, common blocks** | reconcile versions, stale marking, reshape triggers, `PROPOSE: common`, code duplicates | U4, U5 | a duplicated helper becomes a proposal and an accepted one is ordered first | |
| **U8 A/B and proving** | section 14.3 on the local engine, owner-run; the T0 ceiling exercise (generic-harness B) | each arm's phase | the drivers and graders on recorded runs, no model | the losing arms' code (no legacy) |

**Independently landable now:** U0 and U1 (and B2's evidence). U2 after U0's fixtures. U3 needs B3 only for the `plan` layer: its projector and documents can land
behind the option before B3, the layer projection after. U6 and U7 need U4.

### 14.1 Where today's briefs went

[plan-decomposition.md](plan-decomposition.md) phases 0 and 1 are U0; its phases 2 to 4 are replaced by U3 and U4 (documents and the cycle, not JSON and a separate
`blocks` process); its phase 5 (an inliner) by U3's projection; its phase 6 by U8. [living-delivery.md](living-delivery.md) phases 0 and 1 are U0; 2 to 6 are U2; 7 is
U6; 8 is U5; 9 is U7; 10 is U8. [generic-harness.md](generic-harness.md) A and C are U0 and U1, B's design is 7.3 (built in U4) and its proving is U8.

### 14.2 The fixture ladder (scripted agents, no model calls, first)

Every rung runs through the real daemon with a scripted engine (recorded replies, as `test_fork` and `test_executors` do), clean and with injected faults, before
the local model sees it.

| Rung | What | Disciplines at fine grain |
|---|---|---|
| L0 | hello world, `auto` (must choose `whole`, ceiling 1, one planning call) | architecture (one requirement), plan (two sections), test plan (two cases), test, code, QA (one verdict) |
| L1 | hello world at `function` | the same, with `main` and any justified helper |
| L2 | hello world at `statement` (slots) | code slots; test cases one per behaviour |
| L3 | hello world at `expression` | literal, stream target, line end, return value |
| L4 | the calculator (web), `auto` | every discipline at its natural grain |
| L5 | the browser OS, `auto`, single-file projection | every discipline; the projection and fault mapping |

Faults, each raising exactly one deficiency of the right class while every other part is kept: F1 a harness-wrong declaration (H), F2 a syntax error in the writer's
own part (M), F3 two agreements whose types disagree (C), F4 two writers on one line (none: rebased or refused naming the holder), F5 an engine 502 (I, pause), F6 a
part never answered (soft), F7 a harness soft check a plan cannot meet (the fourth run; H by S6), F8 a reply cut off at the reply limit (local1), F9 a read of a
container the role cannot see (local1's tester).

### 14.3 Measurements and A/B arms (same seeds, same engine profile, rendered prompts diffed)

| Arm | What | Against |
|---|---|---|
| A monolith | today's planner, with U0's honest limits | control |
| B parallel | a thin item list, then one call per item | A |
| C architectural blocks, reasoned | architecture, then part plans in dependency order | A |
| D blocks, parallel | C with parts planned at once, proposals between them | C |
| E plan form | canvas documents against JSON, same planning shape | A (JSON) |
| F faults | U2 on against off | off |
| G grain | L0 to L3 on hello world | L0 |

Primary: requirements met by the graded deliverable (from outside the harness); uncovered requirements and unique traced facts per requirement from the
consolidation report (planning only); **work kept per call** and **accepted work discarded**. Secondary: duplication, contradictions, untraced facts (padding),
valid first try, calls and tokens (reasoning separately), deficiencies raised, resolved and left by class, harness-fault detection against the labelled
fixtures, I faults that cost an attempt (target zero). Wilson intervals; five seeds a rough look, twenty the decision; three distinct paired iterations on any
promising arm ([../EXPERIMENTS.md](../EXPERIMENTS.md)). Hosted runs are machinery checks, each asked for by the owner; evidence is the local engine, and one model's
result is not another's.

## 15. Groundwork: what can start now

None needs an open owner decision, and each is needed whichever way the decisions go. In order; small is for a Haiku-class worker, medium for a Sonnet-class one.
Builds follow STATUS section 7 (one at a time, `-j2`). Each ends with the quick tier passing and is its own commit.

**Start here (owner, 2026-12-01: "Pushback first"):** GW17a, GW17b, then GW17c, ahead of everything else in the table. The trace in 2.1 adds GW18 to GW20 as the same stream's other
faults, next after them; then the planner's reply limits (GW1a, GW1b) and READ in the planner (GW4).

| # | Package | Size | Files (main) | Test seen failing first | Done when |
|---|---|---|---|---|---|
| GW1a | **Built** (test_plan). Engine profile keys `reply=`, `reasoning=`, `offmachine=`, `telemetry=` parsed and written back | small | `include/sub0squad/engine.hpp`, `src/engine.cpp`, `tests/test_agent.cpp` (or the engine's test) | `EngineProfile::parse("x=http://h/v1,reply=4000,offmachine=1")` keeps both and `toArg` writes them | round trip for every key; unknown keys still refused as today |
| GW1b | **Built.** The prompt is estimated at 3 characters a token with a margin of max(256, ctx/32); the run's cap applies only when `--max-tokens` was given (the spec's 3000 default is a worker attempt's). The reasoning budget is recorded, not yet subtracted: the division lever that needs it is not built. The planner's reply budget derived (7.1) and the run's `--max-tokens` passed to the planner stage | medium | `src/process.cpp:447`, `registry/processes/planned@1.json`, `src/planner.cpp:221-257`, `:363`, `tests/test_planner.cpp`, `tests/test_process.cpp` | the planned process's planner job argv carries `--max-tokens 24000`; an edit turn's budget equals the first turn's | no constant clamp; the derivation recorded in `planner.json` |
| GW2 | **Built.** The requests for a short plan, short cards, few items and "about an hour" are gone, and a cut-off reply is no longer answered with "make the plan smaller". The one size stated, a work card's, is rendered from the constant the plan check uses; that check still refuses a longer card, and removing it waits for the lever. Every number in the planner's prompt rendered from the derived record; a prompt-consistency test | small | `src/planner.cpp:190-212`, `tests/test_planner.cpp`, `docs/INTERVENTIONS.md` (a row) | the rendered prompt for two profiles contains "2500" and "1500" whatever the profile | no stated number disagrees with a check; the "more small items" line stands alone |
| GW3 | **Built (2026-12-01).** The planner job reports `tokens.in` and `tokens.out` where it writes `planner.json`, so the ledger row holds them (a test runs a planned request through the daemon and reads the row; it failed first at 0). The ledger records the planner's tokens | small | `src/ledger.cpp`, the planner job's result, a ledger test | a planner job's ledger row has tokens 0 (local1, third run) | non-zero, equal to `planner.json` |
| GW4 | **Built.** The read allowance is as many free reads as the run has turns; the answers since the last turn are all kept in the next prompt, up to a quarter of the window. `planner.json` records `reads` and `readAllowanceSpent`. READ in the planner: requests parsed per line (several on one line split), answered from the current plan document, not counted as turns; uses Sub0Canvas `parseReadRequests`/`answerRead` | medium | `src/planner.cpp`, `tests/test_planner.cpp`, `tests/data/planner/local1/` | local1's `turn-4` reply gives "the reply holds no edit blocks" | the read is answered and the next turn proceeds; the reader moves to the plan document in U3 unchanged |
| GW5 | Regression fixtures, failing as today: the pack class through a seam; a 502 mid-ladder; the fourth run's planner soft-check loop (with a stand-in soft check); local1's cut-off planner; local1's tester read of an invisible module | medium | `tests/test_fork.cpp`, `tests/test_workflow.cpp`, `tests/test_planner.cpp`, `tests/test_canvas_agent.cpp`, `tests/data/...` | each asserts today's behaviour, marked as the behaviour U2 changes | five fixtures in the quick or full tier as their cost allows | **Built in part (2026-12-02):** the 502 at the planner (`test_ladder`) and the 502 mid-ladder in a workflow (`test_workflow`, scenario `engine-failure-mid-ladder`: an agent exiting 2 is an ordinary failed attempt, retried once, and spends an attempt). The cut-off planner (`test_ladder`: a reply with finish `length` is named in the next message and the whole plan asked for again, two calls). The check-failure loop (`test_ladder`, an invalid plan standing in for the fourth run's soft check: the planner repeats until `--max-turns` is spent and leaves no plan). Not built: the pack class through a seam, the tester's read of an invisible module.
| GW6a | `sub0squad run salvage <dir>`: calls and tokens by class, accepted work discarded, work kept per call, over saved runs | medium | `src/cli_tools.cpp`, tests with copies of the third run's `fork.json`, journal and ledger | reproduces living-delivery 1.2 (189 calls on six sections, 15 sections discarded, 22 I jobs) | byte-identical reruns |
| GW6b | `sub0squad plan consolidate`: plan-decomposition phase 0 (facts, duplicates, contradictions, new and lost facts) over saved plans | medium | `include/sub0squad/plan_consolidate.hpp`, `src/plan_consolidate.cpp`, `tests/test_plan_consolidate.cpp`, `tests/data/consolidate/` | reproduces plan-decomposition 1.2 (19 duplicate examples in turn 1; the page decision lost by turn 4) | fact extraction behind one interface, so U3's fact lines feed it exactly |
| GW7a | **Built (2026-12-01).** `project wait` on an unknown workflow fails at once (exit 2) naming the known ids | small | `src/cli_project.cpp`, `tests/test_project.cpp` | today it waits the whole timeout | returns non-zero in under a second |
| GW7b | Compact `project status` (state, items, turns, calls, spend, calls left, last problem; `--detail` for the rest) | small | `src/cli_project.cpp`, `src/workflow_status.cpp`, tests | output over a set size on a recorded workflow | the compact form is the default | **Built (2026-12-01):** `project status` and `project wait` print a header, one line of item counts and tokens, the stub/mock warning and the last problem; `--detail` is the old long form; `test_project` pins both. Turns, calls and calls left are not in the status record yet (they need the job ledger read).
| GW7c | **Built (2026-12-01).** `down` cancels every running workflow and job (their teardown ends the process trees), waits up to 20 s, prints `workflows ended:` and `jobs ended:` (or the ones still going, exit 1), then stops the daemon and the portal; a test with a worker, its server and an escapee failed first. `down` ends every job and child it started and says which | medium | `src/first_use.cpp`, `src/daemon_jobs.cpp`, `tests/test_e2e.cpp` | a running job survives `down` | none survives; the report lists them |
| GW7d | `sub0squad preflight`: binary current and not held, stale or running daemons and runs (this and other state directories), engine reachable, slots busy: wait (bounded) or refuse naming the holder | medium | `src/first_use.cpp`, `cmake/CheckBuildCurrent.cmake`, `cmake/CheckNotInUse.cmake`, tests | a held `daemon.lock` of a dead process is not reported | each condition reported; the runner script calls it |
| GW7e | **Built (2026-12-01; without preflight, which is GW7d).** A committed runner script, `scripts/run-request.sh` (stop on failed `do`, stdin closed, a name never reused, no push, a run still going at the end of the wait is left running and says so) | small | `scripts/run-request.sh`, `docs/DEV_SETUP.md` | | replaces the uncommitted `out/runs/*/run.sh` pattern |
| GW8 | Named engine profiles and `offMachine` in the ledger and report | medium | `registry/engines/`, `src/engine.cpp`, `src/cli_project.cpp:160`, `src/ledger.cpp`, tests | `--engine haiku` is refused as an unknown profile; an off-machine run's report says "nothing was sent anywhere" | one word selects a profile; an off-machine run needs `--allow-off-machine` | **Built in part (2026-12-02):** `EngineProfile::leavesMachine()` (offmachine=1, or a host that is not loopback) and the refusal at submit without `--allow-off-machine` (`test_plan`, `test_project`); the profile already carried `offmachine=` and `telemetry=`. Also built (2026-12-02): `agent.json` records `offMachine` (llm and canvas agents), and the report's provenance section says how many items were built by an engine whose prompts leave the machine, or that none did (`test_agent`). The ledger records it too: agents and the fork emit `engine.off_machine`, a ledger row carries `offMachine`, and the workflow status's per-engine totals say which engine sent prompts off the machine (`test_workflow`, `test_executors`). Fork attempts record it in `fork.json` and the report counts them (`test_agent`). Named profiles built (2026-12-02), as files in the state directory rather than the repository (a model and its port are per machine): `--engine NAME` reads `<state>/engines/NAME.profile`, which holds the usual `--engine` text; an unknown name is refused and the known ones listed (`test_project`).
| GW9 | Telemetry: the neutral snapshot, the client floor, the llama.cpp adapter on recorded replies; the portal shows "not reported" | medium | `src/portal_sampler.cpp`, `include/sub0squad/engine.hpp`, `web/portal.js`, `tests/test_portal.cpp` | an engine answering 404 on `/slots` shows "unreachable" | it shows the floor; llama.cpp output unchanged |
| GW10 | **Built (2026-12-01).** `tests/test_topic.cpp` (structure, smoke) with `tests/data/topic-allowlist.txt`: a mention of the calculator in `src/` or `include/` outside the list fails, more than a file's allowance fails, and fewer fails until the allowance is lowered, so the list only shrinks (20 files today; `src/planner.cpp`'s worked example became a word counter, the first shrink). The topic test with a shrinking allowlist | small | a CMake check or `tests/` test, `cmake/TestTiers.cmake` | a new mention of the calculator in `src/planner.cpp` is not caught | caught; today's offenders listed |
| GW11 | Sub0Canvas CG1 and CG3 (in Sub0Canvas, delegated) | medium, small | section 13 | section 13 | used here from the local checkout |
| GW12 | The fixture ladder's L0 through today's planned process with a scripted engine; L1 to L3 data written, marked pending | medium | `tests/data/ladder/`, `tests/test_executors.cpp` | L0's "one planning call with a recorded justification" fails today | L0 data and driver in; the failure documented |
| GW13 | The I classifier (S5) and the `paused` state behind a switch (default left to decision 1) | medium | `src/workflow.cpp`, `include/sub0squad/workflow.hpp`, `src/policy.cpp`, `src/overseer.cpp` | GW5's 502 fixture | with the switch on it pauses; off, unchanged |
| GW14 | **Parked (owner, 2026-12-01)** until GW21's rungs pass: [canvas-backbone-adoption.md](canvas-backbone-adoption.md), "One file, several writers". Projection design spike: a deterministic projector over canvas containers to one `index.html` with a line map, in the web harness, on recorded files only (no planner change) | medium | `src/harness_web.cpp`, `tests/test_platforms.cpp` | a two-module recorded project has no single-file projection | one page whose gate passes; each line maps to its container (moves to CG5 once it exists) |
| GW16 | `sub0squad run coverage <state dir>`: list every model call, journal record and job of a saved run that no canvas node reaches (today: all of them outside canvas attempts); report only, no behaviour change | medium | `src/cli_tools.cpp`, tests with a copy of a small saved run | on a copy of local1's planner and one attempt it reports the planner's calls and the turns as unaccounted (the test asserts today's count) | the count is the baseline B5 drives to zero | **Built (2026-12-01, report only):** `src/coverage.cpp`; a call is a `reply-N.txt` or a `planner/turn-N*.txt`, reached when its directory has a `store/events.ndjson` with a `control` layer; exit 1 while any is unaccounted; `test_coverage` pins it on a synthetic run. The saved records kept here hold no reply files, so the baseline on a real run waits for the next one.
| GW17a | **Built.** Say it openly: every role's message names whom it can ask and how; the tester's says it owes each fact a test or a request. The `CONCERN` syntax in the baseline stance; the acknowledgement says only what happens today | medium | `src/stance.cpp`, `src/llm_agent.cpp`, `src/canvas_agent.cpp`, `src/fork.cpp`, `docs/PROMPTS.md`, `tests/test_stance.cpp` | a baseline tester's rendered system message has no way to push back | every persona and shape renders it; the baseline wording's test is changed on purpose and the prompts diffed; the effect is measured A/B before any claim |
| GW17b | **Built.** A fixture of the games case (2.1): local1's card and stub, a contract fact with no observable, and a scripted tester that raises `missing`. Copy what it needs from `out/runs/web-os/local1` before that run data is cleaned up | small | `tests/test_canvas_agent.cpp` or `tests/test_workflow.cpp`, `tests/data/` | the concern lands in `concerns.md`, nothing else changes and the gate fails the attempt | the fixture asserts today's behaviour, marked as what the first slice (3.9) changes |
| GW17c | **Built, off by default.** The first two-way slice (3.9): a tester's request travels on the workflow's request records, one planner call amends the item's contract or declines with a reason, and the tester's next attempt carries the answer; a part that cannot go on waits without spending attempts; behind a switch until measured | medium | `src/stance.cpp`, `src/workflow.cpp`, `src/planner.cpp`, `src/briefing.cpp`, `tests/test_workflow.cpp` | GW17b's fixture with the switch on: the request is never answered | the fixture's contract gains the observable (or a recorded refusal), the next attempt's prompt holds the answer, and an unanswered request keeps the run from a clean pass |
| GW18 | **Built; forked sections still cannot read.** Every READ is answered from the canvas: before the first file exists too, and for any file of the project (stubs, bodies, tests, the harness's helpers), not only the item's own; a name that is not there gets the list of what is; the log counts only what was shown | medium | `src/canvas_agent.cpp`, `src/fork.cpp`, `src/llm_agent.cpp`, `tests/test_canvas_agent.cpp` | attempt 2's replies get "no transaction in the reply" | each read is answered with the content or the list; writing another item's file is still refused |
| GW19 | **Built: the evidence, and a report of acceptance lines the new card does not keep; a rule that only forbids what a line needs is not detected.** The card rewriter is given the evidence: each failed attempt's reason, the refusal text and the original worked examples; a new card that drops an example or forbids what an acceptance line needs is reported | medium | `src/architect.cpp`, `tests/test_workflow.cpp` or the architect's test | the `rearchitect` prompt holds no failure reason | the prompt carries it; local1's card is the fixture |
| GW20 | **Built.** The stub refusal names the tests that passed on the stub and says the other result a tester may return (3.9: a request). The 7 in 10 share itself goes with GW17c | small | `src/harness_common.cpp`, `tests/test_platforms.cpp` | the refusal is a count | names listed; the tester's next prompt holds them |
| GW15 | Viewer migration groundwork: serve Sub0Canvas's viewer files from the portal at a loopback path and open one finished attempt's bundle, in place of the old viewer, which is deleted (owner, 2026-12-01: forward only) | medium | `src/portal_files.cpp`, `src/portal_page.cpp`, `CMakeLists.txt`, `tests/test_portal.cpp` | the portal has no route to the viewer | a finished attempt opens; the old viewer's code is gone |
| GW21 | **Built (scripted rungs; what is open in [canvas-backbone-adoption.md](canvas-backbone-adoption.md), "One file, several writers").** One file, several writers: S0 to S4 with a fake engine through the real daemon and the `web-static` harness. Found: S0 passes; **S1 as specified failed, then passed once mended** (the library expanded an outline of `.html` as C++, so the skeleton never parsed: Sub0Canvas `expandSkeleton`, mended in 46fc8a9; rows 102 and 103); on a stand-in skeleton the section phase on a page passes (all sections land, none lost, a script-breaking reply and a neighbour's function are refused naming the section and the holder); S2 passes in the canvas library; S3 is refused at the plan check, pinned; S4 finds that a late syntax fault maps to its block by the library but not by the fork, and that the web gate never runs the script (a test that does is routed to its section by message). Not done: the local model on the passing rungs (a separate run); nothing assembles a file | medium | `tests/test_single_file.cpp`, `tests/data/ladder/`, `CMakeLists.txt` | S1 on an HTML page fails today at the skeleton | each rung has a recorded result; each failure names the phase or library that owns its mend (done); nothing assembles a file yet |
| GW22 | The planner can push back: a requirement it cannot meet becomes a request to the owner with the reason and a proposal | medium | `src/planner.cpp`, `src/workflow.cpp`, `tests/test_planner.cpp` | a scripted planner's CONCERN is read as a bad plan | the request is in the inbox, the answer reaches the next planner turn, and the report names any requirement not met |
| GW23 | **Built (found by local2, 2026-12-01; rows 99 to 101).** (a) The outline step's reply limit is a fixed 1,500 tokens (`skeletonMaxTokens`, `include/sub0squad/fork.hpp`): the index page's outline was cut off by it in four attempts; derive it from the engine's window and the run's limit as GW1b does for the planner. (b) A page's outline is expanded as if it were C++: the forward declarations and a C++ include line survive into the HTML, which then fails to parse. (c) The web gate passes a page on word checks and never parses its script. What was built: (a) the outline is asked for with the run's limit, like every other call; (b) a script outline loses its bare forward declarations, and a stub added to a script no longer brings a C++ include; (c) the gate parses every inline script of a page and names the page's line. The gate still judges the page on the tester's word checks otherwise | small each | `src/fork.cpp`, `src/blocks.cpp`, `src/harness_web.cpp`, `tests/test_fork.cpp` | (a) a limit that is a constant against the owner's rule of no hard limits; (b) the expansion treats every language as C++ | (a) a long outline passes on a small-window engine and the limit is in the record; (b) a web outline expands to valid script; (c) a page that does not parse fails its gate naming the line |
| GW24 | **Parked (owner, 2026-12-01): the outline-then-delegate workflow for a page, as its own tier test.** The worker was told both to write the complete page and to write only an outline: the intent is the skeleton workflow (one model writes the stubs of the page, then each function is delegated), but the card and the outline prompt are not aligned. It belongs to the small-context workflow. Repro scenario: local2's `dev-index-html` (the request, card and attempts are in the run's saved state); rerun it once the Canvas backbone infrastructure is adopted, with a scripted outline first | medium | `src/fork.cpp`, `src/harness_web.cpp`, `tests/data/ladder/` | the two instructions contradict, so the model argues with itself until the limit | a page's card asks for the outline when the work is forked, the delegated functions each land, and the composed page parses and starts |
| GW25 | **Found by local2: a developer's concern reaches no one, and two accepted test suites can contradict.** With requests switched on, only a tester's failing agent step raises one (`src/workflow.cpp`, the tester branch); a developer's CONCERN is "recorded and not answered" (`src/stance.cpp`). The file manager's accepted tests said a refused delete returns false, the suite split off to fix it said it throws, and one assertion could never pass: three developers each named it and nothing changed it. Needs a route from a developer's concern to the owner of the test or card, and a check that an item's new tests do not contradict an accepted suite | medium | `src/workflow.cpp`, `src/stance.cpp`, `src/plan_checks.cpp`, `tests/test_workflow.cpp` | a new route is a new capability, so off by default; the push-back wording stays on | a scripted developer's CONCERN about a test reaches the test's owner and the revised tests reach the next attempt; two suites that disagree on one call are refused naming both | **Built in part (2026-12-02):** with requests switched on, a developer's failed attempt that reported concerns goes to the planner like a tester's request (a question and an answer job, no rung spent, two per item); the third and later concerns, and those of other personas, are put in the inbox as a non-blocking `proposal` scoped to the item and what it depends on, once per attempt; a concern that says the tests are wrong and names the test file goes to the tests instead (GW29) (`test_workflow`, scenario `developer-concern-answered`). All of it needs requests on, which is off by default. Not built: the check for two accepted suites that contradict.
| GW26 | **Found while reading the local2 capture (2026-12-01): what the run does not say.** Each item is something that had to be dug for, was got wrong first, or could not be answered from the run's own output: (1) an acceptance does not name its gate or what it did not check (a page nobody could run was accepted); (2) the run reports no counts of sections, outline attempts or their finish reasons (40 reported, 37 real; three cut off, four real); (3) the finish reason `length` of an outline was only in saved sessions; (4) where a developer's concern goes is not visible (see GW25) (**visibility done 2026-12-02**: each status item carries `concerns` and compact `project status` says how many the latest attempts raised and that nothing answers them yet; the route to an owner is GW25, not built); (5) two accepted suites that contradict each other raise no signal; (6) that integration cannot return to planning is not stated (**done 2026-12-02**: a workflow that fails on its integrator now says so in its note, pinned by the `integration-fails-for-good` scenario); (7) `stop`, `down` and resume are unclear (`stop` leaves running jobs running, `down` also stops the portal, there is no project resume verb, the build id is checked only on submit) (**build id part done 2026-12-02**: `resume` sends the build and a mismatched daemon refuses it, pinned in test_archive; the rest was clarified in the usage text earlier); (8) the ledger has gaps (the planner at 0 tokens, now fixed by GW3; a fork attempt's decode speed at 0 while a plain attempt's is read; an unverified work ratio, **done 2026-12-02**: status items carry `checkedBy` {gate, tests} and compact `project status` says how many accepted items had no test run behind them); (9) one planner prompt line reads `about 1 items`; (10) status cannot say whether integration had started when the run was cancelled. The full list with the wanted improvement for each is in the local record of the run (`2026-12-01-browser-os-local2-PARTIAL`, README), which is not in a repository | medium | `src/status.cpp`, `src/workflow.cpp`, `src/ledger.cpp`, `src/planner.cpp`, `tests/test_workflow.cpp` | each item above was found by reading files or code, not from status or the portal | status and the portal show, per item, the gate that accepted it and what it did not check, the counts and finish reasons of its outline and sections, the concerns raised and where each went, and a phase timeline; the ledger reconciles to the engine's totals; stop and resume are documented in the command help | **Item 9 done (2026-12-02):** with one slot the planner prompts (system and prose) no longer say "about 1 items" and ask for over-allocation; they say items run one after another and not to split for parallelism (`test_ladder`). Item 8's planner gap was GW3; the others are open. **Item 10 checked (2026-12-02):** a workflow cancelled while the integrator runs already reports `integrate=active` (a stage whose job exists is active), now pinned by the scenario `cancel-during-integration` in `test_workflow`; what is still unsaid is the cancel itself in the stage view (a stage cancelled mid-run reads as active, not as cancelled). **Item 2 in part (2026-12-02):** the item status carries a `fork` object (sections, committed, refused turns, concerns, why it stopped, passed) read from the latest attempt's `fork.json`, and `project status --detail` prints it (`test_executors`). Not yet: outline attempts and their finish reasons (the `length` of item 3), which `fork.json` does not hold. **Items 2 and 3 done for fork attempts (2026-12-02):** `fork.json` records `skeletonFinishes` (the finish reason of each outline attempt: stop, length, aborted) and the item status and `--detail` carry it beside the section counts (`test_executors`). **Item 7 in part (2026-12-02):** the usage text now says what `stop` leaves running, what `down` ends, and that `resume` is a job verb and a workflow has none. Still unsaid by the tools: the build id is checked only on submit. **Item 1 in part (2026-12-02):** `accepted.json` now records the gate kind, the tests run and failing, the minimum, the test files, and a `notChecked` sentence; the report's provenance table has a "checked by its gate" column (`test_project`). Not yet: a gate for a page that is only run in a browser (there is none; the sentence says so only for the tests it runs). **Item 8 in part (2026-12-02):** a fork attempt now reports `engine.decode_tps` (completion tokens over the server's own decode time, summed over its calls), so the ledger no longer reads 0 for it; `test_executors` fails without it (the fake engine can now send `timings.predicted_ms`). The planner gap was GW3; the unverified work ratio is open.
| GW27 | **Built and checked (found by the first small run on the local engine, counter page, 2026-12-01; the run succeeded).** A counter page through the planned process and the fork executor on basalt: one attempt per item, about 85 s of fork time, five sections over two files, 6 of 6 tests. Three findings. (a) The page's `<style>` is an empty placeholder comment and nothing owns it: the skeleton makes no section of the style or the markup, so every page comes out unstyled (the cause of local2's blank page); (b) `lostEdits` read 1 although the `init` section landed: the check compares the committed text before the page's indentation was applied, and it names no section, so a false alarm cannot be told from a lost edit; (c) a section inside an inline script landed with doubled indentation. The planner also put the page's logic in a module, so the single-file rungs were not the shape of this run | small each | `src/fork.cpp`, `src/contract.cpp`, `tests/test_single_file.cpp` | (a) the style is a comment the outline never turns into work; (b) the lost-edit check is whitespace-sensitive and unnamed; (c) the section's own indent is added to text that already carries it | (a) a page outline asks for the style and the markup as sections, or the card names who writes them; (b) the check compares what the canvas holds after layout and names the section; (c) the page's section keeps one level of indentation. Built: (a) a page's outline request carries a note to write the markup and real style in full (`pagePrimerNote`); (b) `committedTextPresent` compares without indentation and the loss is named; (c) Sub0Canvas 177df77 (the first line of a symbol edit was cut by its pre-shift size), pinned. Checked on basalt (second counter run): the page came out with real CSS, correct indentation and lostEdits 0. Records: `2026-12-01-counter-sandbox1-basalt` and `-sandbox2-basalt`, not in a repository |
| GW28 | **Design direction (owner, 2026-12-01; not built): layered, iterative planning in place of one monolithic plan.** Today a model writes one plan, once, and the items are built from it; the final page's integration is one item among the rest and is thought about last (local2: nineteen items accepted, the page that joins them never worked). The direction: (1) write the **prose design first** (what the thing is, the architecture, the risks), then a **milestone plan**, then each milestone's own plan, as a hierarchy worked top down in several cycles, each cycle with its own reasoned effort (thinking on) over a more abstract stage or chunk of work than the one below it; (2) **integration is called out explicitly at every milestone**, as its own planned work with its own check (the page joined and started, not only its parts accepted), thought about in the abstract stages before the pieces exist, not at the end; (3) **plan, design, architecture, code, QA and tests are never frozen**: each milestone's result goes back to the layers above it (the design is revised, the next milestone's plan is rewritten from what was learned), so the project evolves item by item instead of being fixed up front. Related and not replaced by it: GW22 (planner push-back), GW24 (outline then delegate), the integration result returning to planning (a new capability, off by default), U1 to U8. Before building: a design note (which layers are Sub0Canvas layers on the backbone, B4 orchestration), a scripted tier test where the second milestone's plan depends on the first's result, and a small real-model sandbox with two milestones | large | `src/planner.cpp`, `src/workflow.cpp`, `docs/sessions/`, `tests/` | one plan is written once; integration is planned as one item and judged last; a result cannot change the plan above it | a project of two or more milestones shows the design, the milestone plan and each cycle's plan as records; each milestone names its integration check and runs it; a finished milestone's findings change the next plan, visibly |
| GW29 | **Found by the second counter run on basalt (2026-12-01): a test defect costs two full fork attempts before anyone looks at the test, though three sections said so twice.** The tester's accepted test built `new RegExp` from an over-escaped template literal, so one test threw `Unterminated group` whatever the page held. In attempt 1 (544 s) and again in attempt 2 (326 s) each of the three developer sections wrote a CONCERN naming the exact defect and its fix; concerns reach no one (GW25), and the ladder reached the test dispute only after the second failed attempt (about 14 minutes), then the 1,500 s wait ended with the dispute still running. The mend belongs with GW25's developer-concern route: when the failing tests are the same one in two attempts, or a section's concern names a test, the tests are reviewed before another fork attempt is spent. Also: the tester's test should be run once against a known-good stand-in before it is accepted (a regex that cannot compile is found in a second); and the run script of the sandbox ends with `down`, which stops a run that is still going at its timeout (the script's flaw, fixed in the next script, not the harness) | medium | `src/workflow.cpp`, `src/ladder.cpp`, `src/harness_web.cpp`, `tests/test_workflow.cpp` | the same test fails in two attempts and nobody opens it; concerns are written and unread | a test that cannot pass is disputed after its first repeated failure, with the section's concern as evidence; the record shows the concern's route | **Built in part (2026-12-02), off by default (requests on):** one worker concern of kind `wrong` or `contradictory` that names a file of the item's tester sends the tests back after the FIRST failed attempt, not the second (`test_workflow`, scenario `concern-disputes-tests`). The rule is mechanical and was chosen without a model run: it may miss a concern that does not name the file and cannot tell a correct complaint from a mistaken one; a real run decides whether it earns its place.

## 16. What must not start before

* **Arbitrator escalation to the owner** (a blocking request) before decision 3: build heal, waive, uphold and escalation to the parent's owner and the architect only.
* **Flipping infrastructure pauses on by default** before decision 1 (GW13 builds it behind a switch).
* **Deleting the JSON plan form** before the A/B of 14.3 arm E (the standing A/B rule, not a new decision).
* **Any A/B run** (U8) before decision 5; **any hosted run** without the owner asking for that run.
* **A second engine or a larger model for the architect or arbitrator** before decision 2.
* **U3 beyond the projector spike** before B3 lands (the `plan` layer needs the store), and **U5's viewer switch** before CG8 to CG10 exist in Sub0Canvas.

## 17. Owner decisions still open

| # | Decision | Recommendation |
|---|---|---|
| 1 | Infrastructure faults stop costing attempts: on by default (a defect fix, with a switch to reproduce) or off? | On by default with the switch. |
| 2 | May the architect and the arbitrator use a different engine profile than the workers (local only, for example a larger local model when one is available)? | Yes, a per-role profile, local only; the same engine by default. |
| 3 | The arbitrator's limits: escalation order (parent owner, architect, owner) and what it may never change (accepted tests, the owner's request, hard faults) | As proposed in 8.3. |
| 4 | **Settled** (owner, 2026-12-01): the canvas gives any role whatever it asks to see, stubs and bodies alike (section 6); what a role may write is unchanged | |
| 5 | Engine time for U8 (planning only first, about 30 hours as plan-decomposition 6.6 estimates, then execution on the calculator) | Approve the planning-only stage on the local engine first. |

Not re-asked (settled by the owner's words): division over abbreviation and no hard numeric boundaries; the token lever requesting division; the monolith, parallel and
blocks shootout; more division wanted (no item cap); a reported, hard ceiling with justified serial; Sub0Canvas fixes made there by delegated workers; soft
faults passing as deficiencies; a model arbitrator, self-healing by default; the grain lever, auto-derived and pushed for the test; one way for every discipline;
the plan on the canvas; one canvas viewer; file, folder, view, line and block as abstractions with the layout a harness detail.
[../STATUS.md](../STATUS.md) question 8 (a grammar for the JSON plan) becomes moot once the JSON form is deleted.

**Answered (owner, 2026-12-02):** decision 1, on infrastructure faults: **retry a few times with backoff, then pause** (GW13). GW22 (the planner pushes back to the owner): **build it now**, behind a switch, off by default. Single-file assembly: **assemble one file** at web integration (built: `standalone.html`).

## 18. Risks

* **More calls on a slow engine**: the outline-writes-leaves rule keeps small work at today's cost; the lever is derived so a small request stays one call; shared
  text first in every prompt for the slot cache.
* **Small models may not outline well**: deterministic checks on outlines, repair by section edits, and the A/B decides; the monolith stays until it loses.
* **Interface drift between parts planned apart**: agreements are versioned; consolidation flags contradictions; proposals settle them.
* **Waivers hiding defects**: loud H path, distinct exits, graders that never count a deficiency as a pass.
* **The projection hides where a fault is**: the source map is a requirement of CG5, and projector bytes are H by S1.
* **Temporary scopes losing records**: promotion before cleanup is deterministic and tested on crash and budget-stop fixtures.
* **Work in progress**: the planner and web harness are being changed by other sessions; GW1b, GW2, GW4 and GW14 touch them: start each after that work lands
  and rebase.
* **One run on one model** is all the evidence for most of section 2: rates are unknown.

## Done means

U0 to U2 landed with their fixtures turned from today's behaviour to the designed one; hello world at L0 plans in one call with a recorded `whole, 1` and costs three
calls; a plan larger than any reply is written section by section on the canvas and projects to a valid plan; the browser OS's single-file deliverable is a projection
whose faults land on blocks; the portal opens attempts in Sub0Canvas's viewer and its own canvas viewer is gone; `run coverage` finds no activity outside a
canvas node on any fixture rung, and the graph shows the architect, every composition check and the QA parts; the A/B results are in
[../EXPERIMENTS.md](../EXPERIMENTS.md) and the defaults follow them, with the losing forms deleted.

## Environment and constraints

The standing rules of [../STATUS.md](../STATUS.md) sections 6 and 7: nothing leaves the machine and frontier stays off; a hosted run only when the owner asks for
that run; no downloads or installs without asking; agents start no engine, daemon, portal or real-model run, and never touch port 8092's server; builds at `-j2`,
one at a time; new capability off by default; every manual fix is a catalogue row; commit as you go; push and merge done work; Sub0Canvas changes are made there
first and reach this repository through its local checkout (`CPM_Sub0Canvas_SOURCE`); this repository is public and names no private repository.
