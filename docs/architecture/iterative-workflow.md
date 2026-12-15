# One iterative workflow at every level: design review and expansion

Status: design, **provisional** throughout (2026-12-14, Opus-class review asked for by the owner). Increment A (the loop core) is built (2026-12-15, [loop-core.md](loop-core.md)); increments B and C are not. The owner's
direction is in the brief [../sessions/iterative-workflow.md](../sessions/iterative-workflow.md); this document keeps it, says openly
where it challenges it (section 2), and expands it into a design to plan from. **(owner)** marks the owner's words; everything else is a
proposal under "Automate with best judgement" ([standing rules](../core/status.md#5-standing-rules)).

Related: [project.md](../core/project.md) (goal and method), [unified-workflow.md](../sessions/unified-workflow.md) (U4 "one cycle"),
[design-first.md](../sessions/design-first.md) (D3 to D6), the [tester rule record](../proving/experiments.md#6-tester-rule-and-gate-speed-by-replay-2026-12-15),
[kits-and-parts.md](kits-and-parts.md) and [kit-core.md](kit-core.md) (the judge this builds on), [process-design.md](process-design.md).

## Contents

1. What the owner asked for, and what today's code does
2. Challenges to the direction
3. The loop
4. Nesting and delegation
5. Gates and acceptance when tests arrive during the work
6. Critique that asks for more, without scope creep
7. Budgets and termination
8. The idea register
9. Edge cases
10. Visibility
11. Other disciplines as lenses
12. Mapping onto today's process data: keep, rebuild, delete
13. Measurement
14. Increments
15. Decisions for the owner

## 1. What the owner asked for, and what today's code does

### The direction (owner, 2026-12-14, summarised from the brief)

- One data-driven workflow for the project and every delegated piece, at any depth, on any kind of work, designed clean-room as a
  foundation, not grown from today's tester-first stages.
- Project level: plan and design, critique and review, delegate. Each delegated piece: plan and confirm the scope is understood, spike and
  design in code, critique and review, delegate further.
- Tests are a consequence of the work, not a separate duty: a plan or a review may add, change or remove tests, and the gate follows from
  that. Writing tests is itself a plan, develop, review loop. Usual shapes: implement then test what is needed, or test first when
  something depends on the result (a refactor, a fix). Reason: tests written first caused "testing paralysis" in the browser-OS runs.
- Critique asks for more, not only for faults: is something missing, is there a gap in the detail, could there be more to it.
- The agent decides how many passes are enough, within a budget. Ideas not taken go into a register on a canvas layer.

### Before the flip, verified in the code (all of it now deleted: [loop-core.md](loop-core.md) step 9)

| Fact | Where |
|---|---|
| A process is an ordered list of stages of two kinds, `job` (one tool) and `items` (the plan's items). At most one `items` stage. | the old `process.hpp` |
| Stage entry and exit are predicates over journal facts; a stage may read only earlier stages, **so a process cannot describe a cycle**. Iteration exists only inside one item (the escalation ladder) and as job retries. | `Process::validate`, the old `process.hpp` header comment |
| State is derived from the journal on every pass and never stored, so a voided item reopens its stage with no repair. | `derive()` in [workflow.cpp](../../src/workflow.cpp) |
| Work is split by persona: tester items write tests, developer items are graded by them, an integrator composes. | `registry/processes/*.json`, `WorkItem::persona` |
| A tester's suite is refused unless 70 % of its tests fail on the stub (`share-70`), or `justified` when switched on. | [verdict.cpp](../../src/verdict.cpp), [kit_gate.cpp](../../src/kit_gate.cpp) |
| A failed item climbs a fixed ladder: think, sections, decompose, revise tests, rearchitect, escalate; at most 10 attempts in all; a coordinator sends integration failures down at most 3 times. | [policy.cpp](../../src/policy.cpp), `AscentParams` |
| Once accepted, a plan is never revised: "integration cannot return to planning in this process". A failed item stops its branch; dependants never start. | `advanceItems` in [workflow.cpp](../../src/workflow.cpp) |
| Nesting is `Plan::amended` (a fragment replaces an item, depth 2); a node cannot run its own process. | [plan.hpp](../../include/sub0squad/plan.hpp) |
| The only "review" stage (`reviewed@1`) runs a mechanical quality scan whose findings are a log; nothing acts on them. | the old `reviewed@1.json` |
| Workers may raise concerns: `wrong`, `contradictory`, `underspecified`, `missing`, `too-big`, `better-idea`. A `better-idea` "asks for nothing" and is dropped. | [stance.cpp](../../src/stance.cpp), `requestIn` in workflow.cpp |
| Every model call is in the ledger with tokens in and out, cost units and duration. Every policy decision records its reasons. | [ledger.cpp](../../src/ledger.cpp), `toJson(DecisionContext, Decision)` |

### What run 8 shows (`out/runs/browser-os-qwen-8`, kept outside git)

The planner's card for the city game said *"page.colours === 0 (non-blank 3D scene)"*: an inverted check. The tester's suite carried it and
was accepted under the fail-on-stub rule. By its second attempt the developer failed only that test (the code
gave 139 colours, the test expected 0); a dispute sent the tests back, the revised suite kept the inverted wording, and after six
attempts the item failed. Three items never started because their
testers failed. Lessons:

- Test-first did not protect the work: the error was in the shared specification, and every downstream party trusted it.
- The fail-on-stub rule checked that tests *can fail*, not that they *mean the contract*.
- Nobody reviewed the tests as work. "Independent" tester and developer were both downstream of one unchecked card.
- The card for "a GTA clone" was mechanics only (boxes, WASD, a wanted level). Nothing asked whether the city was alive.

## 2. Challenges to the direction

Raised openly; none changes the direction without the owner's say.

1. **"Tests are a consequence" must not become "the author certifies its own work".** Run 8's fault was a wrong shared spec, not test
   ordering. Moving tests after the code fixes paralysis but opens a new hole: the author writes code and the tests that bless it, and the
   two share the same misunderstanding. The design keeps the owner's direction and adds an **acceptance floor** (section 5): the parent's
   acceptance statements, evidence the harness produces itself, and a reviewer who is not the author. That floor is not tests-first; it is
   a short list of observable claims at contract level.
2. **"The agent decides how many passes are enough" needs a harness that can say no.** Small models are poor judges of their own
   completeness, in both directions (stopping at the first green, or polishing forever). Proposal: the agent proposes stop or continue
   with a reason; the harness enforces the budget and detects non-convergence (section 7). The owner's wording holds inside that frame.
3. **The owner's shape has no way back up.** Plan, critique, delegate describes the way down. A loop also needs **integrate and hand up**:
   compose the children, check the node's own contract, report. Without it, today's defect stays ("the plan is not revised once it is
   accepted"). Added as one stage (section 3).
4. **"The same loop at every level" must stay cheap for small work** ([project.md](../core/project.md) goal 4). Hello world must run one
   pass, no delegation and a mechanical critique. The loop must have a degenerate form that costs almost nothing.
5. **Critique that asks for more pulls against the request.** The browser-OS request binds (one script, opens in Chrome, at least five
   apps). Ambition must be traced to the request or parked in the register; it may never break a constraint (section 6).
6. **Process data today forbids cycles by design**, and that invariant protects derivation from the journal. The loop should not be won by
   allowing arbitrary cycles in predicates. Proposal: a bounded loop construct where each pass is acyclic and passes are counted
   (section 12).

## 3. The loop

Every unit of work is a **node**: a contract (what it must provide, to whom, its acceptance statements) and an owner. The root node is
the owner's request. One loop runs at every node.

### Stages

| # | Stage (owner's words first) | Entry | Does | Exit | Outputs |
|---|---|---|---|---|---|
| 1 | **Plan, confirm scope** | Node created with a contract; or a later pass begins | Restates the contract in its own words; lists assumptions, what it will not do, open questions; on later passes, plans what this pass changes | Restatement checked against the contract (section 4); blocking questions answered or given a recorded default | `scope` record; pass plan |
| 2 | **Spike, design in code** | Scope confirmed | Writes the artefact: design text, code, tests, or a spike to learn something; chooses which parts to delegate | Artefact present at a new revision | Canvas revision; evidence the author ran (advisory only) |
| 3 | **Critique and review** | New revision | A reviewer who is not the author applies the rubric (section 6) and the lenses that apply (section 11); the harness runs the kit's checks itself | Critique recorded | Findings, each with trace, value, cost, proposed disposition; harness evidence |
| 4 | **Decide** | Critique recorded | Author (or the node's owner) chooses for each finding: now, register, decline (with reason); then one move: revise, delegate, accept, hold | Decision recorded with reasons | Decision record; register entries |
| 5 | **Delegate** | Decision "delegate" | Creates child nodes, each with a contract and budget; runs them (same loop) in parallel where the claims allow | Every child handed up | Child reports |
| 6 | **Integrate and hand up** *(added, see 2.3)* | Children handed up, or no children | Composes children; checks the node's acceptance floor (section 5); writes the hand-up report | Floor met, or budget spent, or held | Hand-up report to the parent |

A **pass** is one run through stages 1 to 4 (and 5 to 6 when chosen). "Revise" starts another pass at stage 1 with the findings as
input. "Accept" goes to stage 6. Stage 1 on a later pass is short: it plans only the change.

### Degenerate forms

- **Trivial leaf** (hello world): one pass; scope confirmation is a mechanical echo check; critique is the kit's checks plus the request
  constraints lens; no delegation. Cost: the work plus one gate, as today.
- **Pure delegation node** (the project root of a large request): stage 2 writes the design and contracts, not code; most of its work is
  in stages 5 and 6.
- **Test-first node** (a refactor, a fix): the plan of stage 1 says which tests come first, and stage 2 writes those first. The order is a
  choice inside the loop, not a separate persona. Tests are artefacts like any other and are critiqued like any other.

## 4. Nesting and delegation

### The child's contract

A parent writes, per child: purpose; what it provides (interface or observable behaviour); what it may rely on (siblings' contracts,
kit); **acceptance statements** (short, observable, each one a claim a check or a reviewer can decide); constraints inherited from the
request; budget; kit; process (inherited or narrowed). Today's work card (context, contract, acceptance, examples) is close; it gains
budget, constraints and a revision number.

### Inherit or narrow, never widen

A child inherits its parent's process. It may **narrow** it (fewer lenses, a lighter kit, fewer passes, no further delegation). It may
not widen it (more budget, a looser constraint, a heavier lens set) without a request to the parent. This is how a library node inside a
web app gets the lighter workflow [tool-box.md](tool-box.md#kits-nest) asks for.

### Scope confirmation

Cheap and checkable, not a meeting:

1. The child writes `scope`: the contract in its own words, one line per acceptance statement, assumptions, exclusions, questions.
2. A mechanical check: every acceptance statement is covered; nothing in exclusions is in the contract.
3. A reviewer (the parent, or a fresh-context reviewer for small models) answers one question per statement: "same meaning?".
4. Mismatch: the child's question goes to the parent as a request; the parent answers, changes the contract, or gives a provisional
   default with a reason. Only questions of intent or permission reach the owner.

For a trivial leaf, steps 3 and 4 are skipped when step 2 passes.

### How findings flow up

The hand-up report is a typed record on the canvas, folded for the parent:

| Field | Holds |
|---|---|
| outcome | accepted, accepted with deficiencies, held, failed |
| evidence | each acceptance statement: met or not, by which evidence, produced by whom |
| contract requests | changes the child needs in its own or a sibling's contract |
| findings for the parent | anything outside the child's scope that the parent should know |
| register | entries the child added |
| spend | passes, tokens, cost units, wall time, against budget |

The parent's next critique reads the reports. A contract request re-enters the parent's loop at stage 1. Nothing is lost when it is not
acted on: an unanswered request stays visible, as today.

## 5. Gates and acceptance when tests arrive during the work

### What must be true before a node is accepted

The **acceptance floor**, the same at every level:

1. **Every acceptance statement of the contract has evidence**, or a recorded deficiency that the parent accepted.
2. **The harness produced or reproduced the evidence.** Tests, builds, kit checks and captures are run by the gate job, never taken from
   the author's report (today's gate already runs as its own job; keep that).
3. **Every new test can fail, and fails for the right reason** (replaces fail-on-stub, below).
4. **A reviewer who is not the author accepted the work and its tests** as meeting the contract and the request constraints.
5. **No open blocking request** in the node's scope; open non-blocking ones make it "not a clean pass", as today.
6. **Children are integrated**: the parent's own checks pass with the children's work in place, in the parent's target (a child's own kit
   passing is not enough, as [tool-box.md](tool-box.md#kits-nest) says).

### The test rule that replaces fail-on-stub

A test declares its **intent**; the harness checks it against a **baseline** (the stub for new code, the last accepted revision for a
change):

| Intent | Must on baseline | Must after |
|---|---|---|
| `new` behaviour | fail | pass |
| `preserve` (refactor, characterisation) | pass | pass |
| `fix` (regression) | fail | pass |
| `guard` (a constant, a shape, a stub-safe check) | either, with a one-line reason | pass |

This generalises `justified` (already in [verdict.cpp](../../src/verdict.cpp)) and fits tests arriving at any time: the baseline is
always known from the canvas revision. It is a floor, not a judgement of meaning; meaning is the reviewer's job (point 4). The kit core's
replay (kit-core.md 7.4) still picks the default for today's tester role until this replaces it.

### Who reviews whom: independence

| Work | Reviewed by | Independence, strongest first |
|---|---|---|
| A leaf's code and tests | A reviewer role on the node, not the author | Different engine; same engine in a fresh context that sees the contract, the artefact and the evidence, never the author's transcript or reasoning |
| A node's contracts for its children | The parent's reviewer, before delegation | As above |
| A child's hand-up | The parent's integrate stage (mechanical) and the parent's critique | Parent is never the child's author |
| The root | The owner, optionally (inbox, non-blocking by default) | Human |
| A reviewer's findings | Disputable by the author to the arbitrator | Arbitrator sees both and the contract |

**What stops self-certified or unverified work being accepted:** the journal records the author and producer of every artefact, finding
and piece of evidence. The acceptance predicate requires a review whose reviewer differs from the author and evidence whose producer is
the harness. If either is missing the node can only be accepted **with a deficiency** ("self-reviewed", "unverified"), which is never
shown as a clean pass. This is the same honesty rule as today's waived faults.

### The tester and developer split

Replaced by roles per node: **author** and **reviewer** (and the existing **arbitrator**). Tests are written by whoever the node's plan
says: the author alongside the code, or a separate child node when tests are a large piece of work in themselves (a test kit, a game's
play script). Today's tester persona survives only as that second case, as an ordinary child.

## 6. Critique that asks for more, without scope creep

### The rubric

Three questions from the owner, two from the request, one about tests. Each finding is one line plus its fields.

| Question | Asks |
|---|---|
| **Gap** (owner) | Is something the contract or request implies missing? |
| **Depth** (owner) | Is what exists thin: placeholder detail, one case where several are implied? |
| **More** (owner) | Could there be more to it that a user would value, in the spirit of the request? |
| **Constraint** | Does anything break a stated constraint (one file, opens in Chrome, no network)? |
| **Wrong** | Is anything incorrect, including a test that asserts the wrong thing? |
| **Evidence** | Is any acceptance statement claimed without harness evidence? |

Fields per finding: `trace` (a request clause, a contract statement, or `extra`); `value` 1 to 3; `cost` S, M or L (against this node's
budget); `disposition` proposed by the reviewer.

### The scope guard

- `Constraint` and `Wrong` findings are always **now**.
- A finding traced to the request or contract is **now** when it fits the remaining budget, else it becomes a contract request upward.
- An `extra` finding goes to the **register** by default. It may be taken now only if its cost is S, its value is 3, the node has more
  than half its budget left, and it changes no contract outside the node. One such extra per pass.
- The reviewer proposes; the node's decide stage chooses and records why. Declines carry a reason.

This keeps the owner's "asks for more" and design-first D6's `Extra:` marking, and gives "more" a home that is not the current pass.

### Worked example: the city game of the browser-OS request

Request clause R2: "two of the 5 applications must be FUNCTIONAL 3D games, with one of them being a GTA clone". Constraint C1: one
script; C2: opens in Chrome.

Pass 1 artefact: a box city, a drivable car, shooting, a wanted level, a HUD (run 8's card). Critique:

| # | Question | Finding | Trace | Value | Cost | Disposition |
|---|---|---|---|---|---|---|
| 1 | Wrong | Test asserts `colours === 0` for "non-blank": inverted against its own message | contract | 3 | S | now |
| 2 | Gap | The wanted level rises but nothing responds: no police | R2 ("GTA clone") | 3 | M | now |
| 3 | More | The streets are empty: no traffic, no pedestrians walking | R2 (a GTA city is inhabited) | 3 | M | now |
| 4 | Depth | Buildings are untextured boxes of one colour: no windows, no variation | R2 | 2 | S | now |
| 5 | More | No sky: the background is a flat clear colour | R2 | 2 | S | now |
| 6 | More | Day and night cycle with street lights | extra | 2 | M | register |
| 7 | More | Birds over the rooftops | extra | 1 | S | register |
| 8 | More | Shops the player can enter | extra | 2 | L | register |
| 9 | Constraint | A proposed texture atlas loaded from a file | C1 | 3 | S | now: generate procedurally instead |
| 10 | Evidence | "WASD moves the car" checked only as `motion > 0`, which the idle animation also satisfies | contract | 3 | S | now: compare motion with and without input |

Pass 2 takes 1 to 5, 9 and 10. Its critique finds traffic cars passing through each other (Wrong, now) and suggests radio stations
(extra, register). Pass 3's critique finds nothing new traced to R2 above value 1: the node proposes stop, the harness agrees (section 7),
and the node hands up with three register entries. Finding 1 alone, caught before any developer attempt, would have removed the one failure that run 8's
city game never got past.

## 7. Budgets and termination

### Budget envelope

Per node: **passes**, **tokens**, **cost units**, **wall time**. The root's envelope comes from the run's settings (and, for hosted runs,
the owner's approval); each parent divides its envelope among its children and keeps a reserve for its own integration and critique
(proposal: 20 %). Budgets are named cost guards, never limits on detail ([project.md](../core/project.md) "Limits"): a node that needs more
detail divides, and a node that needs more budget asks its parent with a reason.

Defaults (provisional, to be set from measurement): passes derived from node size (1 for a trivial leaf, 3 typical, 5 ceiling before an
arbitrator must approve more); tokens and time derived from the engine's capacity and measured cost per pass of the same kit.

Spending is read from the ledger, tagged with node, pass and stage, so a crash never resets a budget.

### What ends a loop

The first that holds:

1. **Done:** the acceptance floor is met and the last critique has no **now** finding. The agent proposes stop; the harness confirms.
2. **Budget spent:** hand up with what is accepted, the rest as deficiencies; never discard work.
3. **Converged without done:** two passes in a row with no change in met acceptance statements and no new now-findings resolved. Hand to
   the arbitrator: accept with deficiencies, divide, or ask the parent.
4. **Oscillation:** a finding resolved in one pass reappears (same fingerprint: normalised text plus location) within two passes, or the
   artefact returns to an earlier revision's content hash. Stop, record both sides, arbitrator decides.
5. **Diminishing returns:** the last pass resolved only value-1 findings, or cost more than twice the previous pass for less gain. The agent
   may continue only with a reason, once.
6. **Held:** a blocking request is open. The node waits; its budget clock for wall time pauses.

The agent decides "enough" (owner) by proposing stop or continue with a reason at stage 4; rules 2 to 5 are where the harness overrides it,
and every override is a recorded decision.

## 8. The idea register

A canvas layer, `ideas`, beside the `concerns` and `deficiencies` layers the front door already shows. It absorbs today's dropped
`better-idea` concerns and the `proposals` layer planned in U5.

### Entry

| Field | Holds |
|---|---|
| id | `idea-N`, stable |
| title, body | one line; one short paragraph: what, why, for whom |
| anchor | the canvas block or node it is about (resolves when the block appears, CG6) |
| trace | request clause, contract statement, or `extra` |
| value, cost | as in the rubric, with the estimator's name |
| origin | node, pass, role and engine that raised it |
| status | `proposed`, `deferred`, `taken`, `done`, `declined`, `superseded` |
| links | duplicates merged into it, the node or revision that took it, the reason for a decline |
| fingerprint | normalised title plus anchor, for dedupe |

### Ownership, dedupe, triage, lifecycle

- **Add:** any role, any time. Adding never blocks and never spends the adder's pass.
- **Own:** the owner of the anchored node triages; cross-cutting ideas (no single anchor) belong to the root's architect.
- **Dedupe at add:** same fingerprint, or a near match under the same anchor (a cheap model check, local only), merges into the existing
  entry as "+1 from <origin>". Merges are reversible.
- **Triage:** at stage 1 of each pass, a node sees the folded list of `proposed` and `deferred` entries anchored in its scope, newest and
  highest value first, and may take (it becomes part of this pass's plan), defer, decline with reason, or promote to its parent.
- **Lifecycle:** entries are never deleted. `taken` links to the node; `done` links to the accepted revision; when a run ends, open
  entries stay in the project's register for the next run or for the owner.
- **Shown:** a layer view in the front door: by anchor, by status, by value; each entry deep-links to its anchor and origin.

Across projects (the [tool box](tool-box.md)) is later: register entries on a part travel with the part.

## 9. Edge cases

| Case | Resolution |
|---|---|
| **Conflicting reviews** | Two reviewers disagree on one finding: the arbitrator decides with both and the contract; if the disagreement is about intent, it goes to the owner's inbox, non-blocking, with the arbitrator's choice as provisional default. |
| **Reviewer wrong** | The author disputes (concern `wrong`) with evidence; the arbitrator decides. Each reviewer's overturned-finding rate is measured and shown; a reviewer above a threshold is replaced by a stronger engine for that kit. |
| **Endless refinement** | Section 7 rules 2 to 5. The register gives every unspent idea a home, so stopping loses nothing. |
| **Child disputes its parent's design** | The child raises `wrong` or `contradictory` on its contract. It keeps working on undisputed parts or holds. The parent's loop re-enters stage 1 for that contract; the answer is recorded. If declined, the child proceeds and records a deficiency where it cannot meet the contract. No check forces it to invent work or fail ([project.md](../core/project.md)). |
| **A changed contract invalidates siblings** | Contracts carry revisions; children pin the revision they consumed. A change marks consumers **stale** (U7). Stale nodes re-run their evidence first and reopen only if it fails; accepted work is kept. |
| **Parallel work colliding** | One owner per part; region claims (many-writers) for shared files; a collision is rebased or refused (fault F4), never silently merged. Two children asking for incompatible changes to one contract go to the parent as one decision. |
| **Crash and resume mid-loop** | State is derived from the journal (kept property). The unit of resume is the stage: a stage whose job was lost re-runs; a recorded decision is never re-taken; budget is read from the ledger; partial artefacts are salvaged (GW6). |
| **Weak or small models** | Smaller nodes (more division); critique as fixed yes/no questions with one line each; more weight on mechanical evidence; fewer default passes; scope confirmation always checked by a fresh context; harness termination rules carry more of the decision. |
| **No reviewer available** | In order: a different engine; the same engine in a fresh context; mechanical checks only. The last two are recorded (`fresh-context review`, `unreviewed`), and `unreviewed` acceptance is a deficiency. |
| **Human inbox** | The owner decides intent and permissions, never how to solve. Only intent, permission and stop-and-ask items block. Everything else carries a provisional default and proceeds. The inbox groups by node and shows the default, the reason and the cost of waiting. |
| **Infrastructure fault mid-pass** | Class I: retry then pause (GW13); no pass, attempt or budget spent on the work. |
| **Budget too small for the contract** | Detected at stage 1 (estimate exceeds envelope): ask the parent before working, not after spending. |
| **Register flood** | Dedupe at add; per-node view folded to the top entries by value; a node that only adds `extra` ideas with value 1 is a reviewer-quality signal. |

## 10. Visibility

What the owner sees, in the front door and in records, without reading transcripts:

- **Node tree** (the work graph view): each node's stage, pass N of its budget, outcome, and a one-line status.
- **Per node card:** the contract and its revision; acceptance statements with met or not, the evidence and who produced it; the latest
  critique (findings with dispositions); decisions with reasons; open requests; deficiencies; register entries anchored here.
- **Why a decision was taken:** every decide-stage record and every harness override carries its reasons, as policy decisions do today
  ([policy.cpp](../../src/policy.cpp)). A deep link from any artefact to the decision that produced it.
- **Cost per loop:** ledger rows tagged with node, pass and stage; per node, a small table of passes by tokens, cost units and wall time,
  and the share spent on critique and rework. Rolled up per subtree and per run.
- **Run report:** accepted, accepted with deficiencies, held, failed; findings resolved per pass (the convergence curve); register size
  and what was taken; reviewer disagreement and overturn rates.
- **Evidence honesty:** fresh-context, unreviewed, scripted and replayed evidence are visibly distinct from independent evidence, as the
  portal already does for scripted and stale evidence ([portal-work-overview.md](portal-work-overview.md)).

## 11. Other disciplines as lenses

A **lens** is a short rubric for one discipline plus the checks a kit supplies for it. Lenses run inside the critique stage; they are not
stages. A lens is applied only where the node touches its subject, says nothing when it has nothing to say, and can block only through a
finding traced to the request, the contract, or a standing rule.

| Lens | Applies when | Asks (examples) | Kit-supplied evidence |
|---|---|---|---|
| Request constraints | always | Does anything break a stated constraint? | single-file projection check; opens in Chrome |
| Architecture | the node delegates or defines contracts | Clean seams? Shared code raised, not duplicated? | duplicate scan (today's `qa`), contract checks |
| UX and accessibility | user-facing output | Can a first-time user use it? Keyboard, focus, contrast, readable text | browser helper captures; contrast check |
| Performance | real-time or large data | Meets its frame or time budget? | `page.fps`, timings |
| Security and safety | input, network, storage, code execution | Untrusted input handled? No network? No `eval` of data? | network guard; sandbox (kit increment 3) |
| Licensing | a part or outside code is used | Origin and licence recorded and compatible? | part record origin and licence |
| Documentation | the request or contract asks for it, or a public interface | Is the special feature documented, as R4 asks? | doc present and linked |
| Maintainability | code expected to be reused | Readable, divided, named? | long-function and duplicate scans |
| Operability | something long-running or a service | Errors visible, recoverable? | error console capture |
| Evaluation | always at the root | How will we know it works for a person? | rating kit (design-first M) |

**Without bureaucracy:** the node's stage 1 lists which lenses apply, from the kit and the contract (a library node: architecture,
maintainability; the city game: UX, performance, constraints). A child inherits its parent's lenses narrowed to its scope. A lens costs one
reviewer question block, not a reviewer. Lens findings use the same rubric fields and the same scope guard.

## 12. Mapping onto today's process data: keep, rebuild, delete

### Kept, because it is sound

- Processes as versioned data, resolved and pinned into the workflow at submit; the closed tool registry; unknown keys are errors.
- State derived from the journal on every pass, never stored.
- The predicate language, extended with loop facts (below).
- The kit core: kits, runners, the pure `judge`, verdict files, fault classes ([kit-core.md](kit-core.md)); the test-intent rule is a
  new judge rule.
- Requests that must be answered; deficiencies never shown as clean; the arbitrator; decision records with reasons; the ledger; mends;
  canvas executors and fork; region claims.

### Rebuilt clean-room

| Before | Becomes |
|---|---|
| `process-1`: a flat stage list, one `items` stage, acyclic | `process-2`: a **node loop** definition (the six stages), budgets, termination rules, lenses, acceptance floor; applied at every node. Each pass is acyclic; passes are counted. Predicates gain `node.pass`, `budget.left(kind)`, `critique.now`, `acceptance.met`, `evidence.unverified`, `children.all(STATE)`, `contract.stale`. |
| `items` stage with leaf and coordinator executors, personas tester, developer, integrator | Nodes with roles author, reviewer, arbitrator. A leaf is a node that does not delegate; a coordinator is a node in stage 5 and 6. |
| The escalation ladder (`RulePolicy`) | **Moves** at the decide stage: revise, think, divide (sections or children), ask the parent, escalate engine. The ladder's knowledge (stuck near pass goes to think first; same failures twice means suspect tests) becomes ordered advice for that decision, kept as tested rules. |
| `Plan::amended` (depth 2) | Children planned by their own node's stage 2, without a fixed depth; depth is a budget matter. |
| Work card | Node contract with acceptance statements, constraints, budget, revision. |
| `mustFailOnStub`, `share-70`, `justified` | The test-intent rule (section 5). |
| `reviewed@1`'s log-only review | The critique stage, which feeds decisions. |

### A sketch of `process-2` (provisional)

```json
{"schema": "process-2", "name": "iterative", "version": 1,
 "loop": {
   "stages": ["frame", "shape", "critique", "decide", "delegate", "integrate"],
   "critique": {"reviewer": "independent", "fallback": ["other-engine", "fresh-context", "mechanical"], "lenses": "from-kit"},
   "budget": {"passes": "derived", "tokens": "derived", "costUnits": "from-parent", "wallSeconds": "from-parent", "reserve": 0.2},
   "stop": {"converged": 2, "oscillation": 2, "diminishing": true}},
 "acceptance": {"floor": "contract", "evidence": "harness", "reviewer": "not-author", "testRule": "intent"},
 "child": {"process": "inherit", "mayNarrow": ["lenses", "budget", "kit", "delegate"]}}
```

Today's `standard`, `planned`, `designed` and `clarified` become settings of this one process (a clarify step is stage 1 at the root;
design-first is stage 2 at the root writing `design.md`), not separate stage lists.

### Deleted once the new path matched on the scripted suite (built: step 9 of [loop-core.md](loop-core.md))

`process-1` and its six files, the `items` stage kind, the tester and developer personas in plans, `mustFailOnStub`, the fixed ladder
order in `RulePolicy`, `AscentParams`, `Plan::amended`'s depth cap. Per the owner's rule the old path is deleted in the increment that
replaces it.

### Backlog items this replaces or absorbs (for the owner to confirm)

U4 (one cycle for all disciplines) and GW28 (layered iterative planning) in [unified-workflow.md](../sessions/unified-workflow.md);
D3 (card review), D5 (test push-back), D6 (rounds after green) in [design-first.md](../sessions/design-first.md); the interim tester
rule ([decision 16](../core/decisions.md#active-adrs)); canvas-reasoning items 4 and 6 (isolated second attempt, progress-gated turns) become loop moves and rule 3.

## 13. Measurement

How we would know it is better than today, on the same seeds and engines (U8 method: 5 seeds to look, 20 to decide, 95 % Wilson):

| Measure | Today's figure where known | Better means |
|---|---|---|
| A person's acceptance of the deliverable (rating kit, request clauses met) | run 8: no page built | higher |
| Nodes accepted, held, failed | run 8: 5 of 14 accepted, 3 never started | more accepted; none starved by a sibling |
| Attempts and tokens on work later discarded | run 8: dev-gta-game 6 attempts, failed on an inverted test | lower |
| Cost per accepted node, per accepted request clause | run 8: 388k tokens, about $0.10 for 5 items | lower or equal at higher acceptance |
| False accepts: defects an independent late review finds in accepted nodes | not measured | lower |
| Test quality: share of tests that fail on baseline as their intent says; mutation check on a sample | not measured | higher |
| Richness: now-findings resolved per pass; register entries taken later | not measured | positive, converging |
| Termination health: passes to stop; overrides by rule; oscillations | not measured | few overrides, no unhandled oscillation |
| Reviewer quality: overturned-finding rate | not measured | low |
| Small work: hello world calls, tokens, time | 3 calls on the scripted L0 rung | unchanged |

Order: scripted agents first (zero model calls, the L0 to L5 ladder and injected faults F1 to F9 plus new ones: wrong reviewer,
oscillation, contract change), then replay of recorded runs through the judge, then paired local-model runs. The browser-OS runs stay
parked until the owner asks.

## 14. Increments

Three, each whole and foundational. Built after the kit core (increment 1 of [kits-and-parts.md](kits-and-parts.md)), whose judge they use.

### Increment A: the loop and acceptance core (clean room, size L)

`process-2` and the node loop at every depth in the one engine (no second scheduler, ADR 1); node contracts with revisions; roles author,
reviewer, arbitrator; the acceptance floor with author and producer recorded in the journal; the test-intent judge rule; budgets read from
the ledger; termination rules 1 to 6; stale marking for changed contracts; resume at stage grain. Today's processes re-expressed as
settings of `process-2`.

**Done means:** scripted agents run L0 to L5 with zero model calls; hello world costs what it does today; fixtures for each edge case of
section 9; the old path's verdicts matched on the scripted suite, then `process-1`, personas and `mustFailOnStub` deleted; full tier passes.

### Increment B: critique, register and visibility (size L)

The rubric and scope guard as data; lenses supplied by kits (starting with request constraints, UX, performance, architecture); the
`ideas` canvas layer with dedupe and triage; hand-up reports; front-door views of the node tree, per-node cards, decisions and cost per
loop; ledger tagging by node, pass and stage.

**Done means:** a scripted city-game fixture reproduces the worked example's findings and dispositions; register entries survive a
restart and a second run; every model call and decision is reachable from a node (extends `run coverage`).

### Increment C: measured adoption (size M)

Paired runs against today's `planned` process on local engines; defaults for budgets, passes and thresholds set from the numbers;
reviewer engine choice per kit; the losing arm deleted. Real-model and hosted runs only when the owner asks.

**Done means:** the measurement table above filled for both arms; decisions recorded in [decisions.md](../core/decisions.md).

## 15. Decisions for the owner

1. **Acceptance floor** (challenge 1): parent acceptance statements, harness-produced evidence and a non-author reviewer are required
   before acceptance, in addition to tests arising from the work. Recommended: yes.
2. **Termination** (challenge 2): the agent proposes stop or continue; the harness enforces budget, convergence and oscillation rules.
   Recommended: yes, with defaults set by increment C.
3. **The added stage "integrate and hand up"** (challenge 3), so plans can be revised from below. Recommended: yes.
4. **`process-2` as a bounded loop** replacing `process-1`, personas and the fixed ladder, deleted in increment A once matched.
   Recommended: yes.
5. **Test-intent rule** (new, preserve, fix, guard against a baseline) replacing fail-on-stub. Recommended: yes, after the kit core's
   replay settles the interim rule.
6. **Reviewer independence for small models:** a fresh context of the same engine counts as review but is marked; `unreviewed` is a
   deficiency. Recommended: yes.
7. **Register scope:** one `ideas` layer per project now, absorbing U5's `proposals`; across projects later with parts. Recommended: yes.
8. **Order:** after the kit core, before U4 to U7 (which it absorbs in part); confirm the backlog items listed in section 12 are replaced.
