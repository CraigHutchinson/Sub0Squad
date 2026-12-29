# Loop core: build design

Terms (node, pass, product, ladder for engines only) are defined in [concepts.md](concepts.md); since C2 passes are `pass-N` directories, which reverses B2 below.

Status: increment A of [iterative-workflow.md](iterative-workflow.md) (section 14), after the finished [kit core](kit-core.md). **Built: steps 1 to 9; the loop core is the only engine** (step 9 deleted the old one; sections 3, 8 and 14 describe what it replaced). Design by an
Opus-class agent, to be built step by step from this document by implementing agents working from its text alone. The eight decisions
of the workflow design's section 15 are **taken with their recommended answers, provisional** (owner, 2026-12-15: "Continue, plan steps
and implement"; [decisions.md](../core/decisions.md#active-adrs) decision 17). Proposals marked **(provisional)** are taken under "Automate with
best judgement" ([status.md](../core/status.md#5-standing-rules)); everything else is settled for the implementer. Method: the owner's
"strong foundational increments" (same rules): clean room, no legacy, new capability off until the flip step. Backlog:
[../core/backlog.md](../core/backlog.md).

## 0. What is built

One **node loop** run by the one engine (`advance`, ADR 1) at every depth: the root node is the workflow, every plan item is a node, a
divided item is a node with children. Each node passes through six stages, **frame, shape, critique, decide, delegate, integrate**; a
**pass** is one way through them and passes are counted, so each pass is acyclic and the loop is bounded. A process (`process-2`, data)
says which jobs the root runs, how a node's author works, who reviews, which moves the decide stage may take and in what order, the
budgets, the termination rules and the acceptance floor. The six former `process-1` processes are `process-2` files with the same
behaviour; a seventh, `iterative`, switches the new capabilities on (independent review, acceptance statements, the test-intent rule,
termination rules). The old engine ran beside the new one until the new one reproduced every golden action log and every scripted
end-to-end run (steps 6 to 8); step 9 deleted it with `process-1`, the `items` stage kind, personas, the tester rules, `RulePolicy`'s fixed order,
`AscentParams` and the depth cap of `Plan::amended` (step 9).

Not built here (increment B): the critique rubric and scope guard as data, lenses, the `ideas` canvas layer, hand-up reports and node
views in the front door. Not built here (increment C): defaults from measurement, making `iterative` the default process. Not built at
all yet: a second pass of the root (re-planning the whole item set from below), the slot model's rungs L2 and L3 (section 10).

## 1. Requirements

| Id | Requirement | Checked by |
|---|---|---|
| **L1** | One loop: every node, at every depth, runs the six stages in the one engine; no second scheduler, no stage state stored. | `test_loop_engine`; `layering`; step 9 grep guard (no `StageKind`, no `advanceItems`) |
| L2 | A process is data: `process-2` files, unknown keys refused, every parameter written, built-ins read from the embedded registry (no C++ builder). | `test_loop_process` |
| L3 | Bounded: a predicate reads only earlier steps (no cycle in one pass); passes, tokens, cost and wall time are budgeted per node; nothing loops unbounded. | `test_loop_process` refusals; `test_nodes` budget cases; `test_loop_engine` `budget-spent` |
| **C1** | Node contracts carry revisions; a node's consumption of contracts is derivable from the journal; a changed contract marks consumers **stale**; a stale node re-runs its evidence and reopens only if it fails. | `test_nodes` pins; `test_loop_engine` `changed-contract-stale` |
| C2 | Inherit or narrow, never widen: a child's budget, constraints and process can only be narrower than its parent's. | `test_nodes` narrowing; `reviseContract` refusal case |
| **R1** | Roles author, reviewer, arbitrator, harness: every workflow job has a derivable actor; a reviewer never sees the author's transcript; independence (`other-engine`, `fresh-context`, `mechanical`, `scripted`) is recorded. | `test_reviewer` (prompt holds no transcript); `test_loop_engine` independence cases |
| **A1** | The acceptance floor (section 5.6) holds before a node is accepted under a process that asks for it; anything missing is a recorded deficiency and the workflow's note never reads as a clean pass. | `test_nodes` `floorOf`; `test_loop_cases` notes |
| A2 | The test-intent rule (new, preserve, fix, guard) against a baseline replaces fail-on-stub; a `new` test must fail for an assertion, not a crash, a timeout or a missing tool. | `test_judge` intent rows; `test_kit_gate` baseline cases |
| **B1** | Budgets are read from the ledger (tokens, cost), job records (wall) and decisions (passes): a daemon restart never resets one. | `test_loop_cases` `crash-resume` |
| **S1** | Termination rules 1 to 6 (section 5.8), each overriding the agent's proposal as a recorded decision with reasons. | `test_nodes` `stopRule`; one `test_loop_engine` scenario per rule |
| S2 | Resume at stage grain: a lost job re-runs at the same pass with no budget spent (once, then a blocking request); a recorded decision is never taken again. | `test_loop_engine` `lost-job`; `test_loop_cases` `crash-resume` |
| **P1** | Parity: under the loop core every golden action log of `test_workflow`, `test_workflow_stages` and `test_workflow_mends` is reproduced byte for byte, and every scripted end-to-end suite passes unchanged. | `<test>_loop` variants (steps 6, 7) |
| P2 | Hello world costs what it does today: the same jobs and the same model calls under `standard`, `planned` and `iterative`. | `test_loop_cases` `l0-hello` (job list, fake-engine request count) |
| **D1** | DRY: one set of job builders, one ladder (the move list), one decision record format, one way a contract changes (revision; `card-override.json` gone), processes only as files. | step 9 grep guards |
| **X1** | Scripted agents drive the ladder rungs L0, L1, L4 and L5 end to end with zero model calls, and one fixture per edge case of the workflow design's section 9. | `test_loop_cases`, `test_loop_engine` |
| E1 | Extensible: a new move is one enum value, one guard function and one table row; a new root step is a file edit; a new role tool is one registration. | code review rule; section 9 table |
| F1 | Fast: `advance` stays a pure function of the record; one pass over a 200-node plan with 2,000 jobs takes under 50 ms on this host (measured in step 6 and recorded, not a test: timing tests have flaked here). | step 6 measurement |

Within the standing rules: one binary (ADR 2); scripted first (ADR 5); `std::format`/`std::print`, Doxygen, `[[nodiscard]]`, `#pragma once`,
`simdjson` out of headers; new behaviour off until step 9; Windows in [its own session](../sessions/windows-verification.md).

## 2. Decisions

### 2.1 The eight decisions of the workflow design, taken (provisional)

1. **Acceptance floor:** yes, as a process setting (`acceptance.*`): `iterative` asks for all six points; today's processes, re-expressed,
   ask for none of the new ones, so their behaviour does not change (section 8).
2. **Termination:** yes; the defaults in `iterative@2` are provisional until increment C measures them.
3. **Integrate and hand up:** yes. A branch node integrates its children (today's coordinator gate rounds) and hands up a decision record;
   a child's contract request re-enters its parent's loop as a contract revision. The root's hand-up is the workflow's finish.
4. **`process-2` as a bounded loop:** yes; `process-1`, the `items` kind, personas, the fixed ladder order and `AscentParams` are deleted
   in step 9 once parity is shown.
5. **Test-intent rule:** yes; built and replayed in step 3, the only rule from step 9 (the kit core's replay settled the interim rule:
   [record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15)).
6. **Reviewer independence for small models:** yes: a fresh context of the same engine counts as review and is marked; `unreviewed` is a
   deficiency where the process asks for review (but see 2.3, item 1).
7. **Register scope:** yes; in increment A an idea is never dropped: `extra` findings and `better-idea` concerns are recorded in decision
   records (`registered`), and increment B projects them into the `ideas` layer.
8. **Order:** after the kit core, before U4 to U7; the backlog items of the design's section 12 are replaced by one entry
   ([backlog](../core/backlog.md)).

### 2.2 Build decisions (provisional)

| # | Decision | Reason | Alternative dropped |
|---|---|---|---|
| B1 | The root node is the workflow (node id `""`, shown as `root`); a plan item's id is its node id; a node's parent is its id up to the last `.`. `plan.json` stays the one flat projection of the tree. | Every tool already reads `plan.json` by item id; `Plan::amended` already writes dotted children with the parent as their coordinator; item-less jobs are already the root's. | One plan file per node: every reader changes, nothing gained. |
| B2 | Pass N of a node is attempt N. **Reversed by [decision 18](../core/decisions.md#active-adrs):** the directories are `nodes/<id>/pass-N/` (C2), the word is pass. | Today's attempt is exactly one way through author, gate and decision. | A `pass-N` directory tree: churn across agents, replay and the portal (paid once, with `items/` to `nodes/`). |
| B3 | Built-in processes are embedded files under `registry/processes/` (as kits and fixtures are); the C++ builders go. | One copy, not code plus an equality test. | Keep `standardProcess()` builders. |
| B4 | Root steps keep their names and the `stage.NAME` vocabulary; the delegate block has a name (`build`). | Status strings, `waitingOn` texts and goldens stay byte for byte; user predicates keep working. | Rename to `step.NAME`: a format change with no gain. |
| B5 | The ladder is an ordered list of named **moves** in the process; each move's guard stays C++ and is tested. | The guards read some twenty facts and history; as predicates they would need arithmetic over history and break the closed, total language. | Guards as predicates. |
| B6 | A job's actor is derived (`actorOf(JobSpec)`), not stored. | No change to `JobSpec`'s JSON, so goldens hold; `ledgerFor` already derives the engine the same way. | An `actor` field in every job. |
| B7 | Token and cost spend come from ledger records handed to `advance` in `WorkflowSettings`; wall time from job timestamps; passes from decisions. | `advance` stays pure (no file read); the ledger is already per job with workflow, item, role and attempt. | Reading the run store inside `advance`. |
| B8 | A review is its own job that sees the contract, the artefact and the harness evidence, never the author's conversation. | Fresh context by construction; independence is a fact of the job, not a promise. | A review turn inside the author's session. |
| B9 | A mechanical critique runs no job: the gate's verdict is its evidence. | Hello world gains no job and no call. | A `review` job that only copies the verdict. |
| B10 | One new journal record, `workflowContractRevised`; everything else the loop needs is a decision record or a job record. | The journal stays small and every new fact is derived. | Records for stage changes, findings, stale marks. |
| B11 | Contract consumption (pins) is derived from journal order: the revision in force when the consuming job was submitted. | No pin field in jobs; JobStore keeps the submission's journal sequence in memory. | A `pins` field per job. |
| B12 | Scope confirmation needs no extra call: the author's first attempt writes `scope.json` beside its files, the mechanical check runs in the engine, and the review answers "same meaning?" per statement. | The design's step 3 and 4 fold into calls that happen anyway. | A frame job per node. |
| B13 | Increment A's decide stage applies the scope guard and the termination rules mechanically; the reviewer proposes dispositions. A model choosing among them is increment B's (rubric and guard as data). | Deterministic and scripted-testable first. | A decide job per pass. |

### 2.3 Where this design corrects or narrows the workflow design

1. **Trivial leaves and the floor contradict each other in the design** (section 3: a trivial leaf's critique is mechanical; section 5:
   no non-author reviewer means a deficiency). Resolved: a node for which `critique.trivialWhen` holds is reviewed mechanically and marked
   `mechanical`, which is not a deficiency; `unreviewed` is a deficiency only for a non-trivial node under `acceptance.reviewer:
   "not-author"`. Hello world stays one cheap pass and an honest record.
2. The root does not run a second pass in increment A (`budget.passes.root` is 1). "Plans revised from below" is built as contract
   revisions of children and division, not as a new plan of the whole request.
3. Ladder rungs L2 and L3 need the slot model (U6) and are not run; L1 and L5 need new fixtures, which step 8 writes (section 10).
4. The test-intent rule applies to the tests a node itself writes in that pass; a node that consumes another node's tests is judged as
   today's developer is (they must pass). Section 5.7.

## 3. Today, verified in the code (2026-12-15, `main` at `fa48e7b`)

The workflow design's table (its section 1) holds, with these corrections:

| Design says | The code says |
|---|---|
| Five processes (`standard`, `planned`, `designed`, `clarified`, `reviewed`). | **Six**: also `sections` (`process.cpp`'s `sectionsProcess`, `registry/processes/sections@1.json`): developers fork, testers use the canvas, no division. All six are mapped in section 8. |
| `mustFailOnStub` to delete. | Gone since kit core step 9: a plan has no such field; a tester's item is judged as one by `Role::tester` in [verdict.hpp](../../include/sub0squad/verdict.hpp). What step 9 deletes is that role and the tester rules `share-70`, `justified`, `one-fails`. |
| `justified` "when switched on". | It is a kit's `judge.testerRule` value; no environment switch remains (kit core step 8). |
| The arbitrator is kept. | **No arbitrator exists in code.** Requests are answered by the owner or by the planner's `architect --mode answer` job; this increment builds the arbitrator role. |
| Deficiencies are never shown as clean, as today. | Acceptance has no deficiencies today. The only honesty marks are "NOT a clean pass, unanswered requests" in the success note and the design stage's `design.md` deficiencies. |
| Every model call is in the ledger. | The ledger has one record per **job** (tokens summed from the job's metrics); per-call records are each tool's `calls.ndjson`. Budgets read the per-job records. |
| Personas tester, developer, integrator. | `integrator` is only produced by `Plan::amended` (a divided item becomes the coordinator of its parts); `plan.hpp` still calls `reviewer` reserved. 125 references to `persona` in 29 sources and headers besides `workflow.cpp`, `plan.cpp` and `policy.cpp`. |
| A rewritten card. | `rearchitect` and an `answer` that changes the card write `nodes/<id>/card-override.json`, read by `llm_agent`, `fork` and later answers: a contract change outside the journal. Step 9 makes it a revision. |
| The ladder L0 to L5 runs scripted. | Only L0 is a test ([test_ladder.cpp](../../tests/test_ladder.cpp)): the planner takes the recorded two-item hello-world plan in **one** call (the "3 calls" counts planner, tests and code); L1 is pending data; L2 and L3 are not written; L4 and L5 are not rungs yet. |
| The depth cap is `Plan::amended`'s. | Two places: `Plan::amended(..., maxDepth = 2)` and `DecisionContext::maxDepth = 2`. |

Facts the design relies on, confirmed: a process is an ordered stage list with at most one `items` stage and predicates over earlier stages
only (`Process::validate`); state is derived on every pass (`derive` in [workflow.cpp](../../src/workflow.cpp)); a coordinator's
integration failure is sent down at most `ascent.maxRoundTrips` (3) times; `maxTotalAttempts` is 10; a failed item stops its branch and
"integration cannot return to planning in this process"; a `better-idea` concern is dropped (`requestIn`); `reviewed@1`'s review is a
`qa` job whose findings nothing reads; every policy decision is recorded with its inputs (`toJson(DecisionContext, Decision)`); a job may
end `lost` (`JobState::lost`) and today a lost agent job counts as a failed attempt.

## 4. The loop as built

### 4.1 Nodes and their kinds

| Kind | Which node | Shape | Delegate | Integrate |
|---|---|---|---|---|
| root | the workflow (id `""`) | the process's root steps: clarify, design, plan | the plan's top-level items | the process's integrate steps (`kit:integrate`, `qa`) |
| branch | an item with children (ids `x.*`) | none of its own (its division made the children) | its children | its own gate over the children's outputs, in rounds (today's coordinator) |
| leaf | an item without children | the author's attempt, then the harness gate | none (a `divide` move makes it a branch) | none |

A node's **work** is derived from its files (`workOf`, section 6.2): `tests` (every file is a test file of its kit), `code` (no test
file), `mixed` (both; new, plan-4 only) or `compose` (no files: a branch). It replaces the persona.

### 4.2 One pass of a leaf

1. **Frame.** Before the first author job: the budget check (estimate over envelope sends a request to the parent, rule 9.12); the
   held check (an open blocking request in scope waits). The author's first attempt writes `scope.json` (B12); the engine checks it
   mechanically when the next stage starts.
2. **Shape.** The author job (`agent`, or `mend-apply`, `decompose`, `rearchitect`, `answer` as today), then the `kit-gate` job.
3. **Critique.** Gate failed: the gate's verdict is the critique. Gate passed: if the process has a reviewer and `trivialWhen` does not
   hold, a `review` job (B8); else mechanical (B9).
4. **Decide.** Gate failed: the **moves** (section 9), today's ladder. Gate passed: the termination rules, then the scope guard on the
   review's findings: `accept` (floor met, no `now` finding), `revise` (next pass with the `now` findings), or `arbitrate`.
5. Delegate and integrate do not apply to a leaf; `divide` turns it into a branch.

Under today's processes (reviewer `none`, statements `off`, stop rules off) step 3 is always mechanical and step 4 on a passing gate is an
implicit acceptance, exactly as today: no decision record is written, so goldens do not move.

### 4.3 One pass of a branch and of the root

A branch's delegate stage starts its children in dependency order (today's `advanceItems` loop, per parent). Its integrate stage runs its
gate in rounds; a failing round sends the failure down to the child it points at (`sendDown`, unchanged) until `budget.passes.branch` rounds
are spent. A passing round is critiqued and decided like a leaf's passing gate, and the decision is a `handUp` record under `iterative`.

The root runs its frame steps, its shape steps (one of which accepts the plan: the root's delegation), its delegate stage over the top-level
items and its integrate steps, each step a job with `when` and `done` predicates as today's job stages. Under `iterative`, the root's
`handUp` decision closes the workflow and its note lists deficiencies.

### 4.4 What a trivial leaf costs

`iterative@2` sets `critique.trivialWhen` to `node.complexity <= 1 && !node.delegates` and `scope` to `echo`: a trivial leaf's frame is the
mechanical echo check, its critique is the gate (no job), its decide is `accept` with review `mechanical`. Hello world under `iterative` runs
exactly the jobs it runs under `standard` (section 13).

## 5. Data formats

### 5.1 `process-2`

Every key is written; an unknown key is refused naming it; numbers are whole except `budget.costUnits`. The file for `standard`:

```json
{"schema": "process-2", "name": "standard", "version": 2,
 "description": "Plan, build every node under the moves (retry, divide, send the tests back, rewrite the card, escalate), integrate.",
 "root": [
  {"name": "plan", "stage": "shape", "when": "always", "done": "plan.present",
   "job": {"step": "planner", "label": "planner", "tool": "mock-planner", "args": ["--task", "${task}", "--out", "${sandbox}/plan.json"],
           "tier": "stub", "wallSeconds": 60, "retries": 1, "accept": "plan"}},
  {"name": "integrate", "stage": "integrate", "when": "stage.build.done && !requests.openBlocking", "done": "job(integrator).succeeded",
   "job": {"step": "integrator", "label": "integration", "tool": "kit:integrate", "args": ["--workflow-dir", "${sandbox}"],
           "tier": "stub", "wallSeconds": 300, "retries": 0, "accept": ""}}],
 "delegate": {"name": "build", "when": "stage.plan.done", "done": "nodes.all(accepted)", "maxDepth": 2},
 "author": {"executor": {"code": "session", "tests": "session"}, "contractSections": true, "memberSections": true, "thrashControl": true,
            "mends": {"enabled": true, "disabled": []}},
 "critique": {"reviewer": "none", "fallback": [], "trivialWhen": "always", "scope": "off", "panel": 1},
 "decide": {"moves": ["pause-harness", "failover-provider", "budget-spent", "think-if-stuck", "resume-section", "tests-disputed",
                      "tests-repeat", "interface-gap", "sections-if-oversize", "divide-if-oversize", "retry", "near-pass-retry", "sections",
                      "divide", "revise-tests", "rearchitect", "escalate"],
            "strategies": ["think", "engine"], "requests": false, "arbitrator": false},
 "budget": {"passes": {"leaf": 10, "branch": 4, "root": 1, "ceiling": 0}, "tokens": 0, "costUnits": 0, "wallSeconds": 0,
            "reservePercent": 20, "estimateFactor": 0},
 "stop": {"converged": 0, "oscillation": 0, "diminishing": false},
 "acceptance": {"statements": "off", "reviewer": "none"},
 "wallSeconds": {"agentLlm": 10800, "agentOther": 120, "gate": 120, "architectLlm": 5400, "architectOther": 120,
                 "reviewLlm": 1800, "reviewOther": 120},
 "resume": {"lostJob": "rerun"},
 "child": {"process": "inherit", "mayNarrow": ["budget", "critique", "delegate", "kit"]}}
```

The file is written compact on one line, ending in a newline, so a registry file is `toJson() + "\n"` byte for byte (the example is indented for
reading). A file may leave out a parameter it does not change (its default is the standard process's); `toJson` writes every one. A `delegate` block
with no key in it is the default delegate. `child.process` is the constant `"inherit"`: no other value is accepted and `set` has no such path.

| Key | Values | Meaning |
|---|---|---|
| `root[]` | up to 12 steps | Today's job stages. `stage` is `frame`, `shape` or `integrate`, and the list is ordered frame, then shape, then integrate (refused otherwise). `name` unique among steps and the delegate block; `job` is today's `JobParams` unchanged (closed tool registry, placeholders, accept `plan` or `brief`). `when` defaults to `always`; `done` defaults to `job(STEP).succeeded`, to `plan.present` for a `plan` accept and to `brief.present` for a `brief` accept (the standard process's own values; process-1 had the first only). A step name may not be a key of the file (`budget`, `stop`, ...: `set` reads the first part of a path as a step or a block). A predicate may read steps before it and the delegate block if it comes before it. |
| `delegate` | object or absent | Absent: the root does not delegate (a process of jobs only). `name` (default `build`) is what `stage.NAME.*` reads; `when` and `done` as today's items stage; `maxDepth` (1 to 8) is the deepest division (replaces the cap in `Plan::amended` and `DecisionContext`). |
| `author.executor` | `code`: session, canvas, fork; `tests`: session, canvas | Today's `leaf.executor.developer` and `.tester`, by work kind; a `mixed` node uses `code`'s. |
| `author.*` | as today | `contractSections`, `memberSections`, `thrashControl`, `mends`: today's leaf parameters, unchanged. |
| `critique.reviewer` | `none`, `independent` | `independent`: a passing gate of a non-trivial node is reviewed by a `review` job. |
| `critique.fallback` | ordered subset of `other-engine`, `fresh-context`, `mechanical` | How a reviewer is found (section 5.4). |
| `critique.trivialWhen` | predicate (node facts) | A node for which it holds is reviewed mechanically and its scope check is the echo. |
| `critique.scope` | `off`, `echo`, `reviewed` | `echo`: the mechanical check of `scope.json`; `reviewed`: also the reviewer's "same meaning?" per statement (always for weak engines, section 12). |
| `critique.panel` | 1, 2 | Reviewers per review; 2 makes conflicting reviews possible (rule 12.1). |

Cross rules the validator adds, because each names a review or a rule that could never happen: `critique.reviewer: independent` needs a non-empty `critique.fallback`; `critique.scope: reviewed`, `critique.panel: 2` and `acceptance.reviewer: not-author` each need `critique.reviewer: independent`; `critique.panel: 2` needs `decide.arbitrator`; `budget.passes.ceiling` is 0 or more than `budget.passes.leaf`; `decide.moves` holds `retry` once at least (a failing node has a local attempt to spend first) and no move twice. Every `process-2` built-in and the settings of `iterative` satisfy them.

| `decide.moves` | ordered move names (section 9) | The ladder on a failing gate. `pause-harness`, `failover-provider`, `budget-spent` must come first, in that order. |
| `decide.strategies` | ordered subset of `think`, `engine` | The manager's strategies when the moves are spent (today's `allow.strategies`; empty list = off). |
| `decide.requests` | bool | Today's `allow.requests`, and under the loop core also contract requests to the parent (section 5.3). |
| `decide.arbitrator` | bool | The termination rules 3 and 4, review conflicts, disputed findings and failed children go to an `arbitrate` job. |
| `decide.sendBack` | bool | A leaf the ladder would fail first asks its parent, once, to revise its contract; a revision rewrites the tests of the old one and gets fresh passes. |
| `budget.passes` | `leaf` 1 to 20, `branch` 1 to 11, `root` 1 (only), `ceiling` 0 to 20 | Passes per node kind; `branch` counts integration rounds (`ascent.maxRoundTrips + 1`); `ceiling` > `leaf`: passes beyond `leaf` up to `ceiling` need an arbitrator's `continue`. |
| `budget.tokens`, `costUnits`, `wallSeconds` | 0 = unlimited | The root's envelope; overridden by `do --budget-tokens N --budget-cost C --budget-wall S`; divided among children (section 5.9). |
| `budget.reservePercent` | 0 to 50 | What a parent keeps for its own integration and critique. |
| `budget.estimateFactor` | 0 to 20 | The "budget too small" check: a leaf whose `card.estimatedTokens() × factor` is over its token envelope asks its parent before working; 0 = off. |
| `stop.converged`, `stop.oscillation` | 0 (off) to 5 | Passes in the window of rules 3 and 4. |
| `stop.diminishing` | bool | Rule 5. |
| `acceptance.statements` | `off`, `required` | Floor point 1 (section 5.6). |
| `acceptance.reviewer` | `none`, `not-author` | Floor point 4. |
| `wallSeconds.*` | as today, plus `reviewLlm`, `reviewOther` | Job wall times. |
| `resume.lostJob` | `attempt`, `rerun` | A `lost` job: counted as a failed attempt (today), or run again at the same pass, no budget spent (rule 5.11). Every built-in sets `rerun` (step 9); `attempt` stays for a file that wants the old counting. |
| `child.mayNarrow` | subset of `budget`, `critique`, `delegate`, `kit` | What a plan-4 node's `narrow` may set (section 5.3). `process` is always `inherit` in increment A. |

`LoopProcess::set(path, value)` keeps today's all-or-nothing contract with paths `STEP.job.wallSeconds`, `STEP.when`, `delegate.maxDepth`,
`author.executor.code`, `critique.reviewer`, `budget.passes.leaf`, `stop.converged`, `wallSeconds.gate`, and lists
(`decide.moves`, `critique.fallback`) set as comma-separated text. `STEP.job.args` is edited in the file (an argument may hold a comma), and a step's `name` and `stage` are not parameters.

### 5.2 Loop facts in the predicate language

The grammar and the existing vocabulary of [predicate.hpp](../../include/sub0squad/predicate.hpp) are unchanged. New atoms read the facts of
**the node the predicate belongs to** (a root step: the root; `trivialWhen`: the node judged). A process is refused when a node fact appears
where no node is in scope (none is today; every place in `process-2` has one).

| Atom | Type | Value |
|---|---|---|
| `node.root`, `node.delegates`, `node.held`, `contract.stale` | truth | the root; has children; an open blocking request holds it; a consumed contract changed since it was accepted |
| `node.pass`, `node.depth`, `node.complexity`, `contract.rev` | number | current pass (0 before the first); dots + 1 (root 0); the plan's 1 to 5 (root: the maximum of its children); revision |
| `budget.left(passes \| tokens \| costUnits \| wallSeconds)` | number | percent of the node's envelope left, 0 to 100; 100 when unlimited |
| `critique.now`, `critique.findings` | number | `now` findings open after the last critique; all findings of it |
| `acceptance.met` | truth | the floor of section 5.6 holds now |
| `evidence.unverified` | number | acceptance statements claimed met without harness evidence |
| `children.all(S)`, `children.any(S)`, `children.count(S)`, `children.count()` | truth, number | over direct children; `S` is `pending`, `running`, `accepted`, `failed`, `held`, `stale`; `all` over none is false |

`Snapshot` gains `struct NodeFacts` (one per evaluation) and `Vocabulary` gains `bool nodeFacts` (built in step 1: a process-1 predicate has none and refuses every atom above, naming it). `children.*` states are not exclusive (a child can be `pending` and `held`, or `accepted` and `stale`), so `NodeFacts::Children` holds `total` as well, and `all(S)` is `count(S) == total`, false over no children. `items.*` keeps its meaning (every item of
the plan); the atom is `nodes.*` (renamed from `items.*` in step 9).

### 5.3 `plan-4` and the node contract

`plan-4` is `plan-3` without `persona`, with a contract revision, constraints, an optional budget and narrowing per node, and acceptance and
constraints at the root:

```json
{"schema": "plan-4", "task": "...", "kit": "web/app@1", "project": "city",
 "acceptance": ["the page opens from disk in Chrome", "at least five applications"],
 "constraints": ["one script file", "no network"],
 "items": [
  {"id": "game", "title": "...", "goal": "...", "files": ["src/game.js", "tests/game.test.mjs"], "deps": ["shell"], "complexity": 3,
   "card": {"context": "...", "contract": "...", "acceptance": ["WASD moves the car", "police respond to the wanted level"],
            "include": [], "notes": [], "examples": []},
   "gate": {"tests": ["tests/game.test.mjs"], "minTests": 3},
   "rev": 1, "constraints": [], "budget": {"passes": 3, "tokens": 0}, "narrow": {"critique.reviewer": "none"}}],
 "scaffold": [], "given": [], "limitations": [], "reasons": []}
```

- **Acceptance statement ids** are `a1`, `a2`, ... by position in `card.acceptance`; the root's clauses are `R1`, `R2`, ... by position in
  `acceptance` (built: a finding's `trace` then names its target without saying whose `a1` it means). A revision that inserts a statement
  renumbers the ones after it; the revision's reason says so.
- **Constraints** are inherited: a node's effective constraints are its own plus every ancestor's; a revision may add, never remove.
- **Budget** (`passes`, `tokens`, `costUnits`, `wallSeconds`) may only be smaller than the parent's division gives (C2); absent: the
  division's share. Written with the fields that are set only; `passes` 0 to 20.
- **Narrow** holds `process-2` paths from `child.mayNarrow` with values that narrow. Built, the narrowable parameters are four:
  `critique.reviewer` (`none`, `independent`), `critique.panel` (1, 2), `critique.scope` (`off`, `echo`, `reviewed`) and `delegate.maxDepth`
  (1 to 8); each is bounded by the nearest ancestor that narrows it, else by the process. Passes are the node's own `budget.passes`, not a
  narrow key (one way to say it), so `budget` in `mayNarrow` governs that object, `critique` and `delegate` their keys, and `kit` has no
  parameter yet. A key outside the four, or a value of the wrong form, is refused at plan validation, naming the key; a value wider than
  its bound is refused against a process (`planNarrowingProblem`).
- **Work kind** (`workOf`) replaces `persona`; plan-4 allows `mixed` nodes. A `compose` node must have children or deps and gate tests (today's
  integrator rule). Today's rules "a tester writes only under `tests/`" and "a developer writes no test" become the derivation itself. Built:
  a test file is a file under `tests/` (the rule plan validation has always had; the kit's `testSuffix` names which tests a gate runs, and a
  plan must be checkable without kits), so `workOf(item)` takes no suffix. Built (step 4): `WorkItem::persona` is **gone** (the design kept it as a
  field derived on reading until step 9; a field nothing may read is legacy the day it is written). Every reader asks `workOf(item)`; the old words come from
  `workWord(work)` (`tests`: tester, `compose`: integrator, `code` and `mixed`: developer) for the few places that still print them (the decision context and its
  record, briefings, run-store actors, prompts), `writesCode(work)` is the old "is a developer", and `engineRoleOf(work)` is the route key (5.4). A plan-3's stated
  persona is read into a local and checked against the files when the plan is read (an unknown word, a tester writing code, a developer writing tests, an integrator
  writing anything, a developer or tester with no files), and `toJson` of a plan-3 writes the word from the work, so a plan-3 keeps its bytes.
- **Tree.** A dotted id's parent must be in the plan (a node's parent is its id up to the last dot), and an id has no empty part.
- **Schema.** `Plan::schema` (3 or 4) is the format a plan was read as and `toJson` writes, so a plan-3 keeps its bytes until step 9
  deletes plan-3 and the field. The plan-4 fields are refused in a plan-3 ("write plan-4"), so a division cannot silently lose them.
- **Revisions.** A contract changes only through `reviseContract` (section 5.4), which journals `workflowContractRevised` with the whole
  new plan (as `workflowPlanAmended` does): `{"id": "w-000001", "node": "game", "rev": 2, "reason": "r-3 contradictory: ...", "by":
  "architect:qwen3-6", "plan": {...}}`. The daemon validates the new plan (structure, kits, C2) before writing it.

`plan-3` is read beside `plan-4` from step 2 (its `persona` must agree with the derived work kind, as today's validation already forces) and
refused from step 9 ("plan-3 is retired: write plan-4 without persona").

### 5.4 Roles, actors and the jobs of a pass

| Role | Job `role` | Tools | Actor (`actorOf`) |
|---|---|---|---|
| author | `agent`, `decompose`, `rearchitect`, `answer`, `mend-apply` | `mock-agent`, `llm-agent`, `llm-fork`, `cli-agent`, `mock-architect`, `llm-architect`, `mend-apply` | `author:<engine>`; `author:mock`; `harness:mend` |
| harness | `gate`, `regate`, and the root's `integrator`, `qa` | `kit-gate`, `kit-integrate`, `qa` | `harness:<tool>` |
| reviewer | `review` (new) | `mock-reviewer`, `llm-reviewer` | `reviewer:<engine>`; `reviewer:mock` |
| arbitrator | `arbitrate` (new) | `mock-arbitrator`, `llm-architect --mode arbitrate` | `arbitrator:<engine>`; `arbitrator:mock` |
| parent | `revise` (new) | `mock-architect --mode revise`, `llm-architect --mode revise` | `author:<engine>` of the parent |
| planner, designer, clarifier | the root's step names | as today | `planner:<engine>` ... |

`actorOf` reads `role`, `tool` and the `--engine` argument (as `ledgerFor` does). The step names `review`, `arbitrate`, `revise`, `regate`
join `agent`, `gate`, `decompose`, `rearchitect`, `answer` as names a root step may not take.

**Finding a reviewer** (`critique.fallback`, in order): `other-engine` is the first configured engine whose name is not the author's and
that `resolveEngine("reviewer")` allows; `fresh-context` is the author's engine in a separate job; `mechanical` is no job. A run with mock
agents uses `mock-reviewer`, whose independence is what the loop script says (default `other-engine`), recorded with `"scripted": true`.
Engine routes and ladder roles are keyed by role from step 4: `author`, `test-author` (a `tests` node), `reviewer`, `arbitrator`,
`planner`, `architect`, `designer`; the persona keys `developer`, `tester` and `integrator` are refused naming their replacement (`retiredRoleProblem`, run by
`WorkflowSpec::fromJson` over `route` and the ladder's roles, and by `--engine-for ROLE=NAME`). A `compose` node is routed as `author` (it runs author jobs only for its
division and its mends); `default` stays the ladder's fallback role.

### 5.5 Records a role writes

All four are written atomically into the pass directory `nodes/<node>/pass-N/` (the root's into `<sandbox>/root/pass-1/`), and the
job's `result.json` carries the summary the engine reads from `exitJson`, as a gate's verdict is read today.

`review-1` (`review.json`), result summary `{"review": {"verdict": "revise", "now": 2, "findings": 5, "independence": "fresh-context"}}`:

```json
{"schema": "review-1", "node": "game", "pass": 1, "reviewer": "reviewer:qwen3-6", "independence": "fresh-context", "scripted": false,
 "contractRev": 1, "artefact": "<content id of the pass's output tree>", "verdict": "revise",
 "statements": [{"id": "a1", "met": true, "evidence": "test:WASD moves the car"}, {"id": "a2", "met": false, "evidence": ""}],
 "scope": [{"id": "a1", "sameMeaning": true}],
 "findings": [{"id": "f1", "question": "wrong", "text": "test asserts colours === 0 for a non-blank scene", "anchor": "tests/game.test.mjs:32",
               "trace": "a3", "value": 3, "cost": "S", "proposed": "now", "fingerprint": "9c1e..."}]}
```

`question` is `gap`, `depth`, `more`, `constraint`, `wrong` or `evidence`; `trace` a statement id, a root clause id (`R1` ...), `contract`
or `extra`; `cost` `S`, `M` or `L`; `proposed` `now`, `register` or `decline`. `fingerprint` defaults to a hash of the lower-cased text with
digits removed plus the anchor's file. At most 20 findings; a statement's `evidence` must name a test in the pass's verdict or a harness
artefact id, else it counts as unverified.

`scope-1` (`scope.json`, written by the author's first attempt beside its files): `{"schema": "scope-1", "node": "game", "contractRev": 1,
"statements": [{"id": "a1", "own": "pressing W accelerates the car"}], "assumptions": [], "exclusions": [], "questions": []}`. The echo check:
every statement id present, none empty, no exclusion repeating a statement's words. A failed check is a finding `{question: "gap", proposed:
"now"}` of the next critique; open `questions` become a contract request to the parent.

`arbitration-1` (`arbitration.json`), result summary `{"arbitration": {"decision": "accept-with-deficiencies"}}`:
`{"schema": "arbitration-1", "node": "game", "pass": 3, "question": "converged", "decision": "accept-with-deficiencies", "intent": false,
"reasons": ["..."], "findings": {"f2": "uphold", "f5": "overturn"}}`. `question` is `conflict`, `dispute`, `converged`, `oscillation`,
`ceiling` or `child-failed`; `decision` is one of `uphold`, `overturn` (a dispute), `accept-with-deficiencies`, `divide`, `ask-parent`,
`continue`, `fail`. `intent: true` raises a non-blocking `question` to the owner with the decision as its provisional default.

`loop-script-1` (`<sandbox>/loop-script.json`, copied from `do --loop-script FILE` at submit; read only by the mock tools), the scripted
agents' whole input beyond today's `--inject`:

```json
{"schema": "loop-script-1",
 "authors":   {"game": {"2": "bug", "3": "ok"}},
 "concerns":  {"game": {"2": [{"kind": "wrong", "text": "finding f1 is wrong: the scene is not blank"}]}},
 "reviews":   {"game": {"1": {"verdict": "revise", "independence": "other-engine", "findings": [ ... ]}, "2": {"verdict": "accept"}}},
 "panel2":    {"game": {"1": {"verdict": "accept"}}},
 "arbitrations": {"game": {"3": {"decision": "accept-with-deficiencies"}}},
 "revisions": {"game": {"2": {"card.acceptance": ["...", "..."]}}},
 "rulings":   {"game": {"1": {"rulings": [{"case": 1, "ruling": "product", "quote": "...", "why": "..."}], "amend": []}}}}
```

`authors` per pass: `ok` (reference files), `bug` (the fixture's defect), `same` (the previous pass's files). A node or pass not named:
reviews `accept` with no findings, arbitrations `fail`, authors as `--inject` says.

### 5.6 The acceptance floor and the records of a decision

`floorOf(node)` (pure) evaluates the design's six points from the record:

| Point | Holds when | Deficiency otherwise |
|---|---|---|
| 1 statements | `acceptance.statements` is `off`; or every statement is met by a passing test that `covers` it (5.7) or by a review statement citing harness evidence | `unevidenced:aN` |
| 2 harness evidence | the evidence named is a `kit-gate` (or `regate`, root `kit-integrate`) job's verdict | `unverified:aN` |
| 3 test intent | the gate's verdict passed (it applies the rule) | (the gate fails instead) |
| 4 reviewer | `acceptance.reviewer` is `none`; or a review by a reviewer whose actor is not the author's; or the node is trivial (mark `mechanical`) | `unreviewed` (marks: `fresh-context`, `scripted`) |
| 5 requests | no open blocking request in scope | holds the node; an open non-blocking one adds `open-requests`, unless it is a worker's own (closed by the harness once a pass of its node is accepted; one about a test that was set aside stays open, and is named when the run ends) or the arbitrator's question to the owner (its decision stands; the question stays in the inbox and the run's note names it) |
| 6 children | a branch's last integration round passed after every child was accepted | holds the node |

Plus `budget-spent` (accepted at the budget's end with `now` findings open), `contract-request-declined:<rid>` and `restored` (an earlier
pass's output stands).

Decision records keep today's shape (`workflowDecision`: item, attempt, action, tier, JSON). New actions, written only when the process asks
for critique, statements or stop rules (so today's processes write none):

```json
{"action": "accept", "node": "game", "pass": 2, "outcome": "accepted-with-deficiencies", "review": "fresh-context",
 "deficiencies": ["unevidenced:a4"], "statements": [{"id": "a1", "met": true, "by": "harness:kit-gate", "evidence": "test:WASD moves the car"}],
 "findings": {"now": 0, "registered": [{"id": "f6", "text": "day and night cycle", "value": 2, "cost": "M", "trace": "extra"}],
              "declined": [{"id": "f7", "reason": "cost L over the remaining budget"}]},
 "spend": {"passes": 2, "tokens": 5321, "costUnits": 0.0, "wallSeconds": 95.2}, "stop": "done", "reasons": ["..."]}
```

`revise` (`take`: the finding ids of the next pass, plus `registered`, `declined`, `reasons`), `arbitrate` (the question), `continue`
(rule 5's one-time reason), `askParent` (budget too small, contract request), `handUp` (a branch or the root: `outcome` accepted,
accepted-with-deficiencies, held or failed; `statements`; `contractRequests`; `registered`; `spend`; `children` counts). The tier field holds
the review's independence for `accept`. A workflow under `iterative` ends with "all nodes accepted; integration passed" plus "; accepted with
deficiencies: game (unevidenced:a4)" when any node carries one: never the clean note.

### 5.7 The test-intent rule (judge)

A test declares its intent in a comment on one of the (at most three) comment lines directly above its declaration, in the test file's comment
syntax (`//`, `/* */`, `#`); blank lines between the comment and the declaration do not matter and a line of code ends the comment. (The design
said these are the lines `passOnStubExplained` reads today. It read the one non-blank line above; built, `intentsOf` is the one reader of these comments and
`passOnStubExplained` is written over it, so no earlier use is lost.)

```
// intent: guard: the stub already returns an empty list   covers: a2
test('an empty input gives no tokens', () => { ... });
```

`intent:` is `new`, `preserve`, `fix` or `guard: <reason>` (the reason required); `covers:` lists statement ids of the node whose gate runs
the test. No `intent:`: `preserve` when a test of that name passed in the node's last accepted verdict (`GateObservation::lastPassing`, read by the gate from the
latest earlier attempt whose verdict passed), else `new`. A comment that is wrong (an intent that is none, a `guard` with no reason, a `covers:` entry that is no
id) is a mismatch of its test with its own explanation, never silently `new`; `covers:` ids are checked for form only (whose statement `a2` is depends on which
node's gate runs the test).

The **baseline** of a pass: the starting files (kit, fixture stubs, plan scaffold and given tests), the accepted outputs of the dependency
closure, the node's own last accepted output if any, then this pass's **test files only** (`buildBaseline`). The **after** workspace is today's.

| Intent | On the baseline | After |
|---|---|---|
| `new` | fails, by an assertion (not a load error, a timeout, a crash or `S0Q-INFRA`) | passes |
| `preserve` | passes | passes |
| `fix` | fails, by an assertion | passes |
| `guard` | either | passes |

A `new` test that passes on the baseline does not refuse the suite on its own (changed 2026-12-16, after a real run lost three test nodes to negative cases a
stub already answers). It is listed in the verdict's `unproven`. The suite is refused only when fewer `new` and `fix` tests fail there than the node's minimum (or
than the node wrote), or when a statement that `new` tests cover has none that fails there. A crash, a timeout or a file that does not load still refuses.

Which tests the rule judges: the tests the node itself wrote in this pass (its `tests` or `mixed` files): a test is the node's own when its file is in
`GateObservation::ownTests`, the paths of the item's files under `tests/` (`observationOf`; a tester with none named: every test). A `tests` node has no code of
its own, so only the baseline column applies (it is today's stub run, so no second run is made); its tests' "after" is the gate of the node that consumes them. A
`code` node consumes others' tests and is judged as today's developer: every test passes. A `mixed` node gets both runs in one gate job, the baseline first.

A test **fails by an assertion** when it ran, failed and was not cut off: its message does not say it timed out, was cancelled, killed or crashed (`endedInCrash`:
the harnesses' "test timed out after N ms", node's "cancelled by parent", a segmentation fault, an abort). A test whose file failed to load or to build on the
baseline never ran there (`absent`): a mismatch for `new`, `fix` and `preserve` (a `guard` needs nothing of the baseline), so a `mixed` node's tests import only
what exists before the change, or reach new names through the module so that a missing name fails the test and not the file. A skipped or todo test counts
neither way.

In the judge ([verdict.cpp](../../src/verdict.cpp), section 7.1 of the kit core) the rule is row 9, the only test rule since step 9 (`judge.testRule: "intent"`; a kit that names `testerRule` is refused with the replacement): rows 6 and 8 first; then each judged test against the table; a mismatch is the new class
`intentMismatch` (task category, spends a pass) whose finding names the test, its intent, the baseline outcome and one next step ("a `new`
test must fail before the change; this one passes on the baseline, so it does not test the new behaviour; if it rightly passes, write
`intent: guard: <reason>`"). Skipped and todo tests count neither way. `GateObservation` gains `std::optional<RunReport> baseline`,
`std::vector<std::string> ownTests` (paths), `statementIds` and `lastPassing`; `Verdict` gains `std::vector<StatementEvidence> statements` (`{id, tests}`: the
statements a passing test covers) and `passing` (the names of every test that passed), which is what `FloorInput::coveredByTests` and `passingTests` are filled
from. Both are filled for a node that has statements and was run after its change, not for a tester (a test that passes on its stub is a guard, not evidence; the
node that consumes its tests is judged on them), and are written to `verdict-1` only when there are some; since step 9 the gate always supplies `ownTests`, `statementIds` and `lastPassing` (intent is the only rule), so a verdict file of a node with tests lists its passing tests. `describeRules` renders the rule for the worker's facts.

In the gate ([kit_gate.cpp](../../src/kit_gate.cpp)): there is no `--test-rule` (step 9 removed it, with `acceptance.testRule`); a kit's rule that is no rule is judged as a
harness-category verdict that says so. When the node is not a tests node but wrote test files that its gate runs, the gate builds the baseline workspace `pass-N/ws-base/` (removed at the end, and by the sweep
of a killed gate), runs those tests in it first (`stubRun`, within 30 % of the budget, the build kept in `ws/baseline/` so that a C++ build is configured once) and
records the report as `baseline` in `observation.json`. The observation-reuse key adds the baseline workspace's bytes, so identical bytes with another baseline (the
node's own accepted output changed in between) are observed again. `kit replay` judges every attempt it reads under `--rules intent` too; it has no baseline to
rebuild, so a node that wrote tests and code is judged there as a developer, and a tester's recorded stub run is its baseline as it is in the gate.

**Evidence for a tests node's statements (decided in step 9).** A tests node's statements are NOT evidenced by its own run: its tests are judged by their intent (a `new`
test fails on the baseline, a `guard` carries its reason), a pass on its stub is a guard and never evidence (`addEvidence` skips `Role::tests`), and the node is
accepted by that intent verdict alone. A statement is evidenced only when a passing test that `covers:` it passes in a node that integrates with the code (a `code` or
`mixed` node, or the root's integrate), and the plan-level floor checks statements across the whole tree, so a tests node therefore states no acceptance of its own
and the plan check does not ask for it (`planCheck` exempts a node that writes only tests; its tests' `covers:` ids name the statements of the node that consumes them).
The census of the reviewer's requests shows the consequence: a code node's verdict now lists `Passing tests (the only evidence that a statement is met)`.

### 5.8 Termination rules

`stopRule(StopInput)` (pure) runs after every critique of a passing gate, first that holds. **Built with `held` (rule 6) first:** nothing may be
accepted while a blocking request is open (floor point 5), so no other rule may decide before it; the table keeps the design's numbers.
The pass limit is `envelope.passes`, or `envelope.ceiling` once an arbitrator's `continue` is granted; rule 5's `continue` is the review's, once.

| # | Rule | Precise test over the node's passes | Result |
|---|---|---|---|
| 1 | done | floor met and no `now` finding after the guard | `accept` |
| 2 | budget spent | passes ≥ `budget.passes` (with `ceiling`: an arbitrator's `continue` lets it reach the ceiling once), or tokens, cost or wall at 100 % of the envelope | `accept` with `budget-spent` and the open findings registered; a node whose gate never passed fails (the moves' `budget-spent`) |
| 3 | converged without done | the pass's artefact is the one the pass before was reviewed on (it changed nothing), or `stop.converged` passes in a row with the same count of met statements and no `now` finding resolved | `arbitrate` (`converged`) |
| 4 | oscillation | a fingerprint resolved at pass k is raised again by pass k + `stop.oscillation`; or the pass's artefact content id equals an earlier pass's other than the one before | `arbitrate` (`oscillation`), both sides recorded |
| 5 | diminishing returns | `stop.diminishing` and the last pass resolved only value-1 findings, or spent more than twice the tokens of the pass before for fewer resolved findings | `accept` unless the review asked `continue` with a reason; one `continue` per node |
| 6 | held | an open blocking request in scope | wait; wall time is the sum of job durations, so it pauses by itself |

On a failing gate the moves decide (section 9); their `budget-spent` is rule 2 for that path. Without an arbitrator (`decide.arbitrator`
false) rules 3 and 4 accept with deficiencies `converged` or `oscillating`.

**The scope guard** (`guardDisposition`, pure, the design's section 6): `constraint` and `wrong` are always `now` (one traced to `extra` is what its
reviewer proposed; a `wrong` one traced to `contract` that an accepting review only registered is `askParent`: work and contract differ, and the author can
change neither side. When the node may make no further pass, what the parent was to settle is registered with the deficiency `contract-unsettled`).
Where the author objects too, and both speak of the tests, the judge of the tests on trial settles it first (`Trial::contradiction`, `referee.hpp`). A finding traced to a
statement, a root clause or `contract` is `now` when its cost fits `budget.left(tokens)` (S ≥ 10 %, M ≥ 25 %, L ≥ 50 %), else an
`askParent` contract request; an `extra` finding is `register`, except one per pass with cost S, value 3, more than half the budget left
and no change to a contract outside the node. Ahead of all of that, a reviewer's finding worth 1 (not `extra`) is
`register` when the review accepted the work and did not ask for it now, when the review found every statement met, or when an earlier pass of the node registered
the same fingerprint (`FindingStanding`); what the harness itself raises is not. It is asked once: what the decision took is kept as the pass's `review-settled.json` (`settledReview`),
and the next pass is told that, never the reviewer's proposals. Duplicate fingerprints within a node merge (the register-flood rule's first line).

### 5.9 Budgets

- **Envelope** per node: the root's from the process or the run's flags; each parent keeps `reservePercent` and divides the rest among its
  children in proportion to `complexity` (a node's own `budget` narrows its share); passes per node kind come from `budget.passes`, never
  divided. Zero stays unlimited all the way down.
- **Spend** of a node is over its subtree: tokens in plus out and cost units from the ledger records whose `item` is the node or starts
  with `node + "."` (the root: every record of the workflow); wall time the sum of `finishedAt − startedAt` of those jobs; passes the
  node's attempt count as today's `totalAttempts` counts it (mends, answers, failovers and lost re-runs excluded).
- **Where it is read:** `WorkflowSettings` gains `std::span<const LedgerRecord> ledger`. The daemon keeps each running workflow's records
  in memory, loads them at start from `store/` (`readStoreLedger`), writes any missing one for a finished job of the workflow (a crash
  between `jobFinished` and `ledgerFor`), and appends in `ledgerFor` before `advanceWorkflows`, which already follows it.
- A pass is never cut short: spend is checked at decisions, so one pass can overshoot; the record says by how much.

### 5.10 Stale marking

A node consumed its own contract, its parent's (for constraints) and its dependencies' contracts as they stood when its author job was
submitted (B11: `JobRecord` keeps the journal sequence of its submission in memory; `workflowContractRevised` records keep theirs).

- Its **own** contract revised after its accepting pass: it reopens; the next pass's feedback is the revision.
- A **dependency's or the parent's** contract revised after its accepting pass: it is `stale`. When its dependencies are accepted again,
  a `regate` job runs its gate on its accepted output in today's workspace. Pass: it is accepted again (no pass spent). Fail: it reopens at
  the next pass with that verdict as its failure. Accepted work is never thrown away while stale; dependants of a stale node wait.

### 5.11 Resume at stage grain

State is derived on every pass, as today. Added: a job of a pass that ended `lost` (or a gate with no verdict, as today) under
`resume.lostJob: rerun` runs again at the same pass and role, once, spending nothing; a second loss raises today's blocking `blocker`
request from `harness`. A decision for a node and pass is looked up before deciding and never taken twice (today's `decisionFor`). Budget
spend is re-read from the ledger at start (5.9). The stage of a node is a function of its jobs and decisions, so a restarted daemon derives the
same next actions; `test_loop_cases` `crash-resume` kills the daemon between the author job and the review and compares.

## 6. Types and signatures

New headers in `include/sub0squad/`, sources in `src/`. Sketches show members and signatures; Doxygen on each in the code.

### 6.1 `loop_process.hpp` (L2)

```cpp
enum class LoopStage { frame, shape, critique, decide, delegate, integrate };

struct RootStep { std::string name; LoopStage stage = LoopStage::shape; std::string when = "always", done; JobParams job; };
struct DelegateParams { std::string name = "build", when = "always", done = "nodes.all(accepted)"; int maxDepth = 2; };
struct AuthorParams { std::string codeExecutor = "session", testsExecutor = "session"; bool contractSections = true, memberSections = true,
                      thrashControl = true, mendsEnabled = true; std::vector<std::string> mendsDisabled; };
struct CritiqueParams { std::string reviewer = "none"; std::vector<std::string> fallback; std::string trivialWhen = "always", scope = "off"; int panel = 1; };
struct DecideParams { std::vector<Move> moves; std::vector<std::string> strategies; bool requests = false, arbitrator = false; };
struct BudgetParams { int leafPasses = 10, branchPasses = 4, rootPasses = 1, ceiling = 0; long long tokens = 0; double costUnits = 0;
                      int wallSeconds = 0, reservePercent = 20, estimateFactor = 0; };
struct StopParams { int converged = 0, oscillation = 0; bool diminishing = false; };
struct AcceptanceParams { std::string statements = "off", reviewer = "none", testRule = "kit"; };
struct WallParams { int agentLlm = 10800, agentOther = 120, gate = 120, architectLlm = 5400, architectOther = 120, reviewLlm = 1800, reviewOther = 120; };

/// `process-2`: the node loop as data (docs/architecture/loop-core.md section 5.1).
struct LoopProcess
{
    std::string name; int version = 2; std::string description;
    std::vector<RootStep> root;
    std::optional<DelegateParams> delegate;
    AuthorParams author; CritiqueParams critique; DecideParams decide; BudgetParams budget; StopParams stop;
    AcceptanceParams acceptance; WallParams wall; std::string lostJob = "attempt"; std::vector<std::string> mayNarrow;

    [[nodiscard]] const RootStep* step(std::string_view name) const;
    [[nodiscard]] bool producesPlan() const;
    [[nodiscard]] std::string validate() const;                 ///< "" or the first problem, naming the key
    [[nodiscard]] std::string toJson() const;                   ///< every key, in the order of section 5.1
    [[nodiscard]] static std::expected<LoopProcess, std::string> fromJson(std::string_view text);
    [[nodiscard]] std::expected<void, std::string> set(std::string_view path, std::string_view value);
    [[nodiscard]] std::expected<void, std::string> removeStep(std::string_view name);
    [[nodiscard]] std::vector<std::string> parameterPaths() const;
    bool operator==(const LoopProcess&) const = default;
};

/// Today's process in loop form (steps 1 to 8 only; deleted in step 9). Refuses a process-1 with no loop form, naming the stage.
[[nodiscard]] std::expected<LoopProcess, std::string> fromProcess1(const Process& old);
[[nodiscard]] const std::vector<LoopProcess>& builtinLoopProcesses();        ///< parsed once from the embedded registry/processes/*@2.json
[[nodiscard]] std::expected<LoopProcess, std::string> findLoopProcess(std::string_view name, const std::filesystem::path& userDir);
[[nodiscard]] std::vector<std::string> loopProcessNames(const std::filesystem::path& userDir);
```

`JobParams`, `StageTool` and `stageTools()` move from `process.hpp` to `loop_process.hpp` in step 9 (step 1 includes `process.hpp`). So that the two formats check a job once, step 1 adds `validateJob(job, where, loopCore)` and `validProcessName` to `process.hpp` (extracted from `process.cpp`, behaviour unchanged for process-1; `loopCore` also reserves the step names `review`, `arbitrate`, `revise`, `regate`), and `LoopProcess` calls them. Built as specified except: `DecideParams::moves` defaults to `allMoves()`, `strategies` to `{think, engine}` and `mayNarrow` to all four keys (a file that leaves them out means the standard process), and `fromProcess1` gives the converted process `version = old.version + 1` (the `@2` files). `findLoopProcess` and `loopProcessNames` repeat the user-file lookup of `findProcess` and `processNames` until step 9 deletes those.

### 6.2 `node.hpp` (L2)

```cpp
enum class Work { code, tests, mixed, compose };
[[nodiscard]] Work workOf(const WorkItem& item);                                     ///< from its files (section 4.1); a test file is a file under `tests/` (5.3)
[[nodiscard]] std::string parentOf(std::string_view id);                             ///< "" for a top-level item and for the root
[[nodiscard]] int depthOf(std::string_view id);                                      ///< root 0, "a" 1, "a.b" 2
[[nodiscard]] std::vector<const WorkItem*> childrenOf(const Plan& plan, std::string_view id);
[[nodiscard]] std::vector<std::string> statementIds(const WorkItem& item);           ///< a1..aN
[[nodiscard]] std::vector<std::string> rootClauseIds(const Plan& plan);              ///< R1..RN
[[nodiscard]] std::vector<std::string> ancestorsOf(std::string_view id);             ///< nearest first, ending with the root ""
[[nodiscard]] std::vector<std::string> constraintsOf(const Plan& plan, std::string_view id);   ///< own and inherited
/// "" or why `revised` widens `before` (budget, constraints, narrow keys) or is not a revision of it (id, files, deps, kit, region stay; rev + 1).
[[nodiscard]] std::string narrowingProblem(const WorkItem& before, const WorkItem& revised, const std::vector<std::string>& mayNarrow);
/// "" or the first node whose `narrow` or `budget` the process does not allow or does not narrow; `narrowKeyProblem(key, value)` is the form check
/// (`Plan::validate` runs it, with no process). `revisedItem(before, changes)` is the one way a contract changes (D1): the whole item with the
/// changes made and `rev + 1`, for `revisablePaths()` only (title, goal, complexity, card.*, constraints (added to), gate.*); `FieldChange` is a
/// scripted or a parent's change. `workWord(work)` is the word the old engine reads, `writesCode(work)` and `engineRoleOf(work)` its two questions of the work kind.
[[nodiscard]] std::string planNarrowingProblem(const Plan& plan, const LoopProcess& process);

struct ContractRevision { std::string node; int rev = 1; std::string reason, by; std::uint64_t seq = 0; };
/// The revision of `node`'s contract in force at journal sequence `seq` (1 when never revised).
[[nodiscard]] int revisionAt(std::span<const ContractRevision> revisions, std::string_view node, std::uint64_t seq);
/// Own-contract change (reopen) or consumed-contract change (stale) since the accepting author job's submission. Consumed: every ancestor's, the
/// root's included (constraints, acceptance), and the DIRECT dependencies' (a dependency's own dependencies reach it through the dependency
/// going stale); a revision at the submission's own sequence was consumed by it. Own beats consumed.
enum class Staleness { fresh, reopen, stale };
[[nodiscard]] Staleness stalenessOf(const Plan& plan, std::span<const ContractRevision> revisions, std::string_view node, std::uint64_t acceptedSeq);
```

### 6.3 `budget.hpp` (L2)

```cpp
struct Envelope { int passes = 0, ceiling = 0; double tokens = 0, costUnits = 0, wallSeconds = 0; };   ///< 0: unlimited; ceiling: leaves, needs an arbitrator's continue
struct Spend { int passes = 0; double tokens = 0, costUnits = 0, wallSeconds = 0; };
[[nodiscard]] Envelope envelopeOf(const LoopProcess& process, const Plan& plan, std::string_view node, const Envelope& root);
[[nodiscard]] Spend spendOf(std::string_view node, std::span<const LedgerRecord> ledger, std::span<const JobRecord* const> jobs, int passes);
[[nodiscard]] int leftPercent(const Envelope& e, const Spend& s, std::string_view kind);   ///< "passes", "tokens", "costUnits", "wallSeconds"; -1 otherwise
[[nodiscard]] int leftPercent(const Envelope& e, const Spend& s, NodeFacts::Budget kind);  ///< the same by the predicate's own enum
[[nodiscard]] std::string budgetProblem(const LoopProcess& process, const Plan& plan, const Envelope& root);   ///< "" or the node whose own budget is over its share (C2)
```

### 6.4 `review.hpp` and `termination.hpp` (L2)

```cpp
enum class Question { gap, depth, more, constraint, wrong, evidence };
enum class Disposition { now, registered, declined, askParent };   // a file says now|register|decline; askParent is only the guard's
struct Finding { std::string id, text, anchor, trace, fingerprint; Question question = Question::gap; int value = 1; char cost = 'S'; Disposition proposed = Disposition::now; };
struct StatementCheck { std::string id; bool met = false; std::string evidence, by; };   // `by` is written by the floor only
struct Review { std::string node; int pass = 1; std::string reviewer, independence, artefact, verdict; bool scripted = false; int contractRev = 1;
                std::vector<StatementCheck> statements; std::vector<std::pair<std::string, bool>> scope; std::vector<Finding> findings; };
struct Scope { std::string node; int contractRev = 1; std::vector<std::pair<std::string, std::string>> statements;
               std::vector<std::string> assumptions, exclusions, questions; };
struct Arbitration { std::string node, question, decision; int pass = 1; bool intent = false; std::vector<std::string> reasons; std::map<std::string, std::string> findings; };
struct LoopScript { /* authors, concerns, reviews, panel2, arbitrations, revisions, rulings, as section 5.5 */ };
// toJson / ...FromJson for each (unknown keys refused, limits as 5.5); fingerprintOf(text, anchor).
[[nodiscard]] Disposition guardDisposition(const Finding& f, int tokensLeftPercent, bool extraTakenThisPass, bool changesOtherContract, const FindingStanding& standing = {});
[[nodiscard]] std::vector<std::string> scopeProblems(const Scope& scope, const WorkItem& item);
struct Floor { bool met = false, holds = false; int unverified = 0; std::vector<std::string> deficiencies, marks; std::vector<StatementCheck> statements; };
[[nodiscard]] Floor floorOf(const FloorInput& in);   ///< FloorInput (built): process acceptance, statement ids, covering tests, passing tests, harness artefacts, gate passed, trivial, author actor, review, requests, branch facts, budget-spent, declined requests, restored
// also built: LoopScript lookups (author, concern, review, secondReview, arbitration, revision), mergeFindings (duplicates by fingerprint, counted)

struct PassRecord { int pass = 0; bool gatePassed = false; int statementsMet = 0, nowOpen = 0, nowResolved = 0, maxResolvedValue = 0;
                    std::vector<std::string> raised, resolved; double tokens = 0; std::string artefact; bool continueAsked = false; };
enum class StopKind { none, done, budget, converged, oscillation, diminishing, held };
struct StopVerdict { StopKind kind = StopKind::none; bool continued = false; std::vector<std::string> reasons; };   // continued: rule 5's one `continue` was granted
struct StopInput { std::span<const PassRecord> history; StopParams stop; Envelope envelope; Spend spent; bool held, floorMet, continueUsed, ceilingGranted; };
[[nodiscard]] StopVerdict stopRule(const StopInput& in);   // built as a struct: eight positional parameters, four of them bools, are written wrong
enum class StopAction { proceed, accept, acceptWithDeficiency, arbitrate, wait };
[[nodiscard]] StopAction actionOf(const StopVerdict& v, bool arbitrator);   // rules 3 and 4 without an arbitrator accept with `deficiencyOf(kind)`
[[nodiscard]] std::string_view deficiencyOf(StopKind kind);                 // budget-spent, converged, oscillating
```

### 6.5 `moves.hpp` (L2)

```cpp
enum class Move { pauseHarness, failoverProvider, budgetSpent, thinkIfStuck, resumeSection, testsDisputed, testsRepeat, interfaceGap,
                  sectionsIfOversize, divideIfOversize, retry, nearPassRetry, sections, divide, reviseTests, rearchitect, escalate };
[[nodiscard]] std::optional<Move> parseMove(std::string_view name);
[[nodiscard]] std::string_view toString(Move m);
[[nodiscard]] const std::vector<Move>& allMoves();                          ///< today's order
/// The switches of today's `leaf.allow.*` and the move list they mean (step 1; `fromProcess1` and the grid of 11.2 use it).
struct MoveAllows { bool decompose = true, sections = true, reviseTests = true, rearchitect = true, escalate = true, thinkFirst = true, nearPassRepair = true; };
[[nodiscard]] std::vector<Move> movesOf(const MoveAllows& allows);
/// The ladder: the first move in `order` whose guard holds, else fail. Equal to RulePolicy::decide for movesOf(allows) (step 1 proves it).
[[nodiscard]] Decision chooseMove(const DecisionContext& ctx, std::span<const Move> order);
/// The rungs a move list lacks, in the names `processLacks` writes today (decompose, sections, reviseTests, rearchitect, escalate, thinkFirst).
/// A rung is lacking when NONE of its moves is in the list (`divide` alone gone leaves `decompose` present through `divide-if-oversize`).
[[nodiscard]] std::vector<std::string> lacksOf(std::span<const Move> order);
class MovePolicy final : public IDecisionPolicy { public: explicit MovePolicy(std::vector<Move> order);
    [[nodiscard]] Decision decide(const DecisionContext& ctx) const override; [[nodiscard]] const char* name() const override { return "moves-1"; } };
```

### 6.6 `workflow_jobs.hpp` and `loop_engine.hpp` (L2)

```cpp
// workflow_jobs.hpp: what both engines build (extracted from workflow.cpp in step 6, unchanged in behaviour)
[[nodiscard]] std::expected<JobSpec, std::string> agentJob(const WorkflowRecord&, WorkflowSettings&, const WorkItem&, int attempt, const std::string& tier, const AuthorParams&, const WallParams&);
[[nodiscard]] JobSpec gateJob(const WorkflowRecord&, const WorkflowSettings&, const WorkItem&, int attempt, const std::string& tier, int wallSeconds, std::string_view role = "gate");
[[nodiscard]] JobSpec architectJob(const WorkflowRecord&, const WorkflowSettings&, const WorkItem&, int attempt, const char* mode, const WallParams&);
[[nodiscard]] std::expected<JobSpec, std::string> reviewJob(const WorkflowRecord&, WorkflowSettings&, const WorkItem&, int attempt, const std::string& independence, const WallParams&);
[[nodiscard]] std::expected<JobSpec, std::string> arbitrateJob(const WorkflowRecord&, WorkflowSettings&, std::string_view node, int attempt, std::string_view question, const WallParams&);
[[nodiscard]] std::string actorOf(const JobSpec& spec);
// and: retryLost (today's retryLostGate, for any role), the mend, request and strategy decisions, mendIn, verdictOf, gateTestsIn, requestIn,
// concernDisputesTests, answerIn, reviewOf (exitJson -> review summary), arbitrationOf.

// loop_engine.hpp
[[nodiscard]] std::vector<WorkflowAction> advanceLoop(const WorkflowRecord& wf, const JobStore& jobs, const WorkflowSettings& settings);
struct NodeStatus { std::string id, parent, work, stage, state, outcome, waitingOn; int pass = 0, passBudget = 0, contractRev = 1;
                    bool stale = false; std::vector<std::string> deficiencies; };
[[nodiscard]] std::vector<NodeStatus> nodeStatuses(const WorkflowRecord& wf, const JobStore& jobs, const WorkflowSettings& settings);
```

`advance` dispatches to `advanceLoop` when `wf.spec.loopCore` (steps 6 to 8) and is `advanceLoop` from step 9; `stageStatuses` and
`itemStatuses` are projections of the derived loop state under the loop core with today's strings. `WorkflowAction::Kind` gains
`reviseContract` (the node and the pass whose `contract.json` the daemon validates, writes into `plan.json` and journals). `WorkflowRecord`
gains `std::vector<ContractRevision> revisions`; `JobRecord` gains `std::uint64_t submittedSeq` (in memory, set by `JobStore::apply`, not
serialised). `WorkflowSpec` gains `bool loopCore` (written only when true, so specs read as before), `std::string loopScript` and
`Envelope rootBudget` (written only when set).

## 7. Module layout and layering

| Unit | Layer ([Layers.cmake](../../cmake/Layers.cmake)) | Holds |
|---|---|---|
| `loop_process` | L2 domain | `process-2`, converter (until step 9), built-in processes from the embedded registry |
| `moves` | L2 | the ladder as an ordered list |
| `node`, `budget`, `review`, `termination` | L2 | contracts, revisions, staleness; envelopes and spend; role records, scope guard, floor; stop rules |
| `workflow_jobs` | L2 | job builders and exitJson readers shared by both engines (from `workflow.cpp`) |
| `loop_engine` | L2 | `advanceLoop`, `nodeStatuses` |
| `predicate`, `verdict`, `plan`, `policy`, `ledger`, `workflow` | L2 (existing) | loop facts; intent rule; plan-4; `RulePolicy` deleted in step 9; unchanged; dispatch and records |
| `kit_gate`, `kit_replay` | L3 (existing) | baseline run, statements, `--test-rule`; replay under `intent` |
| `sandbox` | L3 (existing) | `mock-reviewer`, `mock-arbitrator`, loop-script authors in `mock-agent`, `mock-architect --mode revise\|arbitrate\|referee` |
| `reviewer` | L4 agents (new) | `llm-reviewer` |
| `architect`, `briefing`, `llm_agent`, `fork`, `canvas_agent` | L4 (existing) | modes `revise`, `arbitrate`; feedback reads the previous pass's `review.json`; the author writes `scope.json` under `iterative` |
| `daemon_workflow`, `daemon_jobs` | L5 | `reviseContract`; ledger cache for budgets |
| `cli*`, `cmd_process`, `portal_work` | L6 | `--loop-core`, `--loop-script`, `--budget-*`; `process` verbs on `process-2` (step 9); node status |

No L2 unit includes an L3 header: `loop_engine` reads verdicts and reviews from job records, as `workflow.cpp` does. `kit_snapshot` (L2)
stays the one reader of kits for the engine (`kitOfItem` gives `testSuffix` for `workOf`).

## 8. Today's processes on `process-2`

Every `process-1` built-in becomes one `@2` file that `fromProcess1` produces byte for byte (step 1 proves it); the converter rule per
stage: a job stage before the items stage whose `accept` is `brief` is a `frame` step, any other before it a `shape` step, any after it an
`integrate` step; the items stage becomes `delegate` (name, entry, exit), `author` (executors, sections, mends), `decide` (moves from the
allow flags, section 9; `strategies` `[think, engine]` or `[]`; `requests`), `budget.passes.branch = ascent.maxRoundTrips + 1`,
`budget.passes.leaf = 10`, `wallSeconds` from the leaf's; a process with no items stage has no `delegate` (and so no stage is "before" or "after" one: every job stage is a `shape` step, or a `frame` step when it accepts a brief). Refused: a plan-accepting stage
after the items stage, or a job stage before it whose tool integrates the plan (`needsPlan`) when a delegate follows.

| Process | Root steps (stage: name tool) | Delegate | Author | Decide |
|---|---|---|---|---|
| `standard` | shape: plan `mock-planner`; integrate: integrate `kit:integrate` | build | session, session | all 17 moves |
| `sections` | as standard | build | fork, canvas | without `divide-if-oversize`, `divide` |
| `reviewed` | as standard, then integrate: review `qa` (when `stage.integrate.done`) | build | session, session | all 17 |
| `planned` | shape: plan `llm-planner` (tier local, 7200 s, 2 retries) ; integrate as standard | build | session, session | all 17 |
| `clarified` | frame: clarify `plan-questions` (accept brief); shape: plan `mock-planner` (when `stage.clarify.done`); integrate | build | session, session | all 17 |
| `designed` | shape: design `llm-designer`, plan `llm-planner --design` (when `stage.design.done`); integrate | build | session, session | all 17 |
| `iterative` (new) | as `planned` | build (`maxDepth` 4) | session, session | all 17, `requests` and `arbitrator` on |

All six keep `critique.reviewer: none`, `scope: off`, `acceptance` all off and `stop` off: their behaviour is today's, which is what the
parity steps prove. `iterative@2` differs only in its settings: `critique {reviewer: independent, fallback: [other-engine, fresh-context,
mechanical], trivialWhen: "node.complexity <= 1 && !node.delegates", scope: echo, panel: 1}`, `budget {passes: {leaf: 3, branch: 4, root: 1,
ceiling: 5}, reservePercent: 20, estimateFactor: 6}`, `stop {converged: 2, oscillation: 2, diminishing: true}`, `acceptance {statements:
required, reviewer: not-author, testRule: intent}`, `resume {lostJob: rerun}`. These are the "settings of one process" the design asks for:
the processes differ in root steps, executors and moves, and every other setting is shared.

## 9. Moves: the ladder as data

| Move | Today's `RulePolicy` branch | Removed by today's flag |
|---|---|---|
| `pause-harness` | failure class of the harness category: `pause` | (always present) |
| `failover-provider` | provider category: `failover` to the next sibling engine, else `pause` | (always present) |
| `budget-spent` | `totalAttempts >= maxTotalAttempts`: `fail` | (always present) |
| `think-if-stuck` | stuck near pass, think not tried: `think` | `allow.thinkFirst` |
| `resume-section` | unaccepted section, think not tried: `retry`, or `think` when the attempt before also left one | `allow.thinkFirst` |
| `tests-disputed` | a concern disputes the tests (`wrong` or `contradictory` naming a test file, or any kind naming a failing test): `reviseTests`, once, and once more over tests rewritten since; the tester's `dispute.txt` quotes every concern of the producer that names the tester's files or id (`concernsNaming`) | `allow.reviseTests` |
| `tests-repeat` | the same failures again: `reviseTests` | `allow.reviseTests` |
| `interface-gap` | a missing name: `rearchitect` | `allow.rearchitect` |
| `sections-if-oversize` | oversize, divides by sections: `sections` | `allow.sections` |
| `divide-if-oversize` | oversize, splittable, under `maxDepth`: `decompose` | `allow.decompose` |
| `retry` | local attempts left: `retry` | — |
| `near-pass-retry` | near pass within the repair allowance: `retry` | `allow.nearPassRepair` |
| `sections` | first rung where the kit divides by sections | `allow.sections` |
| `divide` | first rung where it does not | `allow.decompose` |
| `revise-tests` | tests not yet sent back and some test has failed: `reviseTests` | `allow.reviseTests` |
| `rearchitect` | `rearchitect` | `allow.rearchitect` |
| `escalate` | the frontier stub, once, when it has a reference | `allow.escalate` |
| `repair-near-pass` | listed by a process that wants it, before the rungs it replaces: at most 15 % failing and passes left: `retry` | — |
| `accept-near-pass` | listed by a process that wants it: nothing left to try and at most 15 % failing: the failing tests are set aside as declared gaps (`gaps.json`) and the pass is judged again; not when one cannot be skipped or is a statement's only cover | — |
| (end) | `fail`, with today's reason | — |

Each guard is a function `bool guard<Move>(const DecisionContext&, Decision&)` holding today's condition and reason text verbatim (corrected from the sketch `std::optional<Decision> guard(ctx)`: three of today's reasons are NOTES added to a decision whose rung did not fire, so a guard must be able to write to the decision it does not take: "the failed attempt already ran as forked sections ..." from `sections`, "no test of this item has failed yet ..." from `revise-tests`, and "local attempts exhausted (N)", which `chooseMove` writes before the first move of the spent half of the ladder, or before `fail` when none is left);
"tester" in a guard becomes "a `tests` node" in step 9 only. `DecisionContext` loses the six `allow*` flags and `maxDepth` in step 9
(`lacksOf(order)` writes `processLacks`; `maxDepth` comes from `delegate.maxDepth`) and `persona` becomes `work` there; until then the loop
engine fills them from the process so the decision JSON is byte for byte today's.

## 10. Scripted agents and the ladder

Every role has a scripted tool that makes no model call: `mock-planner` (fixtures' plans), `mock-agent` (fixtures' files, `--inject`, and the
loop script's `authors`), `mock-architect` (`decompose`, `rearchitect`, `answer`, and new `revise`, `arbitrate` from the loop script),
`mock-reviewer` (reviews from the loop script, default accept), `mock-arbitrator` (arbitrations from the loop script, default `fail`).
Model-backed tests use the fake engine of [fake_engine.hpp](../../tests/fake_engine.hpp) (no real call).

| Rung | Fixture | Process | What runs | Step |
|---|---|---|---|---|
| L0 | `registry/fixtures/hello-cpp` (new: today's `tests/data/ladder/l0-hello.plan.json` as plan-4, with reference files) | `standard@2`, `iterative@2` | plan (fake engine: 1 call), one `tests` node, one `code` node, gates, integration; with the fake engine for the workers too: 3 calls | 8 |
| L1 | `hello-cpp-fn` (new: `l1-hello.pending.plan.json` made a fixture with files; no longer pending) | both | function grain: more nodes, same calls per node | 8 |
| L2, L3 | not written | — | need the slot model (U6, [slot-model.md](../sessions/slot-model.md)) | — |
| L4 | `calculator-web` (exists) | `iterative@2` | four nodes; one scripted `revise` pass on `dev-engine` taking two `now` findings | 8 |
| L5 | `os-mini-web` (new, small): a `web/app@1` root, a shell node, a window-manager branch with two app children (one `web/library@1`), single-file delivery | `iterative@2` | depth 3, a `more` finding traced to the root's clause taken in pass 2, two `extra` findings registered, delivery checked | 8 |

## 11. Parity

1. **Pure engine (step 6).** `test_workflow`, `test_workflow_stages` and `test_workflow_mends` are built a second time as
   `<name>_loop` with the compile definition `SUB0SQUAD_TEST_LOOP_CORE=1`, which makes `startSim` submit with `loopCore = true` and the
   process converted by `fromProcess1` (after the scenario's own `set` calls). Both builds compare against the same files in
   `tests/data/actions/` byte for byte: actions, decision JSON, stage and item status strings. No normalisation.
2. **The ladder (step 1).** `test_policy` checks `chooseMove(ctx, movesOf(ctx's allows)) == RulePolicy::decide(ctx)` (action, tier,
   target engine, every reason) over a grid: every boolean of `DecisionContext` once flipped from three base contexts, local attempts 0
   to 3, total attempts 0, 9 and 10, failure class none, a harness one and a provider one with and without a sibling, the six allow flags
   each off.
3. **Daemon and end to end (step 7).** `test_e2e`, `test_scenarios`, `test_kit_cases`, `test_readme`, `test_executors`, `test_project`,
   `test_heal`, `test_nearpass` and `test_thrash` are registered a second time as `<name>_loop` built with `SUB0SQUAD_TEST_LOOP_CORE=1`; their helpers (`e2e.hpp`, `kit_run.hpp`, `readme_commands.hpp`) then add `--loop-core 1` to `do`, `project submit` and
   `scenario run`. Same assertions, same outcomes, same per-item verdict sequences.
4. **What changes at the flip (step 9),** reviewed as one golden diff: the decision JSON's `persona` key becomes `work` (`code`, `tests`,
   `compose`) and `hasTesterDep` becomes `hasTestDep`; a `rearchitect` or a card-changing `answer` now produces a `reviseContract` action
   after its job (the card override becomes a revision); a lost agent job re-runs instead of spending an attempt (no golden has one; the
   e2e suites are checked). Everything else is byte for byte.

## 12. Fixtures for the edge cases (the design's section 9)

Pure scenarios run in `test_loop_engine` (the Sim of [workflow_sim.hpp](../../tests/workflow_sim.hpp), goldens in
`tests/data/loop-actions/<name>.ndjson`); those that need processes, files or a restart run in `test_loop_cases` (real daemon, scripted
tools, `tests/data/loop/<name>/script.json`, a user process `tests/data/loop/processes/iterative-scripted.json`: `iterative@2` with
`standard`'s `mock-planner` step). Every one asserts zero model calls.

| # | Case | Where | Script and setting | Asserts |
|---|---|---|---|---|
| 12.1 | Conflicting reviews | engine | `panel: 2`; the two reviews disagree on `a2` | one `arbitrate` (`conflict`) job; its decision applied; an `intent: true` decision raises a non-blocking owner question with the default |
| 12.2 | Reviewer wrong | engine | pass 2 author concern `wrong` naming `f1`; arbitration `overturn` | `f1` dropped from `take`; the decision lists the overturn; the reviewer's overturn count is in the `accept` record |
| 12.3 | Endless refinement | engine | (a) value-1 findings every pass; (b) new findings past the pass budget; (c) same met count twice; (d) `f3` resolved then raised again; (e) artefact `ok`, `bug`, `ok` | (a) rule 5 `accept`; (b) rule 2 `accept` with `budget-spent` and registered findings; (c) rule 3 arbitrate; (d), (e) rule 4 arbitrate |
| 12.4 | Child disputes its parent's design | cases | child concern `contradictory` on its contract, `requests` on; revision script | request to the parent; `revise` job; `workflowContractRevised` rev 2; the child's next pass uses it. Declined variant: accepted with `contract-request-declined:r-N` |
| 12.5 | A changed contract invalidates siblings | engine | `b` depends on `a`; `a` revised after `b` accepted | `b` `stale`; `regate` after `a` is accepted again; passes: `b` accepted, no pass spent; failing variant: `b` reopens at the next pass |
| 12.6 | Parallel work colliding | engine | two children ask for incompatible changes to `a`'s contract; a plan with overlapping regions | one `revise` job for both requests (one decision); the overlapping plan is refused as today |
| 12.7 | Crash and resume mid-loop | cases | daemon stopped after the author job of pass 1, before the review; restarted | the same next action (the review job); no decision repeated; spend equal to the ledger's |
| 12.8 | Weak or small models | engine | `critique.scope: reviewed`, `budget.passes.leaf: 2` (the narrowing a weak engine gets) | the review carries `scope` answers for every statement; the node stops at pass 2 |
| 12.9 | No reviewer available | engine | one engine (author's): `fresh-context`; mock agents with `--loop-script` `independence: mechanical` | marks `fresh-context` (accepted, marked) and `unreviewed` (deficiency) on a non-trivial node; trivial node `mechanical`, no deficiency |
| 12.10 | Human inbox | engine | arbitration with `intent: true` | a non-blocking `question` to the owner with the default; the node proceeds |
| 12.11 | Infrastructure fault mid-pass | engine, cases | the review job and the author job end `lost` | re-run at the same pass, nothing spent; a second loss raises the `harness` blocker |
| 12.12 | Budget too small | engine | `estimateFactor: 6`, a 1,000-token envelope, a 400-token card | `askParent` before any author job; the request names the estimate and the envelope |
| 12.13 | Register flood | engine | 30 `extra` findings, 10 duplicate fingerprints | 20 registered entries, merged duplicates counted; none taken |
| 12.14 | Hello world cost | cases | L0 under `standard@2` and `iterative@2` | identical job role lists; fake engine 3 requests in both |

## 13. Hello world stays cheap

Under `iterative@2` the two hello-world nodes are trivial (`complexity` 1, no children), so: no `review` job (B9), no scope call (B12), the
`tests` node's gate is today's stub run, the `code` node's gate today's developer gate (no baseline run: it writes no tests), no decision
records but `accept`. Jobs: planner, two authors, two gates, integration, exactly as under `standard`; model calls: planner 1 + 2 authors.
`test_loop_cases` 12.14 holds it.

## 14. Files

**Add:** `include/sub0squad/{loop_process,moves,node,budget,review,termination,workflow_jobs,loop_engine}.hpp` and their sources;
`src/reviewer.cpp`, `include/sub0squad/reviewer.hpp`; `registry/processes/{standard,sections,reviewed,planned,clarified,designed,iterative}@2.json`;
`registry/fixtures/{hello-cpp,hello-cpp-fn,os-mini-web}/`; tests `test_loop_process`, `test_nodes`, `test_reviewer`, `test_loop_engine`,
`test_loop_cases`; `tests/data/loop/`, `tests/data/loop-actions/`.

**Rewrite (in the step named):** `predicate.*` (1), `policy.*` and `test_policy` (1, 9), `plan.*` (2, 9), `verdict.*`, `failure_class.*`,
`kit.cpp`, `kit_gate.cpp`, `kit_replay.cpp` (3, 9), the persona readers (4: `agent_card`, `architect`, `briefing`, `canvas_agent`,
`clarify`, `daemon_governance`, `daemon_workflow`, `division`, `fork`, `gate_records`, `kit_gate`, `kit_replay`, `llm_agent`,
`orchestration_layer`, `plan_checks`, `plan_lint`, `planner`, `stance`, `triage`, `workflow_status`, `agent_impl.hpp` and the headers
`briefing`, `orchestration_layer`, `overseer`, `stance`, `triage`, `workflow`), `sandbox.cpp`,
`architect.cpp`, `briefing.cpp` (5), `workflow.*`, `daemon_workflow.cpp`, `cli_project.cpp`, `cli.cpp` (6), `daemon_jobs.cpp`,
`daemon_impl.hpp`, `workflow_status.cpp`, `status.cpp`, `portal_work.cpp` (7), `process.*` deleted and `cmd_process.cpp` on process-2 (9),
`cmake/EmbedTree.cmake` and `CMakeLists.txt` (1: only `registry/processes/*@2.json` is embedded, so the `@1` files stay on disk for `test_process` until step 9 deletes them; `test_kit`'s embedded-bytes check lists the `@2` files), `cmake/TestTiers.cmake` (every step that adds a test).

**Keep unchanged, and why:** the journal and job store formats (one record added, B10; `submittedSeq` in memory only); the gate flow of
the kit core but for the baseline run; mends; the shim and supervisor; the run store; `Plan::amended`'s splice (only its depth cap goes);
the planner's checks; the canvas and fork executors.

**Delete (step 9):** `include/sub0squad/process.hpp` and `src/process.cpp`, `registry/processes/*@1.json`, `fromProcess1`; `StageKind`,
`LeafParams`, `AscentParams`, `advanceItems`, `itemsStageOf`; `RulePolicy`; the `allow*` flags and `maxDepth` of `DecisionContext`;
`Plan::amended`'s `maxDepth` default; `WorkItem::persona` and `plan-3`; `Role::tester`, `share-70`, `justified`, `one-fails` and
`JudgeRules::testerRule` (renamed `testRule`, value `intent`); `acceptance.testRule` and `--test-rule`; `card-override.json` and
`readCardOverride`; `WorkflowSpec::loopCore`, `--loop-core`, `SUB0SQUAD_TEST_LOOP_CORE` and every `<name>_loop` test.

## 15. Steps

Each step is one sitting for one implementing agent: build all targets and read the result, run the **full** tier (`ctest --test-dir
out/build/dev`, about 9 minutes; longer in steps 7 and 8 with the `_loop` variants), commit. Before each step: no real model run uses the
host. New behaviour is reachable only with `--loop-core` until step 9; `iterative` only with `--loop-core --process iterative`.

1. **`process-2`, loop facts and moves (pure).**
   Files: add `loop_process.{hpp,cpp}`, `moves.{hpp,cpp}` (L2); the seven `registry/processes/*@2.json`; embed `registry/processes` with
   the kits and fixtures (`EmbedTree.cmake`); `predicate.{hpp,cpp}` gain `NodeFacts` and the atoms of 5.2; `Layers.cmake`.
   Interfaces: 6.1, 6.5. Tests: `test_loop_process` (new, workflow area, smoke): every built-in parses and round-trips byte for byte;
   `fromProcess1` of each `@1` built-in equals its `@2` file; it converts every process the stage tests build (custom parameters, no
   integration, jobs only, integrate without plan) and refuses a plan stage after the items stage; refusals for every key rule of 5.1
   (unknown key, step order, unknown move, missing leading moves, a predicate reading a later step, a taken step name, out-of-range
   budgets); `set`, `removeStep`, `parameterPaths`. `test_predicate`: each new atom true and false, type errors, node facts refused where
   `nodeFacts` is false. `test_policy`: the grid of section 11.2. Done means: full tier green; nothing calls the new code but tests.
   *Built (2026-12-15), with the corrections noted in 5.1, 5.2, 6.1, 6.5, 8, 9 and 14. `test_loop_process` is a smoke test; the grid of 11.2 is about 69,000 decisions (about 0.1 s). Step 2 starts from `LoopProcess`, `Move` and `NodeFacts` as they are in the headers.*
2. **Nodes, contracts, budgets, termination, role records (pure).**
   Files: add `node`, `budget`, `review`, `termination` (L2); `plan.{hpp,cpp}`: `plan-4` (5.3) read and written, `plan-3` still read (persona
   must agree with `workOf`), `WorkItem` gains `rev`, `constraints`, `budget`, `narrow`; `Plan` gains `acceptance`, `constraints`.
   Interfaces: 6.2 to 6.4. Tests: `test_nodes` (new, workflow, full): tree helpers; `revisionAt`, `stalenessOf` (own, dependency, parent);
   `narrowingProblem` for each widening; `envelopeOf` division and reserve, `spendOf` over synthetic ledger and job records, `leftPercent`;
   `stopRule` for every row of 5.8 and its boundary; `guardDisposition` for every row of the scope guard; `scopeProblems`; `floorOf` for
   every point and mark of 5.6; parse, refuse and round-trip `review-1`, `scope-1`, `arbitration-1`, `loop-script-1`. `test_plan`: plan-4
   round trip, `persona` refused in plan-4, plan-3 still read. Done means: full tier green; no engine change.
   *Built (2026-12-15), with the corrections noted in 5.3, 5.8, 6.2 to 6.4. `test_nodes` is a full-tier test (pure, about 0.01 s). The loop script's
   `revisions` are typed (`FieldChange`, by `revisablePaths()`), so the mock architect of step 5 applies them with `revisedItem`; `Plan::schema`
   keeps plan-3 byte for byte; nothing but tests calls any of it. Step 3 starts from `StatementCheck`, `FloorInput::coveredByTests` and
   `passingTests` (what the verdict's `statements` will fill) and `statementIds`.*
3. **The test-intent rule in the judge and the gate.**
   Files: `verdict.{hpp,cpp}` (`TestIntent`, `intentsOf(sources, names)` generalising `passOnStubExplained`, row 9 for `intent`,
   `describeRules`, statements); `failure_class.*` (`intentMismatch`, task category); `kit.cpp` accepts `testerRule: "intent"`;
   `kit_gate.cpp`: the baseline workspace (5.7) and run when the rule is `intent` and the node wrote tests this pass, `covers` evidence,
   the observation-reuse key includes the baseline, `kit-gate --test-rule intent` overrides the kit; `kit_replay.cpp`: `--rules intent`.
   Run `kit replay --rules intent` over `tests/data/gate-replay/` and the scripted fixtures' tester suites; annotate fixture tests that
   rightly pass on the stub with `intent: guard: <reason>`; record the table in [experiments.md](../proving/experiments.md). Tests:
   `test_judge` (each intent against each baseline outcome; guard without reason; a `new` test failing by load error, timeout or infra is a
   mismatch; skipped tests neutral; statements); `test_kit_gate` (a `mixed` node runs both workspaces in one job; a `tests` node's run is
   today's stub run; reuse hit and miss with the baseline). Done means: kits still `share-70`; full tier green.
   *Built (2026-12-15), with the corrections noted in 5.7. `kTesterRules` holds `intent` as its fourth rule, so `kit.cpp`, `kit replay --rules` and the judge accept it
   from one list (the tests that loop over the list gained the `intent` expectation beside each of theirs). `tests/data/gate-replay/` holds recorded outputs with no
   `plan.json`, which `kit replay` cannot walk: `test_judge` judges them under `intent` (the same judge), and `test_kit_gate` replays the scripted fixtures' tester
   suites through `replayRuns`; [the record](../proving/experiments.md#7-the-test-intent-rule-by-replay-2026-12-15) holds the table. One fixture test, `calculator-web`'s
   "C clears the expression and the result", rightly passes on the stub and says so. The recorded real-model corpus of the kit core's replay is plan-2 and can no longer be
   read. Step 4 starts from `workOf(item)`; the gate already reads `ownTests` from the item's files under `tests/` and derives nothing from `persona` that step 4 will not
   keep (its role still comes from `item.persona` until then).*
4. **Work kinds instead of personas.**
   Files: every reader in section 14's step-4 list asks `workOf(item)` instead of `persona` (a test file is a file under `tests/`, 5.3); `WorkflowSpec::route` and
   ladder roles keyed by role (5.4) with the persona keys refused; `DecisionContext::persona` still filled with today's words from the
   work kind (goldens unchanged); every plan file the repository writes by hand becomes plan-4: `registry/fixtures/*/plan.json`,
   `tests/data/**` plans that are not recorded model replies, `docs/requests/plans/*.plan.json`. Recorded planner replies stay plan-3.
   Tests: the full tier unchanged; a grep guard in `test_topic`: `persona` appears in `src/` only in `plan.cpp` (plan-3 reading),
   `planner.cpp` (prompt text until step 9) and `policy.cpp` (the decision JSON key until step 9). Done means: full tier green, no golden moved.
   *Built (2026-12-15), with the corrections noted in 5.3 and 5.4. The guard lists five files, not three: `architect.cpp` (the decompose prompt teaches the model
   plan-3) and `triage.cpp` (the `needs-plan.md` hand-off and the `triage-1` key `personas` are pinned by a golden) are prompt text of the same kind as the planner's,
   and moving them into `planner.cpp` would only hide them; step 9 deletes all five uses. Readers that printed the word now print `workWord(work)` (same bytes, so no
   golden moved); the status JSON of `workflow_status` and the run document's item data carry the key `work` (`tests`, `code`, `mixed`, `compose`) instead of
   `persona`, and `scripts/campaign.py` and the portal state fixture read it so. `DecisionContext::persona` stays (filled by `setWork`, read through `developerItem`),
   so `moves.cpp` names no persona. `stanceText`, `systemBlock`, `canvasSystemBlock` and `forkSystemBlock` take a `Work`, not a word. Hand-written plans are plan-4:
   `registry/fixtures/*/plan.json`, `docs/requests/plans/*.plan.json`, `tests/data/ladder/l1-hello.pending.plan.json` and the inline plans of `test_executors` and
   `test_kit_gate`; recorded planner replies stay plan-3 (`tests/data/ladder/l0-hello.plan.json`, which `test_ladder` feeds the planner as its reply, `games-pushback`,
   `planner/local1`, `plans/planner-*`; the inline plans of `test_platforms` and `test_single_file` also stay plan-3 and are the plan-3 reading's coverage with
   `test_plan`). Step 5 starts from `engineRoleOf`: `reviewer`, `arbitrator` are route keys already valid (`engineFor` takes any key).*
5. **Roles as jobs: reviewer, arbitrator, contract revision, scripts.**
   Files: `sandbox.cpp` (`mock-reviewer`, `mock-arbitrator`; `mock-agent` reads the loop script's `authors` and `concerns`);
   `architect.cpp` (modes `revise`: writes `pass-N/contract.json`, a revised `WorkItem`, or `{"decision": "declined", "answer"}`;
   `arbitrate`: writes `arbitration.json`; both mock and model); new `reviewer.{hpp,cpp}` (L4) `llm-reviewer --workflow-dir D --item I
   --attempt N --engine E --independence K`: one completion call with the contract, statements, the pass's files (clipped as the card's
   include), the verdict's findings and `scope.json`; the reply is the six questions as one line each per finding; parsed into `review-1`;
   a malformed reply is asked once more, then the job fails (the engine's fallback then makes it `mechanical`); `briefing.cpp`: the next
   pass's feedback carries the previous pass's `now` findings after its gate text; the author's first attempt under a process with
   `scope` not `off` is asked for a `scope.json` block; verbs in `sub0squad.cpp`, documented in
   [cli-reference.md](../tooling/cli-reference.md) and the card (`test_cli_docs`). Tests: `test_reviewer` (new, agents, full): the mock
   tools against scripts and defaults; `llm-reviewer` with the fake engine: the request holds the contract and evidence and **not** the
   author's `conversation*.md` or reply text (asserted by content); a good and a malformed reply; `architect --mode revise|arbitrate` with
   mock and fake engine. Done means: tools run alone; no engine calls them; full tier green.
   *Built (2026-12-15), with these corrections to the text above and to 5.4 and 5.5. (1) `contract.json` holds `contract-1`: the decision (`revised` or `declined`), the
   `answer` to the node and, for a revision, its **changes by revisable path** (the form of the loop script's `revisions`), not a whole `WorkItem`: the daemon applies them with
   `revisedItem`, which raises `rev`, so a contract changes in one way only and a job cannot touch what a revision may not. The tool checks the result as the daemon will (the item
   replaced in the plan, `validate`, the kit snapshot). The job's result is `{"decision", "answer"}`, as `answer` has it, so the engine reads both with one reader. A revise job
   belongs to the pass of the node that asked (`pass-N/` of the child; `--request TEXT`, else that pass's `concerns.md`). (2) `arbitrate` is a mode of `mock-architect` and
   `llm-architect` (the mock delegates to `mock-arbitrator`, the one scripted arbitrator) with `--question Q`; `--item ""` is the root, whose passes live in `<sandbox>/root/pass-N/`
   (`passDirectory`); its result is `{"arbitration": {"decision", "intent"}}`. (3) A review's result is `{"review": {"verdict", "now", "findings", "independence"}}` (`now`: findings
   proposed `now`, before the guard); a second panel reviewer (`--panel 2`, the script's `panel2`) writes `review-2.json`. A script's review or revision that names a statement,
   a root clause or a field the node lacks is refused by the tool (exit 1). (4) `llm-reviewer` is shown the request, the root clauses, the constraints, the contract and statements,
   the pass's files (7,000 characters each, 28,000 in all), the gate's text and the verdict's passing tests, and the author's `scope.json` under `--scope`: never `conversation*`, the
   replies or `concerns.md` (asserted by content). Its reply is lines (`VERDICT:`, `STATEMENT | a1 | met | test:NAME`, `SCOPE | a1 | same`, `FINDING | question | trace | value | cost |
   proposed | anchor | text`), not "one line per question": the question is a field of each finding line. It is sent back once with the reason (a missing verdict or statement, a
   `revise` with nothing proposed `now`, an `accept` with one); the second failure exits 3, which the engine turns into a mechanical critique. (5) The next pass is told the
   findings the decision took (the nearest earlier `review-settled.json`) by `findingsGuidance` (`briefing.cpp`) read through `agent::reviewFindingsFor` (`agent_card.cpp`), appended
   after the gate text by `llm-agent`, the canvas guidance and the fork card. (6) `--scope echo|reviewed` on `llm-agent`
   (session executor only; the canvas and fork executors do not write a scope, so under `iterative` their nodes need the echo check to treat a missing scope as not asked) asks for a
   `=== SCOPE ===` block (`scopeSyntax`, `takeScope`) once per contract revision; `mock-agent --scope` writes an echo of each statement under the same rule (`latestScope`).
   (7) `mock-agent`: `bug` is never applied on the frontier-stub tier, and `same` needs an earlier pass. The loop script is read from `<sandbox>/loop-script.json` (`readLoopScript`).
   Step 6 starts from `passDirectory`, `outputTreeId` (the review's `artefact`), `publishResult` and `latestScope` in `sandbox.hpp`, and the summaries in `review.hpp`.
6. **The loop engine beside the old one.**
   Files: extract `workflow_jobs.{hpp,cpp}` from `workflow.cpp` (no behaviour change: the old engine calls it, passing the `author` and
   `wallSeconds` parameters of `fromProcess1(wf.spec.process)`); add `loop_engine.{hpp,cpp}`
   implementing sections 4 and 5 over the record (frame, shape, critique, decide with `chooseMove`, `stopRule`, `guardDisposition`,
   `floorOf`, delegate per parent, integrate rounds, `regate`, lost re-runs, `askParent`, `reviseContract`); `workflow.{hpp,cpp}`:
   `WorkflowSpec::loopCore`, `loopScript`, `rootBudget`; `WorkflowRecord::revisions`; `wfbody::contractRevised`;
   `WorkflowAction::Kind::reviseContract`; `advance` dispatch; `JobRecord::submittedSeq`; `daemon_workflow.cpp` executes `reviseContract`;
   `cli.cpp` and `cli_project.cpp`: `--loop-core 1`, `--loop-script FILE`, `--budget-tokens`, `--budget-cost`, `--budget-wall` on `do` and
   `project submit`. Tests: `<name>_loop` variants of the three workflow programs (11.1); `test_loop_engine` (new, workflow, full) with
   scenarios 12.3 (a and b), 12.5, 12.9 and 12.11 and their goldens; measure F1 and write it in the commit message. Done means: every
   golden equal under the loop core; full tier green.
   *Built (2026-12-15), with these corrections to the design above.* (1) **One set of per-node steps, two ways to find the nodes.** The old engine's
   `advanceItems` was split in `workflow_jobs.cpp` into `advanceLimitations`, `advanceBranch`, `advanceLeaf` and `closeFailed`, which both engines
   call; they read a `NodeRules` (author, wall times, allowed moves, depth and pass limits) that `rulesOf(LeafParams, AscentParams)` fills for the old
   engine and `rulesOf(LoopProcess)` for the loop engine, instead of the old engine being handed `fromProcess1(wf.spec.process)`. Parity is therefore
   structural: the `_loop` variants pass byte for byte because the same code builds the jobs. `loop_engine.cpp` holds only what is new: the step walk, the
   delegate block over the plan in plan order, and the critique and decide stages. (2) **The review and the evidence are read from the pass directory**
   (`review.json`, `scope.json`, `verdict.json`), as the gate files already are; the job's result summary is the fallback for a review
   whose file is gone. `loop_engine.cpp` is layer 2 and cannot include `sandbox.hpp`, so it builds `nodes/<node>/pass-N/` itself. (3) **Acceptance is
   strict only where the process asks for more than a gate** (a reviewer, statements, a reviewer other than the author, or a termination rule), or once a
   contract was revised: a node is then accepted by its latest pass and, where asked, by an `accept` decision at that pass. The six converted processes
   ask for none of it, so they keep today's meaning and write no record the old engine does not. (4) **`decisionFor` stays as it is** (first match); the
   loop engine looks decisions up by action. (5) `reviewJob` takes the author's engine and `independenceFor` picks the first way of the process's
   fallback list that exists; `retryLost` is the one lost-job rule (a first loss runs again, a second raises the `harness` blocker) for gates, authors,
   reviews, arbitrations and re-gates. (6) The `loopScript` is kept as raw `loop-script-1` JSON, validated at submit, and the daemon writes it to
   `<sandbox>/loop-script.json`. (7) `--process NAME` under `--loop-core 1` names a loop process (`iterative`); the three budget flags and
   `--loop-script` are refused without `--loop-core 1`.
   *Second part (2026-12-15), the rest of step 6.* (8) **Contract requests** (`askParentFlow`): a request is a non-blocking `proposal` from the node whose title starts "contract
   request", at its pass (pass 0: the budget estimate, before any author job). One step records an `askParent` decision (with the revision the node was at) and raises the
   request; the next starts the parent's `revise` job (`--request` carries the text); when it ends the engine emits `reviseContract` (only when `contract.json` says `revised`)
   and `answerRequest`. Answered, the request is `revised` (the node's `rev` is above what the decision recorded; the pass records `revise` and the next pass works to the new
   contract, the answer reaching it as guidance) or `declined` (what was asked is registered and the node is accepted with `contract-request-declined:r-N`). A refused revision
   leaves `rev` where it was, so it reads as a decline. Asked: by a `scope.json` whose `questions` are open, by the guard's `askParent` disposition, and by 12.12 (`budget.estimateFactor`
   times `card.estimatedTokens()` over the node's token envelope; once per node). Not asked: by a concern of a failed attempt (today's `proposal` of the old engine is unchanged).
   (9) **Panels**: under `critique.panel: 2` the engine starts both review jobs together (the second with `--panel 2`, which writes `review-2.json`); two reviews that disagree (the
   verdicts differ, or one finds a statement met that the other does not) are one `arbitrate` decision (`conflict`) and job; `uphold` (or no decision) keeps the first review,
   `overturn` the second, and an `intent: true` decision asks the owner once. The arbitration is no pass of the node's own: the termination history skips it. (10) **`handUp`**: a
   branch records `handUp` once its round has passed and every node below it is accepted, the root just before the workflow's `finish` (success or failure); a branch's round is
   not reviewed (its children were, and its gate judged the integration), which corrects 4.3's "critiqued and decided like a leaf's": the record is the decision. `held` is not
   written (a held node writes no decision at all). (11) **`reviseContract` raises the plan to plan-4** (daemon and `Sim`): a plan-3 has no revision number, so a revision of
   a plan-3 had been refused by `validate`. (12) A pass reads the jobs by item (`Mine::of`), and the scope check reads the pass's own `scope.json`; with these F1 is under the target.
   *Still to do, steps 7 and 8:* the per-workflow ledger (`WorkflowSettings::ledger` is empty, so token and cost spend read 0, and the guard's `askParent` by budget left cannot
   fire yet), `nodeStatuses` in the status outputs, resume, `test_loop_cases`, the `_loop` end-to-end registrations, and the other fixtures of section 12 (12.2, 12.6, 12.8, 12.13).
   *F1, measured on this host (one pass of `advance` over 200 nodes and 2,000 jobs):* see the commit message of this step.
7. **Daemon, status, budgets from the ledger, resume, end-to-end parity.**
   Files: `daemon_impl.hpp`, `daemon_jobs.cpp` (the per-workflow ledger cache of 5.9 with the start-up gap fill); `daemon_workflow.cpp`
   passes it in `WorkflowSettings`; `workflow_status.cpp`, `status.cpp`, `cli_project.cpp` (`project status` lists nodes with pass,
   stage, revision, stale and deficiencies under the loop core), `portal_work.cpp` (the same fields in the work overview's JSON); the
   e2e helpers' switch (11.3). Tests: the nine `<name>_loop` registrations; `test_loop_cases` (new, e2e, full) with 12.7 and 12.11 through
   the daemon. Done means: every `_loop` suite green with the same assertions; full tier green.
   *Built (2026-12-15), with these corrections to the text above.* (1) **The ledger cache** (`ledgerCache` in `daemon_jobs.cpp`) is kept only for workflows run by the loop core, so
   today's engine writes and reads the stores exactly as before. It is loaded from `<sandbox>/store` the first time a record is wanted (a restart reloads it), then every finished job
   that started and has no record gets one (the gap fill: a job that never started spent nothing); `ledgerFor` writes a record once per job and run, and `advanceWorkflows` hands the
   workflow's records to `advance` as `WorkflowSettings::ledger` and drops the cache of a workflow that no longer runs. (2) **`status.cpp` is unchanged**: it is the job-level status and has
   no node to show; the nodes are in the workflow status (`workflow_status.cpp`: a `nodes` array for a loop-core workflow only, so no other workflow's JSON moves), which the CLI
   (`project status`: the list with `--detail`, one summary line in the compact view when a node is stale, held or has deficiencies) and the portal's work overview rows read.
   `nodeStatuses` now returns the root first (id empty, work `compose`) and gives each node its stage by what its jobs say (`frame` before its first pass, `critique` while a review runs, `decide`
   once its gate passed, a branch's `delegate` until its children are accepted, then `integrate`), `held` for a node a blocking request holds, and the spend of its subtree
   (`tokens`, `costUnits`, `wallSeconds`) read as the decide stage reads it. (3) **`--process NAME` under `--loop-core 1`** names a loop process, else one of today's (a user's
   process-1 file, which `process add` still writes), converted at submit; the converted process is version + 1 (`standard@2`), which `test_readme_loop` expects. (4) **The `_loop` variants** are
   registered by one CMake function from the original's target (sources, libraries, definitions, timeout, extra arguments) with `SUB0SQUAD_TEST_LOOP_CORE=1` as a compile definition (not an
   environment variable: the helpers read it at compile time); `tests/loop_core.hpp` holds the switch and `withLoopCore`, which `Squad::cli` and the README commands use to add `--loop-core 1`
   to `do` and `project submit`. `test_scenarios` submits no workflow (its self-test judges files), so its variant is the same program; it is registered because the design lists it. (5) **A gap in step 6, closed:**
   `agentJob` never passed `--scope` to an author, so no author wrote `scope.json` and the scope check (B12) could not run in a daemon; it does now, for the mock and session authors under a
   process whose `critique.scope` is not `off` (the `loop-actions` goldens gained exactly that argument and nothing else). (6) **The cases:** `test_loop_cases` holds a clean `iterative` run (node tree,
   one revision, no model, node lines in the status), 12.7 (the daemon killed between a node's author job and its review, then started: the same jobs and decisions as the clean run, none twice, spend
   equal to the ledger's), B1 (a 1,000-token root budget, the daemon killed after the author job and the ledger segment deleted: the restart rebuilds the ledger from the finished jobs and the node is accepted at pass 1 with
   `budget-spent`), and 12.11 (a lost author job runs again at the same pass and spends nothing; lost twice raises the blocking `harness` request and the workflow waits). The scripted process is
   `iterative` with `standard`'s planner step, made in the test, not a file (`tests/data/loop/processes/iterative-scripted.json` would be a second copy to keep equal). `test_loop_engine` gained 12.8
   (`critique.scope: reviewed` and two passes: the author is told to state its scope, the node stops at pass 2) and 12.13 (a review file holds at most 20 findings, so the flood is 20 with 8 duplicates: 12 entries, 8 merges counted, none taken); `test_portal` pins the node fields in the work overview.
   *Still to do, step 8:* 12.2 (reviewer wrong: the engine does not yet read an author's `wrong` concern against a finding or start a `dispute` arbitration) and 12.6 (two children's incompatible requests merged into one revision), which need engine work, not a fixture; the rest of section 12 and the rungs of section 10.
8. **`iterative`, every edge case, the ladder.**
   Files: `tests/data/loop/` scripts and `processes/iterative-scripted.json`; `tests/data/loop-actions/` goldens; fixtures `hello-cpp`,
   `hello-cpp-fn`, `os-mini-web` (each `parseFixture`-valid, with a defect per item for `bug`); the remaining scenarios of section 12 in
   `test_loop_engine` and `test_loop_cases`; the rungs of section 10; `test_ladder` runs L0 and L1 under both engines; the `iterative`
   process documented in [cli-reference.md](../tooling/cli-reference.md). Done means: every row of sections 10 and 12 asserted with zero
   model calls; 12.14 holds; full tier green.
   *Built (2026-12-15), with these corrections.* (1) **12.2, the dispute**: a `wrong` concern in the author's result against a finding the previous pass took is arbitrated BEFORE
   the review (`arbitrate` with question `dispute`, `disputed:[{id,fp}]`); `arbitration.json`'s `findings` map gives a verdict per finding, else the job's decision; only `overturn` counts
   and a failed, lost or unscripted arbitration upholds. Overturned fingerprints stay dropped in every later pass; `accept` and `revise` carry `overturned` and `reviewerOverturned`
   only once something was overturned (no earlier golden moved). A script holds one arbitration per node and pass (the file name does not carry the question). (2) **12.6, merged
   requests**: one revise job for the parent, `--merged r-N,...`, one answer for all; the revision applies to the first asker's contract and the others end
   `contract-request-declined:r-N`. (3) **`acceptance.testRule` was never passed to the gate** (steps 6 and 7): `gateJob` now adds `--test-rule`, so statement evidence exists in a
   daemon; the 15 loop-actions goldens differ from before only by that argument. (4) **An answer to a request no longer voids an accepted node under the loop core**
   (`answerRequest`: the engine decides; a declined contract request had redone the node and lost `contract-request-declined`). (5) **`iterative-scripted` stays built in test code**
   (`installProcess` in `tests/daemon_cases.hpp`: `iterative` with the standard planner), so it can never drift from `iterative@2`; the scripts are data in `tests/data/loop/<case>/script.json`.
   (6) **Tests nodes state no acceptance in the three fixtures**: a tester's tests fail on the stub, so no passing test can evidence a statement (`addEvidence`) and the node would carry
   `unevidenced`; the plan checks ask for acceptance on every item, so a model-written plan has it (12.14 adds it to the reply). Decided in step 9: a tests node's statements are
   not evidenced by its own run; it is accepted by the intent verdict, and evidence comes from a passing test in a node that integrates with the code (section 5.7). (7) **12.14** is in `test_ladder` (the fake engine: three requests, the same jobs by role under today's engine and `iterative`);
   L0 and L1 run under both engines there, L4 and L5 and the contract cases in `test_loop_cases`; `test_ladder_*` L2 and L3 are not written (slot model). `l1-hello.pending.plan.json` is
   gone: `hello-cpp-fn` is the L1 plan. Shared daemon helpers moved to `tests/loop_run.hpp` (renamed `tests/daemon_cases.hpp` in step 9).
9. **Flip and delete.**
   The loop core is the only engine: delete everything in section 14's delete list; `advance` is `advanceLoop` and takes no policy;
   `findProcess` and `processNames` read `process-2` only (a `process-1` user file is refused: "process-1 is retired: write process-2");
   `cmd_process.cpp` (`process list|show|set|tools`) on process-2; every built-in `@2` file sets `resume.lostJob: rerun`; the kits'
   `judge.testerRule` becomes `testRule: "intent"` (a kit naming `testerRule` is refused with the replacement); `Role` becomes
   `{code, tests, compose}` in the judge and the verdict file; the planner writes plan-4 (prompt text without personas, golden prompts in
   `tests/data/planner/golden/` and recorded replies rewritten; plan-3 refused); `rearchitect` and a card-changing `answer` produce a
   contract revision (`reviseContract`), `card-override.json` gone; `items.*` facts renamed `nodes.*` in the files; goldens regenerated
   once with exactly the diff of 11.4; `test_policy` cases rewritten against `chooseMove(ctx, allMoves())`. Grep guards in `test_topic`:
   no `persona`, `StageKind`, `RulePolicy`, `AscentParams`, `card-override`, `share-70`, `process-1` in `src/` and `include/`. Update
   [components.md](components.md), [process-design.md](process-design.md), [kit-core.md](kit-core.md) (section 7.3 points here),
   [iterative-workflow.md](iterative-workflow.md) (built), [../tooling/cli-card.md](../tooling/cli-card.md),
   [../tooling/cli-reference.md](../tooling/cli-reference.md), [../core/status.md](../core/status.md), decision 16 in
   [decisions.md](../core/decisions.md). Done means: full tier green on Linux; Windows follows in its own session; no tag without the
   owner asking.
   *Built (2026-12-15), with these corrections.* The loop core is the only engine. Deleted: `process.hpp`/`process.cpp`, the six `@1` files, `test_process`, `tests/loop_core.hpp`,
   `--loop-core`, `SUB0SQUAD_TEST_LOOP_CORE`, the `_loop` test variants, `RulePolicy`, `IDecisionPolicy`, `MovePolicy`, `MoveAllows`, `AscentParams`, `StageKind`, `workWord`, the
   personas, `Plan::schema`, `acceptance.testRule`, `--test-rule`, the tester rules `share-70`, `justified` and `one-fails`, `card-override.json` and `readCardOverride`. `Plan::amended`'s depth
   cap moved to the daemon's amendPlan (`delegate.maxDepth`). `tests/loop_run.hpp` is `tests/daemon_cases.hpp`. `reviseContract` follows a `rearchitect` or `answer` job that wrote
   `pass-N/contract.json` (a `ContractChange`). `triage-1`'s `personas` key is `work` (`tests`, `code`). The goldens moved only by the renames of 11.4 (`persona` to `work`,
   `hasTesterDep` to `hasTestDep`, no `--test-rule` argument) plus the new `interface-gap-revises-contract` scenario, whose log shows `reviseContract` after the rearchitect job; no
   old-engine golden moved otherwise. The prompt census moved by plan-4 wording, the kit manifests (`testRule`, so every kit's content hash) and the reviewer's `Passing tests` block.
   Three lines of `triage/needs-plan.md` changed (the personas line and two statements about failing on the stub that no longer hold).

## 16. Risks

- **The intent rule is stricter than `share-70`.** Every `new` test must fail on the baseline; model-written suites that pass partly on
  the stub will be refused until the model writes `intent: guard` lines. Step 3's replay sizes it on the scripted fixtures and the one recorded slice that can still be read ([record](../proving/experiments.md#7-the-test-intent-rule-by-replay-2026-12-15)); real-model behaviour is
  unmeasured until increment C. The prompt text comes from `describeRules`, so it cannot disagree with the judge.
- **Byte-for-byte parity of decision JSON** constrains step 6: the loop engine must fill `DecisionContext` exactly as today (persona
  words, allow flags, `maxDepth`). The grid of 11.2 and the goldens catch drift; do not "improve" a reason text before step 9.
- **Full-tier time** grows by the `_loop` variants in steps 6 to 8 (estimate 3 to 4 minutes); it returns in step 9.
- **Budgets lag:** spend is known only when a job has finished and its ledger item is written; a pass can overshoot an envelope. Stated in
  records; increment C sets envelopes with that margin.
- **Contract revisions while children run:** a revision never cancels a running job; its output is checked against the new contract
  through staleness or reopening. A cascade (a revision making many siblings stale) is bounded by their regates, which spend no pass.
- **Planner prompt change at the flip** (plan-4, no personas) touches real-model behaviour with no measurement in this increment; keep the
  wording change minimal (persona words replaced by "a node that writes only tests").
- **Hidden uses of `persona`** in prompts and portal text: step 4's grep guard lists the allowed files; the topic test catches new ones.
- **`card-override.json` readers** (`llm_agent`, `fork`, answers) must all move to the plan's contract at once in step 9.
- **Host safety:** the e2e and fixture runs start Chrome and compilers; one build at a time at `-j2`; never during a real run; the shared
  engine on port 8092 is not used by anything here (scripted and fake engines only).

## 17. Windows

Not verified here (this host is Linux only). Items for [the Windows session](../sessions/windows-verification.md): the embedded
`registry/processes/*@2.json` and loop scripts carry no CRLF; the baseline workspace of a `mixed` node is built and removed under a held file;
`test_loop_cases` `crash-resume` stops and restarts the daemon (job objects, `JobState::lost`); `mock-reviewer` and `mock-arbitrator` as
child processes with paths holding spaces; the `_loop` e2e variants on MinGW; the `os-mini-web` single-file delivery.

## 18. Deviations from the workflow design, for the owner

1. Trivial leaves are reviewed mechanically without a deficiency (2.3.1); `unreviewed` is a deficiency only for non-trivial nodes under a
   process that asks for review.
2. Today's six processes keep their behaviour; the new floor and review run only under `iterative`, which stays opt-in until increment C
   (the design's decision 1 applies to `iterative`, and to the others only when the owner says so).
3. No root re-plan in increment A (2.3.2); the arbitrator is new code, not kept code (section 3).
4. L2 and L3 are not run (slot model); L1 and L5 need new fixtures (section 10).
5. Six processes, not five, are mapped (`sections` included).
