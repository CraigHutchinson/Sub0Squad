# Follow-up session: living delivery: soft faults, kept work, planning from code, and micro-delegation

Status: open (written 2026-12-01, Opus): a design for the owner's review. Nothing here is built. Backlog: [Soft faults, kept work and ongoing
planning](../BACKLOG.md#soft-faults-kept-work-and-ongoing-planning-owner-2026-12-01) and [Micro-delegation](../BACKLOG.md#micro-delegation-hello-world-as-the-proving-ground-for-splitting-owner-2026-12-01).
Related designs it consolidates with: [plan-decomposition.md](plan-decomposition.md) (planning by division) and [generic-harness.md](generic-harness.md)
(next priority: generic sizing, a reported parallelism ceiling). Evidence: the browser OS runs of 2026-12-01, local files (`out/` is not committed):
`out/runs/web-os/second/`, `out/runs/web-os/third/` and the hosted-model bridge logs `out/runs/web-os/bridge*/calls.jsonl`. `out/runs/web-os/fourth/` was in
progress while sections 1 to 5 were written and was read only after it was stopped (section 1.6).

**Read this first.** Every run measured here used Claude Haiku 5.5 at low effort through the hosted-model bridge. **It says nothing about a local model.**
Marks used below: **[V]** verified (with a file and line, or a run path), **[I]** inference, **[U]** unknown or not established. Line numbers are as read on
2026-12-01 in a tree with uncommitted changes (the `declarationOfLine` fix among them).

## The owner's request

> Lets also allow for repeated failures to allow soft-faults to pass through so they can be addressed in a follow up so for example the pack() issue could be
> explicitly ignored - and potentially resolve at the next step or kept as a deficiency for follow up manager/architecture/planner update. The effectiveness of
> work is a critical lever - discarding done work is a failure of the harness, especially when its over small matters such as this. Make a detailed opus review
> and consolidation plan as to how to support this. Consider if a new canvas layer could accommodate recording these issues etc. Also note the intent was that
> planning is an iterative thing that should be ongoing, evolved, the development itself is a form of planning also, so planning via actual code is the strong
> form of the architectural design. The system should encourage modularisation, and shared components and dependency ordering - so for example if a test
> feature could be utilised to make other/all later work better the common blocks should be passed back upto a planning/manager to consider a reshape etc. The
> Squad shall be a SCRUM like team of experts etc.

Added by the owner the same day:

> We could also consider that the Hello World sample could be panellised via micro-delegation of work. So for example one agent writes the `int main(){}` one
> writes the `str = "Hello World", one job writes the "return ..." etc. This is an extreme, fragmented, fast case of what actually occurs in a larger project -
> so getting the delegation/split/canvas workflow working at this fine/small case could infact be a valid proving ground. This would need introducting a
> lever/slider a system promp level for size-delegation. This would normally be auto-derived by a plan agent but the lever could be pushed for the test towards
> the point of considering delegation on a line-by-line basis, and in some places to parts of a line which is semantically the same just this actually could
> flag some early deficiencies.

("a system promp level" is read here as a lever expressed at the level of the system prompt.)

## Goal

Make the squad keep the work it has done. A fault the harness caused is detected as the harness's, recorded, and never charged to the work; a small fault
the model caused may pass as a **recorded deficiency** that a later step, the manager, the architect, the planner or the owner resolves, and the result is never
reported as a clean pass. Accepted work survives attempts, divisions, disputes, reshapes and run ends. Planning continues from the code. Common blocks are
proposed upward and ordered ahead of what needs them. A delegation-granularity lever, automatic by default and pinned by a test, makes hello world both the
justified-serial case and the finest proving ground for splitting. This brief is the review, the design and the order of work; it changes no code.

## 1. What the third run lost, measured

Request: the browser OS (same text as [plan-decomposition.md](plan-decomposition.md) section 1.1). Process `planned`, executor `fork` for developers.

### 1.1 The totals

| Measure | Value | Source |
|---|---|---|
| Model calls | 250 of the bridge's 250 (`--max-calls`); the run then had no engine | [V] `out/runs/web-os/bridge3/calls.jsonl` (250 lines), job stderr `the bridge's call limit is reached (250; --max-calls)` from `j-000035` on |
| Tokens | 1,459,355 prompt, 317,667 completion | [V] sum over `bridge3/calls.jsonl` |
| Cost | 0.3085 USD as the bridge reports it | [V] sum of `costUsd` |
| Wall time | about 20 minutes from the plan to the last job (ledger timestamps 1796118081 to 1796119278) | [V] `third/state/ledger.ndjson` |
| Items accepted | 8 of 20 (all six testers of the first plan's shape that ran, `dev-wm`, and three tester parts) | [V] `third/state/workflows/w-000001/items/*/accepted.json` |
| Deliverable | none: `dev-shell` (the page, `index.html`) never started, because it depends on `dev-fs` and `dev-apps`, which were never accepted | [V] `plan.json` deps; no `items/dev-shell` directory; `workflow.cpp:718` starts an item only when every dependency is accepted |
| Workflow end | none recorded: 66 jobs submitted, 63 finished, no `workflowFinished` record (the run was stopped) | [V] `third/state/journal/journal-000001.ndjson` record counts |

### 1.2 Where the calls went

| Spent on | Calls | Prompt / completion tokens | Source |
|---|---|---|---|
| Six sections that were never accepted (`pack`, `unpack` in `dev-fs`; `evaluate`, `winner`, `playMove`, `formatClock` in `dev-apps`), three attempts each, plus `pack` and `unpack` again after the division (`dev-fs.dev-capsule`) | 195 counted by the fork (6 of them in `dev-capsule` attempts 2 and 3 have zero tokens: calls refused by the spent bridge), so about **189 real calls, 76 % of the run** | **1,222,775 (84 %) / 220,064 (69 %)** | [V] `items/*/attempt-*/fork.json`, per-section `calls`, `promptTokens`, `completionTokens` |
| Cost of those calls | about **0.24 USD (78 %)** | | [I] a least-squares fit of `costUsd` on prompt and completion tokens over the 250 calls (0.106 and 0.498 USD per million); the bridge log names no job, so per-call attribution is not possible |
| Everything else: the planner (1 call), four testers, `dev-wm` (passed first time), 21 accepted sections, two architect divisions, the tester parts | about 61 | the rest | [V] by difference; [V] the ledger records the planner's call as 0 tokens although the bridge's call 1 is 3,366 / 18,286 (the two totals differ by exactly that): a ledger defect |

### 1.3 Why every one of the six sections was refused: the harness's own declaration

* Each never-accepted section's signature, as the harness recorded it, is a whole one-line stub: `export function pack() { return ''; }`,
  `export function evaluate() { return NaN; }`, and so on [V] (`fork.json`, `sections[].signature`). The sections that were accepted all have ordinary
  signatures (`function checksum(json)`), and `dev-wm`, whose stubs were not one-liners, passed first time [V].
* The harness put that "declaration" back over every reply (`applySectionSignature`, `src/fork.cpp:785`), so the file read
  `export function pack() { return ''; } {` followed by the model's body, and the check refused it [V] (`items/dev-fs/attempt-1/conversation-pack.md`
  lines 289 and 380 to 384).
* **339 of the 347** `SyntaxError` lines in all the run's section conversations are `Illegal return statement` at that declaration line; the other 8 are
  `Unexpected token` [V] (a search over `items/**/conversation-*.md`; each refusal appears twice, in its verdict and in the next prompt).
* **The model's first reply was usable.** `pack`'s turn 0 (`conversation-pack.md` lines 336 to 340) computes `CAPSULE1|<checksum>|<json>` correctly; it read its
  argument as `arguments[0]` only because the harness's declaration had no parameter (the planner's stub `pack()` had none: a second, softer contract defect) [V].
  For the other five sections the same refusal signature is verified; whether each first reply would have passed the tests is **[U]** (the tests were never
  run against them).
* The thrash control saw it and could not act on it: `pack` in attempt 1 had 10 calls, 10 refusals, 7 thrash turns, 2 identical replies [V]. The replies
  *changed* while the error stayed put on a line the model did not write: the harness-fault signature of section 3.3.

The same fault, not the 7,000-character cut, ended the **second** run's `dev-wm`: 10 of its 13 sections were never accepted, every one with a one-line-stub
signature, and all **193 of 193** syntax errors in their conversations are `Illegal return statement` [V] (`second/state/workflows/w-000001/items/dev-wm/attempt-1/`).
[plan-decomposition.md](plan-decomposition.md) section 1.2 left that failure's cause open ("the cut is a fact, not shown to be the cause"); this settles it, and
that sentence should be corrected when the brief is next edited.

### 1.4 What the ladder then did with good work

From the journal's decisions [V] (`journal-000001.ndjson`, `workflowDecision`):

1. `dev-fs` and `dev-apps`: attempt 1 `retry` (a section unaccepted), attempt 2 `think`, attempt 3 `decompose` (`src/policy.cpp:84-96`, then `:143-148`).
   Attempts 2 and 3 resumed attempt 1's canvas and re-ran only the missing sections (`resumedFrom` 1 and 2) [V]: within one item, accepted sections were kept.
2. **The division threw away 15 accepted sections**: 6 of `dev-fs` (`checksum`, `parseCapsule`, `splitPath`, `lookup`, `parentOf`, `createFs`) and 9 of `dev-apps`
   (`tokenize`, four parsers, `lineOwner`, `assertIndex`, `assertPlayer`, `pad`). `dev-fs.dev-capsule` started with a new skeleton and wrote `checksum` again
   [V] (`items/dev-fs.dev-capsule/attempt-1/fork.json`). The fork resumes only its own item's attempts (`src/fork.cpp:523-555`); the session and canvas executors
   do read an ancestor's draft (`src/llm_agent.cpp:111-117`), the fork does not [V].
3. **The division was a misdiagnosis and changed an accepted contract.** The architect saw the card and the last gate text (`src/architect.cpp:144-160`), not
   that the cause was the harness. Its new tester part specifies `pack(1) = '0031:1'`, while the accepted `tests/fs.test.mjs` (from `test-fs`) requires
   `pack({}) = "CAPSULE1|00f8|{}"` [V] (`items/dev-fs.dev-capsule/attempt-1/conversation-skeleton.md` against `conversation-pack.md`). Nothing checked the
   division against accepted tests; the integration of `dev-fs` would have failed on it [I].
4. The `dev-apps` division created new modules (`src/board.js`, `src/calc.js`, `src/clock.js`); `dev-apps.test-board`'s gate failed with
   `ERR_MODULE_NOT_FOUND ... src/board.js` [V] (`items/dev-apps.test-board/attempt-1/gate.txt`). That a divided plan's new files get no scaffold stub is the
   likely cause [I].
5. **After the budget ran out, 22 jobs failed in about 0.1 s each with HTTP 502** (`j-000035` to `j-000064`, exit 2) and the ladder read them as the model's
   failures: it disputed four ACCEPTED tester items (`test-apps` three times, `test-fs`, `dev-fs.test-fsapi`, `dev-fs.test-capsule`), started rearchitect and
   decompose jobs, and spent attempts to 5 [V] (journal decisions `reviseTests`, `disputed`, `rearchitect`, `restored`, `fail`). The decision context has no
   class for an unreachable engine (`src/workflow.cpp:803-804` builds `failure` from the job state and note only); the overseer does recognise
   `engine call failed` as fatal (`src/overseer.cpp`, rule 1), but only on the escalation path, which needs `--ask` [V].

### 1.5 The two tester-part failures that are not the harness's (as far as can be told)

`dev-fs.test-fsapi`, `dev-apps.test-calc` and `dev-apps.test-clock` attempt 1: "no reply was kept: 5 or 6 calls, 0 transactions refused" [V]
(`failure.json`). The turns alternate "plan written ... carried into the next turn" and "no transaction in the reply" (`dev-apps.test-calc/attempt-1/conversation.md`);
the plan says it must first read `tests/apps.test.mjs`, which was not in view [V]. Whether this is the model not acting or the think-plan-act loop not
serving the read is **[U]**; it is classed M with a possible harness part.

### 1.6 The fourth run: the whole planning spend discarded over one harness limit

The fourth run (`out/runs/web-os/fourth/`, stopped by the coordinator, read after it stopped) never left planning. From
`fourth/state/workflows/w-000001/planner.json` [V]: `valid: false`, 8 turns, **112,107 prompt and 115,322 completion tokens**, and every turn refused for ONE
problem only, `the plan is N bytes; keep it under 16000 (short cards, one-line examples, no filler)`, with N = 20504, 19558, 19311, then **19026 five times**.
Turn 1 was a whole plan, turns 2 to 8 edits (`kinds`). The replies `planner/turn-5.txt` and `planner/turn-8.txt` are byte-identical (same MD5) [V]; turns 4 to 8
left the plan at the same size. The bridge log for that run has 18 calls costing 0.166 USD in all (`bridge4/calls.jsonl`); which of them were the planner's is
not recorded there [U].

This is the clearest harness-authored soft fault seen: the refusal was the harness's own cap (`kMaxPlanBytes`, `include/sub0squad/plan_checks.hpp:21`, used
at `src/plan_checks.cpp:172` as read for [plan-decomposition.md](plan-decomposition.md) section 2), not any defect of the plan; the signature is S2 at its
plainest (the same refusal, the plan unchanged, then an identical reply); and the result was the worst possible: a plan with no other problem was thrown away
with every token spent on it, and no work started. The coordinator is removing that refusal in the working tree, so the behaviour is cited from the run data.
Under this design a size problem is never a refusal: it is the division lever's request ([plan-decomposition.md](plan-decomposition.md) section 4.4), and a
planner that cannot meet a soft check after the evidence of 3.2 proceeds with its best valid plan and a recorded deficiency (`plan-over-size`, assigned to the
architect), never with nothing.

## 2. Review: every place work is refused, thrown away, retried or lost

"Fault" says whose fault the refusal was in the runs of 2026-12-01 or by construction: **H** harness, **P** plan or architect, **M** model, **I**
infrastructure, as in [INTERVENTIONS.md](../INTERVENTIONS.md).

| # | Where (file:line) | What is refused or lost | What is kept | Whose fault, honestly |
|---|---|---|---|---|
| 1 | `src/fork.cpp:743-768` (commit check) | a section's reply whose function, with the harness's declaration, fails the precheck inside its own region | nothing of the reply; the refusal text and the function as it stood are shown back | H when the error is in harness-authored text (the 6 sections of run 3, 10 of run 2); M otherwise |
| 2 | `src/fork.cpp:785` (`applySectionSignature`) | the model's own declaration, replaced by the harness's | the harness's declaration | H by construction when the harness's declaration is wrong (pack); a protection when the model drifts (catalogue row 51) |
| 3 | `src/fork.cpp:689-692, 805-826` | a section after 3 ordinary turns and one `think` turn per attempt | the counters (`thrash`, `identicalReplies`); not the best refused candidate | depends on 1 |
| 4 | `src/fork.cpp:910-915` | the attempt ends `sections-missing`; the tests are NOT run on the accepted sections | committed sections, in the persisted canvas | the end is right; not running the tests loses evidence (H) |
| 5 | `src/fork.cpp:523-555` | a resumed attempt starts from the best earlier attempt of the SAME item only | committed sections of earlier attempts | correct within an item |
| 6 | `src/fork.cpp:964-968, 1005` (`restoreBest`) | a round that makes the file worse is undone | the best tested state | correct (row 70) |
| 7 | `src/fork.cpp:917-949` | uncalled functions removed by the harness | their text in canvas history, restored by `add-section` (`:498-513`) | correct; recorded |
| 8 | `src/harness_common.cpp:423-438` | gate exit 8 when a section is unaccepted | the reason | correct as a cause label |
| 9 | `src/harness_common.cpp:478-480` | fewer tests than `minTests` (a test file that fails while loading counts as one) | nothing | run 3's gates saw 1 test because the file failed while loading [V]; the per-test truth about 6 good sections was never measured (H, evidence lost) |
| 10 | `src/harness_common.cpp:485-502` | any failing test fails the item (codes 3, 5, 7 only steer the ladder: 10 tests and 15 %, 5 tests and 40 %) | `failures.txt` | acceptance is all or nothing: the reason a near pass cannot pass with a recorded deficiency |
| 11 | `src/harness_common.cpp:504-509` | only a full pass publishes `items/<id>/accepted/` | accepted outputs | correct; nothing between "accepted" and "lost" |
| 12 | `src/harness_common.cpp:455` and `src/workflow.cpp:718` | dependants see accepted outputs only, and start only when every dependency is accepted | | correct for hard faults; it is why one small soft fault starved `dev-shell` (the whole deliverable) |
| 13 | `src/workflow.cpp:773-797` | mends are skipped while a section is unaccepted | | correct for consequences; it also skipped the one mend that mattered (none existed for this H class) |
| 14 | `src/workflow.cpp:798-899`, `src/policy.cpp:65-172` | every failed attempt climbs the ladder: retry, think, decompose or sections, reviseTests, rearchitect, escalate, fail; `maxTotalAttempts` 10 | decisions with reasons | the ladder cannot tell H or I from M (row 15 of this table) |
| 15 | `src/workflow.cpp:803-804` | an engine failure (HTTP 502, budget) counted as an attempt | | **I counted as M** [V]: 22 jobs, four disputes of accepted items |
| 16 | `src/plan.cpp:262-330` (`Plan::amended`) | a division replaces the item by new children; nothing carries the parent's canvas, sections or contract | the parent's attempts on disk | **H**: 15 accepted sections discarded in run 3 [V] |
| 17 | `src/architect.cpp:144-160` | the architect divides from the card and the last gate text, "2 to 4" parts | | **P/H**: it never sees accepted sections, the harness-fault evidence or accepted tests; it contradicted one [V] |
| 18 | `src/workflow.cpp:338-365`, `:888-896` | a dispute voids an accepted item until its re-run passes, else `restored` | the accepted version on disk | correct mechanism, wrongly triggered by I (row 15) |
| 19 | `src/daemon_governance.cpp:9-30` (`applyGuidance`) | owner or overseer guidance voids acceptance of the items in scope | `dispute.txt` with "keep what already works" | by design; it can discard work the guidance did not concern |
| 20 | `src/canvas_agent.cpp:296-298, 1052-1070` | a canvas turn that makes things worse is reverted | the best tested revision, handed on (`:1085-1112`) | correct |
| 21 | `src/canvas_agent.cpp:1125-1128` | exit 3 when no turn produced files | | M (with the U of section 1.5) |
| 22 | run end / budget stop | no resumable state is declared; the ladder keeps consuming attempts against a dead engine | accepted outputs, canvases, conversations on disk | **I treated as M**; resume after a budget stop is not designed |
| 23 | `src/ledger.cpp` (via the planner's job) | the planner's tokens are recorded as 0 | | H (measurement only) |
| 24 | `src/plan_checks.cpp:172` (`kMaxPlanBytes`, being removed) and the planner's turn loop (`src/planner.cpp`) | a whole valid plan refused for its size; after the turn budget, `valid: false` and the workflow has no plan | the turns on disk only | **H**: run 4 lost 227,429 planner tokens and the whole run to it [V] (section 1.6) |
| 25 | the planner's turn loop | any plan refused on every turn ends with nothing, even when its only problems are soft | the best valid plan is kept only when some turn passed every check (`src/planner.cpp:427`, as read for plan-decomposition) | H: there is no "best plan with deficiencies" |

What is kept today, in short: committed sections within an item's attempts; the best tested state within an attempt; accepted outputs; the version
accepted before a dispute. What is lost: everything accepted below an item that is divided (fork); the evidence of which tests the accepted parts pass when one
part is missing; the best refused candidate of a section; any distinction between the harness's, the infrastructure's and the model's faults.

## 3. Fault classification

### 3.1 Hard and soft

The distinction is about **what may enter the work and what may proceed**, never about letting broken text into a file. A soft-passed section keeps its stub
in the file (so the file still parses and compiles); its best candidate is kept beside it as evidence; the item proceeds with a recorded gap.

| Hard: always blocks the work it is in | Soft: may pass as a recorded deficiency |
|---|---|
| a write outside the item's files (`harness_common.cpp:447`); a developer changing a test file or a gate file; a missing gate test file | one or more sections never accepted while the rest of the item passes the tests that do not reach them |
| text that does not parse or compile entering the file (it never does: the stub stays) | a minority of failing tests after the repair allowance (today's near pass), when no failure is in a contract example |
| an unparseable reply format (the reply is refused; nothing to keep) | fewer tests than the floor, when every test that exists passes |
| anything unsafe for the host (STATUS section 7) or touching credentials | a contract mismatch that the tests do not exercise (pack's missing parameter) |
| a test that passes against the stub where it must fail (the tester gate) | style, unused code, warnings the strict check reports and the mends do not clear |
| a requirement the owner marked as required with no implementation at all at the end | an uncovered requirement or a missing document, carried to the integrator and the report |
| an infrastructure fault (I): not a fault of the work at all, so it neither blocks nor passes; it **pauses** (section 4.4) | a harness fault (H): the work is quarantined, kept and continued, and the harness defect is raised (3.4) |

**Severity follows use.** A soft deficiency becomes hard for a dependant that needs it: when a dependant's card or tests reach a deficient symbol, the
deficiency is routed first to the item that owns it (not to the dependant's ladder), and the dependant waits on it (section 5.5).

### 3.2 Repeated failure is evidence, not a threshold

No rule says "after N failures, waive". Every decision about a repeating failure is a recorded `fault-decision` with its evidence and the lever values it used,
like the ladder's decisions (`toJson(ctx, dec)`, `src/workflow.cpp:854`). Levers live in the process's new `faults` object, every one overridable on the command
line, each a calibration recorded with the decision:

* `faults.harnessDetect` (off | on): run the harness-fault signatures of 3.3.
* `faults.arbitrate` (**on by default**, owner 3.6; off reproduces the old behaviour): a model arbitrator judges a fault the worker cannot get past.
* `faults.evidence.distinctReplies`: how many DIFFERENT replies must meet the SAME first error before the signature S2 counts. A starting value is a
  calibration from labelled fixtures (section 10.1), not a rule.
* `faults.waiverBudget`: a cost guard per run on soft passes, recorded when it acts (a waiver past it becomes an escalation, never a silent pass).

### 3.3 Telling the harness's fault from the model's

Mechanical signatures, strongest first; each records what it saw:

| Signature | Test | Run 3 |
|---|---|---|
| **S1 the error is in harness-authored text** | the first error's line (and column) falls inside bytes the harness wrote: a declaration it imposes (`applySectionSignature`), a skeleton it expanded, a scaffold or template line. The canvas already records who made each transaction (`Transaction::by`, Sub0Canvas `canvas.hpp`); the fork's declaration is a known line of each region | every refusal of the six sections: the error is on the declaration line [V] |
| **S4 the model's text passes alone** | check the reply's function with ITS OWN declaration (or alone in an empty file of the same language); if it passes and fails only with the harness's text spliced in, the fault is the harness's | `pack`'s turn 0 parses alone [V by reading; the check itself is not built] |
| **S2 invariance** | the same normalised first error (kind and location) across at least `distinctReplies` replies that differ from each other; identical replies do not count (that is a stuck model, already counted as `identicalReplies`, `fork.cpp:811-814`) | 10 calls, 8 distinct replies, one error [V] |
| **S3 breadth** | the same signature across several sections or items in one run, sharing one harness-authored pattern | 6 sections in 2 items in run 3; 10 in run 2 [V] |
| **S6 a harness limit, not a defect** | the refusal is a soft check of the harness's own (a size, a count) and the artefact passes every other check; the same refusal repeats while the artefact stops changing | run 4: 8 refusals for size alone, 19026 bytes five times, turns 5 and 8 identical [V] |
| **S5 infrastructure** | the engine call failed (HTTP 5xx, connection, the bridge's call limit, timeout with no tokens) | 22 jobs [V] |

S1, S4 or S6 alone classifies H (S6 for planning artefacts: the plan proceeds with a recorded deficiency); S2 and S3 raise the confidence and are recorded, never sufficient alone (a hard contract can make many replies fail the same way).
S5 classifies I. Anything else is M, or P when the failure points at the plan (an interface gap, a gate file no item writes: catalogue rows 10, 12).

### 3.4 Self-mending and INTERVENTIONS: a waived harness fault must stay loud

* An H classification never passes silently. It (a) quarantines the section (stub kept, candidate kept), (b) raises a deficiency of class H with the
  signature and evidence, (c) writes a **draft catalogue row** (`harness-defects.md` in the workflow directory: symptom, signature, evidence paths) for
  [INTERVENTIONS.md](../INTERVENTIONS.md), and (d) marks the run "harness defect seen". The final report lists harness defects first, the portal shows them
  in red, and the exit status is distinct (section 5.4).
* The standing rule still binds: the row is not done until it has a detector, a mend and a regression fixture. The general detector (S1, S4) is what lets the
  run continue; the specific mend (here `declarationOfLine`) is what removes the cause. A harness fault that recurs after its row is "fixed" is a failed mend
  and is shown as such ([INTERVENTIONS.md](../INTERVENTIONS.md) "What the table says", item 3: "a mend that does not reduce its signature is wrong").
* An H fault is never charged to the model: it costs no attempt, rung or strategy, and it is excluded from the model's metrics, but its calls are counted as
  **harness waste** in the scorecard ([METRICS.md](../METRICS.md)).

### 3.5 Gaming

A model must not learn to fail its way to a waiver:
* A waiver is never a success. A soft-passed item is `accepted-with-deficiency`; it scores as debt in every metric and grader, it reaches no tier gate as a pass,
  and its dependants see the gap.
* H classification depends on the error being in text the model did not write (S1) or the model's text passing alone (S4); failing repeatedly does not produce
  either.
* An M soft pass needs the rest of the item to pass its tests; a model that fails everything gets nothing.
* Soft passes per model, stance and item kind are counted; a rise is visible in the A/B (section 10.3).
* The waiver budget is a cost guard; past it a soft fault becomes an escalation.

### 3.6 Who may waive: a model arbitrator, self-healing by default (owner, 2026-12-01)

> Who can waive a fault - the fault, where it is from a plan an agent planner made a mistake and worker cannot satisfy needs no user-validation to waive - We
> should have a model oversee as an arbitrator on the fault with the planning excerpt, and the issue as input - so that the workflow should be self healing by
> default. Where a heal is not viable and keeps reoccurring the arbitration could then escalate.

This replaces the first draft of this section (a deterministic manager for soft faults, the owner for anything accepted or required).

**Decided by the owner:**
* A fault that comes from an agent planner's mistake, which the worker cannot satisfy, needs **no user validation** to waive.
* A **model arbitrator** judges it. Its input is the **planning excerpt** and the **issue**.
* The workflow is **self-healing by default**.
* Where a heal is not viable and the fault keeps coming back, **the arbitration escalates**.

**Proposed here (for the owner to correct):**

| Point | Proposal |
|---|---|
| The call | a fresh call in its own context, never the planner's or the worker's conversation. The issue is the refusal, what was tried (the best refused candidate and how the replies differ) and any mechanical signature (3.3) |
| Verdicts | **heal** (a small amendment to the plan or contract, then the work continues); **waive** (the work passes with a recorded deficiency, assigned to a later step); **uphold** (the plan is satisfiable: the worker repairs as today, with the arbitrator's reason in its card); **escalate** |
| A heal is proved, not claimed | the same mechanical checks and gates run again; the same signature after a heal means the heal was not viable |
| Escalation | first to the planner or architect for a reshape (section 7), and to the owner only when that is not viable either. Work that does not depend on the fault carries on meanwhile |
| What it cannot do | pass a hard fault (3.1), change accepted tests (decision 6), or change the owner's request. If the only heal would drop something the owner asked for, that heal is not viable, so it escalates |
| Harness faults | S1 and S4 still quarantine mechanically and stay loud (3.4). An arbitrator's waiver never closes a harness-defect row |
| Infrastructure faults | no arbitration: pause (no attempt charged) |
| Honest results | an arbitrated waiver is still a deficiency, never a clean pass (3.5, 5.4) |
| Cost | no call on a run with no stuck fault, so hello world pays nothing. Each verdict is recorded with its input, reason and tokens |
| Proof | scripted arbitrator verdicts first (all four, and a heal that does not hold); then measure heals that held, waivers later resolved and wrong upholds on the local engine |

"Stuck" is the evidence of 3.2 and 3.3, not a fixed count. The arbitrator runs on the run's own engine unless a profile names another.

## 4. Salvage: keeping partial accepted work

### 4.1 Within an attempt and across attempts

Kept today (section 2). Add:
* **Best refused candidate per section**: `attempt-N/candidates/<section>.txt`, the last reply that differed, with its refusal. A later attempt, a
  deficiency's resolver or a mend can try it first at zero model cost (in run 3, `declarationOfLine` applied to the kept candidates would have accepted at least
  `pack` [I]).
* **Run the tests on what is accepted** when sections are missing: the gate workspace gets a non-throwing stub for each unaccepted section (returning the
  neutral value the planner's stub returned), the tests run, and every failure whose message or stack names an unaccepted section is attributed to it.
  The result is `PARTIAL: 37 of 41 tests pass; 4 reach pack (d-3)`. Today one stub made the file fail while loading and the gate saw 1 test [V].

### 4.2 Across a division or a reshape

* `Plan::amended` gains an inheritance map: each child file is seeded from the parent's best canvas (or accepted output), restricted to the child's files; the
  fork resumes it as it resumes its own attempts, keeping committed sections. The session and canvas executors already do the same from drafts
  (`llm_agent.cpp:111-117`); the fork joins them.
* The architect's division prompt receives the accepted sections and their signatures ("these exist and pass their checks: keep them"), the deficiency
  diagnosis (an H deficiency means "do not divide for this"), and the accepted tests' worked examples as fixed facts.
* A division is checked before it is applied: a child contract example that contradicts an accepted test's example is refused (the contradiction check of
  [plan-decomposition.md](plan-decomposition.md) section 5.4, run on the fragment against accepted tests). Run 3's `CAPSULE1` contradiction is the fixture.
* **A division is never the response to an H fault**: the policy sees the H deficiency and quarantines instead.

### 4.3 Across disputes and guidance

Keep `restored`. A dispute or guidance that names specific tests or symbols voids acceptance only of the items whose files those touch; a dispute raised by an
attempt that failed for an I or H reason is not raised at all (run 3's four disputes would not have happened).

### 4.4 Across run ends and budget stops: resume

* **Infrastructure faults pause.** An engine failure with S5 records an `I` decision, costs no attempt, and moves the workflow to a new `paused` state with the
  reason (engine unreachable, budget spent). `advance()` is level-triggered (`workflow.hpp:3-5`), so a restarted daemon or a refilled budget resumes from the
  same record with nothing to repair.
* **The budget is known before it is spent**: the bridge's or engine's remaining calls (the generic-harness table C item "show calls used and left") is an input
  to admission: no new attempt starts that cannot finish; in-flight work finishes or pauses.
* At a stop, a **salvage report** (`salvage.md`, also in the final report): accepted items, accepted-with-deficiency items, partial items (committed sections,
  candidates, partial test results), open deficiencies, and the command that resumes.

## 5. The deficiency record

### 5.1 Data model (`deficiency-1`)

```text
id            d-1, d-2 ... per workflow
raisedBy      {role, item, attempt, job}          raisedAt
class         H | P | M | C | I                  (INTERVENTIONS classes)
severity      soft | hard                         signature  e.g. "harness-authored-locus", "near-pass-remainder", "uncovered-requirement"
subject       {item, file, symbol or section, requirements[], interfaces[]}
anchor        a Sub0Canvas SourceAnchor (path, revision, quote, blockId): where it is in code, if anywhere
evidence      {refusals, distinctReplies, firstError, conversation path, candidate path, partial gate counts}
decision      {action: quarantine | accept-with-deficiency | assign | escalate | reshape, by: rule | manager | architect | planner | owner,
               levers{...}, reason}
state         raised | carried | assigned | resolved | accepted-known | escalated | dropped
assignee      an item id, "next-step", or a role: manager | architect | planner | owner
resolution    {item, attempt, how: commit | mend | reshape | owner, verifiedBy: gate job}
links         duplicates | causes | blocks (dependants) | supersedes
```

**Truth and projections.** The journal is the truth, as for requests: new records `workflowDeficiencyRaised`, `...Decided`, `...Resolved`, folded into a
`std::vector<DeficiencyRecord>` on `WorkflowRecord` (beside `requests`, `include/sub0squad/workflow.hpp:80-94`). `deficiencies.json` in the workflow directory
and a Sub0Canvas layer (section 6) are projections; nothing reads them as truth.

### 5.2 Lifecycle

```text
raised --(rule or manager decision)--> carried (the item proceeds; the next attempt or step may resolve it)
       \-> assigned (to an item, the architect, the planner, the manager) --> resolved --(a gate passes over it)--> resolved+verified
       \-> escalated (hard for a dependant, or past the waiver budget: a blocking request to the owner)
carried / assigned --(owner)--> accepted-known (stays in the report as known)
any --> dropped (superseded by a reshape, or a duplicate), with the reason
```

"Resolved at the next step": a later attempt of the same item, the item's integrator, or a dependant whose commit makes the deficient section pass, resolves it
when a gate passes over it; the record names who resolved it.

### 5.3 Who reads it

| Reader | What it gets | Cost |
|---|---|---|
| the next attempt of the item | "Known deficiencies in your work" in its card, with the candidate | prompt tokens only |
| a dependant | the deficiencies linked to the files and interfaces it uses ("pack is a stub: d-3; do not rely on it") | prompt tokens only |
| manager (strategy step) | open deficiencies per item and their classes: decides carry, assign, escalate | deterministic, 0 calls |
| architect | P and C deficiencies, and clusters (section 7.3): a reshape request | a call only when a reshape is asked for |
| planner | uncovered requirements and contradictions at a re-plan | a call only at a re-plan |
| integrator | every deficiency of its parts: its gate re-checks them | 0 calls |
| report, portal, exit status | all of them (5.4) | 0 |

### 5.4 Honesty

* **States.** `WorkflowState` gains `succeededWithDeficiencies` and `paused` (`workflow.hpp:60`). An item's status gains `accepted-with-deficiency`
  (`ItemStatus`, `workflow.hpp:171-176`). The success note (`successNote`, `src/workflow.cpp:697-705`) never says "all items accepted" when one carries a
  deficiency.
* **Exit status.** A distinct exit code for succeeded-with-deficiencies and another for "a harness defect was seen", so a script can never take either for a
  clean pass (`sub0squad do` and `project wait`).
* **Report.** First line: `ACCEPTED WITH 3 DEFICIENCIES (1 harness defect)`, then the table; the gates' `PARTIAL` lines; the salvage report.
* **Graders and tiers.** `validation/` graders and T0/T1 gates count accepted-with-deficiency as not passed unless their own external check passes; the
  scorecard reports clean, with-deficiency and harness-waste separately.
* **Portal.** A deficiencies view beside the requests Inbox, with harness defects first.

### 5.5 Effect on dependants

A dependant may start when every dependency is accepted **or accepted with deficiencies none of which `blocks` an interface it uses** (decided from the
deficiency's `subject.interfaces` and the dependant's imports; when unknown, it waits). When a dependant's failure reaches a deficient symbol (the stub's
`not implemented: pack` message, or a test the partial gate attributed), the deficiency becomes hard for it and is assigned to its owner first; the dependant
is not charged an attempt for it. In run 3 this would have let `dev-shell` start once `dev-fs` passed with `pack` quarantined, and told it why `pack` was
missing [I].

## 6. A canvas layer for deficiencies, notes, proposals and provenance

### 6.1 What Sub0Canvas already has (verified in its `lib/include/sub0canvas/`)

* **Items in open layers** with an identity key, a source, a state, tags, typed links and open JSON data: `LayerItem` (`layer.hpp:26-35`), `StoredItem`
  (`store.hpp:66-78`). The layer name is a free string ("issues", "review", "prose"); `ItemState` is `open, held, done, verified, dropped`, and `orphaned` is
  derived (`store.hpp:26`, `isOrphaned` at `:315`). Link kinds are open strings with conventions `duplicates, causes, fixes, implements, discusses, blocks,
  partOf, supersedes, tests, documents` (`store.hpp:31-38`).
* **An event log** (every change an event, replay equals live; `store.hpp:1-5`), **subscriptions with inboxes** by layer, block, path prefix or event kind
  (`inbox.hpp`), **claims** on items, blocks and files with `block.carry@1` and `note@1` events (`claims.hpp`).
* **Anchors**: a resolved `Anchor` with block id, path, line and column range (`layer.hpp:12-21`), and a `SourceAnchor` text-quote selector bound to a revision
  (`anchor.hpp:20-31`); the **resolver** maps an anchor to a later revision and says `resolved`, `moved` (with confidence) or `orphaned`, never moving silently
  (`resolver.hpp`).
* **Block identity** per function or method, carried through edits (`block_index.hpp:3`), and across history by the revision index.
* Designed but **not built**: name anchors (an item anchored to a block not written yet: BACKBONE.md section 3.2); the `LayerItem` built today has no `name`
  field [V].
* The planned mapping for this repository ([Sub0Canvas BACKBONE.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/BACKBONE.md) section 8):
  CONCERNs become a `review` layer, the plan a `plan` layer, workflow nodes an `orchestration` layer; "the journal stays the truth for job state". Sub0Squad
  uses none of the store yet: phases 3 and 4 of [canvas-backbone-adoption.md](canvas-backbone-adoption.md) adopt it.

### 6.2 Recommendation

**A `deficiencies` layer is a layer name and a data convention, not a new library mechanism.** Everything it needs exists in the Sub0Canvas store. So:

* **Sub0Squad**: the journal holds the truth (5.1); a projector writes each deficiency as an item of layer `deficiencies` (key `squad/deficiency/<wf>/<id>`,
  `data` = the `deficiency-1` fields, state mapped: raised and carried = open, assigned = held under the assignee's claim, resolved = done, verified by a gate =
  verified, accepted-known = done with tag `accepted-known`, escalated = open with tag `escalation/owner`). Proposals (section 7) are items of a `proposals`
  layer; CONCERNs the planned `review` layer; provenance (who wrote which lines, H or M) is the canvas transaction log already. Links: `causes` from a
  deficiency to the refusals in `issues`, `blocks` to dependants' items in `orchestration`, `fixes` from the resolving commit.
* **Order**: after backbone phase 3 (a per-attempt store) and with phase 4 (the orchestration layer), so the deficiency layer is the orchestration layer's first
  companion rather than a second store. Until then `deficiencies.json` and the portal view carry it; nothing waits on the library.
* **Sub0Canvas library**: no change for the first version. Two later requests, made there first as the standing rule says: build **name anchors** (a deficiency
  about a function the plan names but no one has written: an uncovered requirement), and, only if section 9 shows the need, a **column-span edit**.

**Why not the request inbox alone.** Requests (`RequestRecord`, `workflow.hpp:65-78`) are questions waiting for an answer and can block nodes; a deficiency is a
known gap in work that usually blocks nothing. They link: an escalated deficiency raises a request, and the request names it. **Why not plan files.** A plan
records intent; deficiencies are facts about code and must follow it as it moves. **Why a layer.** Anchoring, moving with blocks, inbox delivery to the owner of
an area and the viewer come for free and are tested in the library.

### 6.3 When blocks move or vanish

The record keeps its identity by key, never by anchor. On each new revision the resolver re-anchors: `resolved` updates the place; `moved` shows the probable
place with its confidence; `orphaned` (the function was deleted or rewritten beyond recognition) makes the projector ask: if the deficiency's subject symbol
still exists elsewhere (a rename the block index followed, `block.carry@1`), follow it; if the subject was removed by a reshape, the deficiency is `dropped` with
reason "superseded by reshape N" or carried to the new owner the reshape names. An orphaned deficiency is listed in the report, never silently discarded.

## 7. Planning as an ongoing activity: development is planning, code is the strong form

### 7.1 Code is the design

The plan states intent; accepted code is the fact. After every acceptance a deterministic **reconcile** step reads the accepted files (the contract readers
that exist: `contractFunctions` in `src/contract.cpp`, the Sub0Canvas outline) and updates the plan's record of each interface to what the code declares: the
plan revision goes up, and a difference from the plan's contract is a recorded `C` deficiency when it matters to a dependant (a parameter the plan named and the
code lacks, pack's case) or a silent update when it does not. Stubs, skeletons and section declarations are the earliest form of this design; they evolve as
code lands, and the plan follows them, not the other way round.

### 7.2 Versions

* The plan carries a revision number; every accepted item records the plan revision and the interface versions it was accepted against.
* An interface whose version changes marks the accepted items that use it `stale`: re-gated (a gate job, no model call) and redone only if the gate fails.
* In-flight jobs finish against the revision they started on; their result is reconciled like any other.

### 7.3 When a reshape is triggered

Each trigger is evidence for a recorded decision, sent to the architect (or the block owner, in the `blocks` process of
[plan-decomposition.md](plan-decomposition.md)):
* a cluster of deficiencies on one block or interface (more than its peers, or the same class across items);
* an accepted common-block proposal (section 8);
* a contradiction found by consolidation between plan facts, or between a plan fact and accepted code or tests;
* an uncovered requirement at reconcile;
* the division lever of [plan-decomposition.md](plan-decomposition.md) section 4.4 crossed by a block's plan.

**What survives a reshape**: accepted items whose files and interfaces the reshape does not touch stay accepted; touched ones are inherited by the new items
(section 4.2), re-gated, and redone only where they fail; deficiencies follow their subject (6.3).

## 8. Modularisation, shared components and dependency ordering

### 8.1 Proposing a common block

A worker (or the integrator) proposes with a block beside its reply, parsed like a CONCERN (`takeConcerns`, `stance.cpp`; recorded before the reply is read):
`=== PROPOSE: common <name> ===` with the signature, what it does, who would use it, and the evidence (the duplicate it saw, the helper it had to write inside
its own function because the rules forbid new functions: `src/fork.cpp` system block). It becomes a request of the existing kind `proposal`
(`workflow.hpp:65`), non-blocking, scoped to the proposer's item, and an item of the `proposals` layer.

### 8.2 Duplication found mechanically

Deterministic, no model: across accepted and committed canvases, function bodies are normalised (identifiers mapped, literals kept, whitespace folded) and
compared by content id (Sub0Canvas `content_id.hpp`) for exact duplicates and by trigram similarity for near ones (the same normalisation and calibration
fixtures as plan-decomposition's consolidation harness, section 5.4, applied to code). Helpers written inside several sections (the fork forces nested helpers)
are found the same way. Each finding is a proposal with `source: harness`.

### 8.3 Judging, reordering, migrating

* **Judged** by the manager rule or the architect in one call, from recorded evidence: the number of pending items that would use it, the estimated size it
  saves, and its cost (one tester and one developer item, a reorder). The decision and its numbers are recorded.
* **Accepted**: a new item `common.<name>` (tester first) is added (`Plan::extended`, designed in PROCESS_DESIGN 2.3 and planned in plan-decomposition phase 3),
  and the PENDING items that would use it gain it as a dependency, so it runs ahead of them. Accepted items are not redone: each gets a soft deficiency
  "migrate to common.<name>" carried to a later reshape or to its next touch.
* A **test helper** that would make later tests better (the owner's example; the web harness already ships `tests/helpers/dom-stub.mjs`) is the same: a common
  item owned by a tester, ordered ahead of the testers that would use it.

## 9. Micro-delegation and the delegation grain

### 9.1 One lever with stops, recorded with reasons

**`delegation.grain`**, in the process's `planning` object and `--grain` on the command line. Its stops are meaningful units, not numbers:

| Stop | One worker writes | Today |
|---|---|---|
| `auto` (default) | the planner chooses a stop below and reports it, with the reason | |
| `whole` | the whole deliverable (justified serial) | the session or canvas executor |
| `module` | a file | plan items |
| `function` | a function or member | forked sections (`src/fork.cpp:617-637`), member and contract sections |
| `statement` | one statement line inside a function | not possible (9.3) |
| `expression` | a part of a line: an expression or literal in a statement | not possible (9.3) |

**One record, three forces.** The planner's (or architect's) reply carries a `delegation` object: `{grain, grainReason, ceiling, ceilingReason}`. The harness
adds the derived parts and records it all as one `delegation-1` decision in the brief:

* **grain** (this design): the unit of work. `auto` lets the planner choose the coarsest grain at which each unit fits one call and has its own check;
* the **division lever** ([plan-decomposition.md](plan-decomposition.md) section 4.4, `divideAtTokens`): pushes a unit FINER when it would not fit one call. It
  is the upper force on grain, in tokens derived from the engine;
* the **parallelism ceiling** ([generic-harness.md](generic-harness.md) B): how many units may run at once, reported and justified by the model, capped by the
  engine's slots and the ready width. It never changes the grain.

So it is one mechanism with one record, not three competing bars: grain decides what a unit is, the lever refines a unit that is too big, the ceiling decides how
many run together. Hello world with `auto` is `whole` and ceiling 1: justified serial in one planning turn (generic-harness's "done means"). Hello world with
`--grain statement` is micro-delegation at width 1 or more; a fine grain at width 1 is still a valid test of splitting and composition.

**In the system prompt**: one paragraph rendered from the same table the checks read (plan-decomposition's phase 1 principle: the prompt cannot disagree with
the checks): "Delegation grain: statement: each worker writes one statement of a function, in a slot the harness declares. The run pins this grain; plan at
it." or, for `auto`: "Choose the coarsest grain ... and report it with your reason."

**Enforced mechanically**: a pinned grain is checked on the plan (no unit coarser than the grain, unless the plan says why that unit cannot be divided, which is
recorded as a C deficiency) and on the skeleton (the harness, not the model, lays out the units: 9.3); `auto` is checked for consistency (a `function` plan
whose skeleton has one section is told so). A test pins the grain on the command line or in its fixture's process file; the decision record says
`pinnedBy: run`.

### 9.2 Why hello world is a proving ground

Every problem that micro-delegation meets is one that large projects meet, at a scale where a run costs seconds:

| At line grain in hello world | The same problem in a large project |
|---|---|
| the slot's surroundings are all written by the harness: a wrong slot declaration refuses every reply | the pack fault: a harness-made section declaration |
| `greeting` is declared by one worker and used by another | an interface between two modules |
| a statement cannot be judged alone: only the composed program prints | a module whose behaviour only its callers' tests show |
| declarations must come before use | dependency ordering |
| the line is rewritten when composed, so a note anchored to a slot moves or vanishes | anchors when blocks move or vanish (6.3) |
| two workers editing one line conflict | concurrent edits to one region |

### 9.3 The smallest unit today, and what breaks below it

Verified in the source and in Sub0Canvas:
* **Delegated unit: a named function.** The fork makes a section from each `not implemented:` stub inside a named fold region (`src/fork.cpp:617-637`); a stub
  outside a named function "stays as written" (`:629`); a skeleton with no stubs delegates nothing (`:645`). Member and contract sections are functions too.
  For C++ hello world, the only function is `main`: one section.
* **Edit unit: lines.** Sub0Canvas transactions are `replaceLines`, `insertAfter`, `replaceSymbol` (`canvas.hpp`, `CanvasOp`); a stale transaction is rebased
  through edits wholly before or after its lines, and any edit touching its lines is a conflict ("lines a-b were changed by ...", `canvas.cpp:131-147`). Two
  workers on different lines of one file can both commit; two on one line cannot. There is no column-span edit.
* **Identity unit: a function or method** (`block_index.hpp:3`; outline nodes use symbol kinds, `blocks.hpp`). There is no statement block.
* **Anchor unit: a column range** (`Anchor::column`, `endColumn`, `layer.hpp:19-20`; `SourceAnchor` quotes). Sub-line *addressing* exists; sub-line *editing*
  and *identity* do not.
* **Check unit: the fold region.** A section's commit is refused only for errors inside its region (`src/fork.cpp:757-761`); a statement slot has no region.
* **Claims**: on items, blocks and files (`claims.hpp`); the fork does not take them yet ([canvas-backbone-adoption.md](canvas-backbone-adoption.md) "Fork
  executor, later").

What line and sub-line delegation needs, in the order to build:
1. **Slots declared by the harness** (`statement` stop): the skeleton lays out a function as harness-owned lines with one marker line per slot, each slot with
   a typed contract written by the planner (`@@slot greeting: const char* greeting = <expr>;`). The fork treats each slot line as a section whose region is
   that line range. The harness-fault signature S1 (3.3) must exist first: at this grain nearly every byte around a worker's text is the harness's.
2. **A partial check per slot**: the file compiles with the other slots as typed placeholders (`return 0;`, `""`); behaviour is judged only at composition. A
   slot that compiles is `committed-unjudged`, a state the report names, never a pass.
3. **Composition**: the skeleton fixes the order; the integrator's gate runs the program's tests over the composed file.
4. **`expression` stop without a library change**: the harness writes the composed statement across lines so that each expression hole is its own line
   (semantically the same code), which keeps edits line-granular. Only if that proves insufficient: a column-span op in Sub0Canvas (a library change, made
   there first).

### 9.4 The fixture ladder, scripted before any model

| Rung | Grain | Units for C++ hello world |
|---|---|---|
| H0 | `whole` (and `auto`, which must choose it) | one tester, one developer; justified serial in one planning turn |
| H1 | `function` | `main`, plus a helper only if the plan justifies it (forcing it measures padding: the untraced facts of plan-decomposition section 5.5) |
| H2 | `statement` | the include, `main`'s signature (harness-owned), the greeting's declaration, the output statement, the return |
| H3 | `expression` | the greeting literal, the stream target, the line end, the return value |

**No model first**: scripted agents with recorded replies, as `test_fork` already drives the fork, run every rung, clean and with injected faults: F1 a
harness-wrong slot declaration (the pack class), F2 a syntax error in the worker's own slot, F3 two slots whose types disagree (`int greeting` used as a
string), F4 two workers on one line, F5 an engine 502 mid-run, F6 a slot never answered (budget). Expected: clean scripts compose and pass on every rung;
each fault raises exactly one deficiency of the right class (F1 H, F2 M, F3 C, F4 none: rebased or refused naming the holder, F5 I and a pause, F6 a soft
deficiency) and every other unit is kept. Then the local 35B on each rung, same seeds.

**Measured per rung**: calls, prompt and completion tokens, wall time, canvas conflicts, refusals by class, committed units later replaced (discarded work),
deficiencies raised, resolved and left, harness-fault detections (against the labelled faults), and whether the composed program passes. Micro grain is
dominated by prompt overhead per useful token; that is expected and measured, never a target.

### 9.5 Early deficiencies flow into the record

At micro grain most faults are interface and layout faults: slot contracts that disagree (C, assigned to the planner, who wrote the slot contracts), slot
declarations the harness laid out wrong (H, quarantined, defect row drafted), units no gate can judge alone (`committed-unjudged`, listed, checked at
composition). They are the same records as section 5, which makes this ladder the cheapest end-to-end test of the deficiency machinery.

## 10. The Squad as a SCRUM-like team of experts

Mapped onto what exists; a ceremony that costs model calls is added only with evidence.

| Scrum | In the squad | Cost |
|---|---|---|
| Product owner | the owner: the request, the `clarified` answers, accept-as-known, required requirements | 0 calls |
| Scrum master | the harness and daemon: mends, harness-fault detection, pauses, impediment removal | 0 calls |
| Product backlog | plan items, open deficiencies, proposals (data) | 0 |
| Sprint and increment | a wave: the ready items up to the ceiling; its increment is what passes its gates and the integrator | 0 extra |
| Sprint planning | the planner or architect (and block owners in the `blocks` process) | existing calls |
| Daily stand-up | none: inboxes and subscriptions deliver what changed | 0 |
| Sprint review | the integrator's gate plus reconcile (deterministic); a manager call only when a wave ends with open deficiencies | 0, or 1 call per such wave |
| Retrospective | the harness's own: draft catalogue rows, mend outcomes, the scorecard | 0 calls; a model retrospective stays off without evidence |
| Experts who own areas | specialist stances owning blocks ([plan-decomposition.md](plan-decomposition.md) section 4.3) | existing calls |

Hello world stays cheap: one wave, no manager call when nothing is open, no reconcile difference to report. The squad adds calls only where a deficiency or a
proposal asks for a decision.

## 11. Consolidation with the earlier designs

**One design, three briefs.** [plan-decomposition.md](plan-decomposition.md) owns how a plan gets more detail (architecture, blocks, the division lever,
consolidation of facts). [generic-harness.md](generic-harness.md) owns generic sizing, the reported ceiling and the daemon workflow. This brief owns what
happens when work meets faults (classification, deficiencies, salvage), planning from code, common blocks, and the grain lever.

| Overlap | Resolution |
|---|---|
| plan-decomposition's division lever, generic-harness's ceiling, this grain | one `delegation-1` decision record (9.1); each brief keeps its part |
| plan-decomposition principle 6 "a requirement no block owns is raised to the architect" | that "problem" is a deficiency (class P, signature `uncovered-requirement`, assignee architect): one record |
| plan-decomposition's consolidation harness (facts, duplicates, contradictions) | reused for division checks against accepted tests (4.2) and for code duplication (8.2): one normalisation, one fixture set |
| plan-decomposition: interface proposals as `proposal` requests | the same kind carries common-block proposals (8.1) |
| plan-decomposition section 1.2's open attribution of run 2's failure to the 7,000-character cut | **corrected here (1.3)**: the harness's declaration; that sentence should change when the brief is next edited |
| generic-harness table C "calls used and left", "no preflight" | the budget as an admission input and the pause (4.4) build on it; do C first |
| INTERVENTIONS "the self-mending loop (to build)" and "missing: a mending ledger" | the fault-decision records and draft rows (3.4) are that ledger's first form; the sketch there is superseded when this lands |
| the overseer's fatal rule for `engine call failed` (`src/overseer.cpp`) and the ladder's blindness to it | one classifier (S5) feeding both; the overseer's copy is deleted |
| canvas-backbone-adoption phases 3 and 4 | the `deficiencies` and `proposals` layers ride on them (6.2) |
| BACKLOG's "a reasoning or evidence step in each workflow decision" | the fault decisions and the grain decision are such steps |

**Conflicts to settle (the owner's, section 13):** plan-decomposition lets the architect divide "until the lever is satisfied"; here a division in response to an
H fault is forbidden and a division may not contradict accepted tests. Order: the harness-fault check runs before any rung of the ladder.

**To delete when this lands** (the project keeps no legacy): the policy path that decomposes on `sections-missing` without a fault class; the duplicate engine
fault rule in the overseer; the "self-mending loop (to build)" sketch in INTERVENTIONS once the ledger exists; the planner ledger row's zero tokens (a bug). There
is no `docs/PLAN_FORMAT.md` [V]; the plan form lives in `include/sub0squad/plan.hpp`, and the `delegation` and `deficiency` forms are documented there and in
`workflow.hpp`.

## 12. Phases

Each phase lands on its own, writes its tests first and sees them fail, keeps new behaviour off by default (a process parameter) except arbitration and the self-healing it
drives, which the owner wants on by default (3.6), and ends with the quick tier passing. Recorded replies only until phase 10; no agent starts a real-model run.

| Phase | What | Files (main) | Test seen failing first | Leaves out |
|---|---|---|---|---|
| **0 measure** | a salvage and waste report over saved runs: calls and tokens per class (H, I, M), accepted work discarded, work kept per call; fix the planner's ledger row | `src/cli_tools.cpp` (`run salvage <dir>`), `src/ledger.cpp`, tests with copies of run 3's `fork.json`, journal and ledger | the report on run 3 reproduces section 1's numbers (189 calls on six sections, 15 sections discarded by divisions, 22 I jobs); the ledger's planner row is non-zero | any behaviour |
| **1 regression fixtures** | (a) **the pack class**: a fork fixture with recorded replies in which a test seam corrupts a section declaration (any corruption, not only the one-liner), so the harness-fault path is tested independently of `declarationOfLine`; (b) an engine 502 in the middle of a ladder; (c) **the planner's soft-check loop**: run 4's recorded replies (turn 1 and the edits, turn 8 identical to turn 5) against a soft check the plan cannot meet | `tests/test_fork.cpp`, `tests/data/fork/harness-decl/`, `tests/test_workflow.cpp` goldens, `tests/test_planner.cpp`, `tests/data/planner/run4/` | (a) today: `sections-missing` after N refusals, no H class, a `decompose` decision; (b) today: attempts consumed and an accepted tester disputed; (c) as run 4 behaved: 8 turns, `valid: false`, no plan (with the size refusal removed, the fixture keeps a stand-in soft check so the path stays tested) | the fix |
| **2 infrastructure is not an attempt** | S5 classification, `paused`, budget-aware admission, no disputes from I | `src/workflow.cpp`, `include/sub0squad/workflow.hpp`, `src/policy.cpp`, `src/overseer.cpp`, `src/daemon_workflow.cpp` | fixture 1(b) passes: no attempt, no dispute, a pause; resume continues | soft passes |
| **3 harness-fault detection** | S1, S4, S2, S3 in the fork and canvas executors; S6 in the planner (the best plan whose only problems are soft proceeds with a deficiency; an identical reply ends the turn loop early); quarantine (stub kept, candidate kept), the draft defect row, the distinct exit (`faults.harnessDetect`) | `src/fork.cpp`, `src/canvas_agent.cpp`, `src/attempt_failure.cpp`, `docs/INTERVENTIONS.md` (a row for the detector) | fixture 1(a): H classified on the first refusal that shows S1 or S4, no rung spent, the rest of the item continues | deficiencies as records |
| **4 the deficiency record** | journal records, `WorkflowRecord::deficiencies`, lifecycle, cards, report, portal view, the new states and exit codes (`faults.arbitrate`) | `include/sub0squad/workflow.hpp`, `src/workflow.cpp`, `src/agent_card.cpp`, `src/workflow_status.cpp`, `src/portal*.cpp`, `web/portal.js` | a mock run with a quarantined section ends `succeededWithDeficiencies`, never `succeeded`; its report's first line says so; scripted arbitrator verdicts (heal, waive, uphold, escalate) each take their path, and a heal that does not hold escalates | partial gates |
| **5 partial gate and dependants** | non-throwing stubs in the gate workspace, failures attributed, `accepted-with-deficiency`, the dependant rule (5.5) | `src/harness_common.cpp`, harness hooks, `src/workflow.cpp` | run 3's `dev-fs` shape: the gate reports how many tests pass and which reach `pack`; `dev-shell` may start | |
| **6 salvage across divisions** | `Plan::amended` inheritance, fork seeding from ancestors, the architect's facts, contradiction check against accepted tests, no division for H | `src/plan.cpp`, `src/fork.cpp`, `src/architect.cpp`, `src/plan_consolidate.cpp` (plan-decomposition phase 0) | a division of a fork item keeps its committed sections; run 3's `CAPSULE1` fragment is refused | |
| **7 micro-delegation, scripted** | the grain lever and its record, the prompt paragraph, slots at `statement` grain, the partial slot check, H0 to H2 with scripted agents and faults F1 to F6 | `src/planner.cpp`, `src/fork.cpp`, `src/cpp_templates.cpp`, `tests/test_fork.cpp`, `tests/data/micro/` | H2 with F1 raises one H deficiency and composes the rest; `auto` on hello world records `whole` with its reason | `expression` grain |
| **8 the canvas layers** | `deficiencies` and `proposals` projected into a Sub0Canvas store, anchors and re-anchoring | after backbone phase 3; `src/` projector, portal | a deficiency follows its function across an edit and is `dropped` with a reason when a reshape removes it | library changes |
| **9 planning from code, common blocks** | reconcile, plan revisions and stale marking, reshape triggers, `PROPOSE` blocks, code duplication | `src/workflow.cpp`, `src/plan.cpp`, `src/stance.cpp`, `src/plan_consolidate.cpp` | a duplicated helper in two accepted canvases becomes a proposal; an accepted one is ordered ahead of pending users | model-backed manager |
| **10 A/B** | section 12.1 | `experiments/`, `docs/EXPERIMENTS.md` | the driver and graders on recorded runs, no model | |

### 12.1 Measurements for the A/B (same seeds, same engine profile)

Arms: today (all `faults` off) against phases 2 to 6 on. Fixtures: hello world (H0), the calculator as a web page, the browser OS; the micro ladder H0 to H3
on its own. Primary: **work kept per call** (accepted sections and test files per model call), **accepted work discarded** (sections or items accepted and later
lost to a division, dispute or reshape), and requirements met by the graded deliverable. Secondary: **deficiencies raised, resolved later, left at the end**,
by class; harness-fault detections against the labelled fixtures (precision and recall); I faults that cost an attempt (target zero); calls and tokens to the
first deliverable; disputes raised. Rates with Wilson intervals (`scenario compare`). Hosted-bridge runs only as machinery checks, each asked for by the owner;
the evidence is the local 35B.

### 12.2 Risks

* **Hiding defects behind waivers**: the loud path (3.4), distinct exits, graders that never count a deficiency as a pass.
* **False H classification** lets a model fault through as "the harness's": S1 and S4 are byte-level and tested on labelled fixtures; an H item still costs
  calls in the scorecard.
* **Soft passes accumulate** into an integration that never works: severity follows use (5.5), the waiver budget, the integrator re-checks every deficiency.
* **Salvaged code is wrong code kept**: inherited sections are re-gated; a stale mark forces a check, not trust.
* **Micro grain cost**: overhead per useful token; it is a proving ground, never a default.
* **Work in progress**: phases 2 and 6 touch the ladder and the fork that the generic-harness and web harness work also change; start after those land.
* **One hosted run**: everything in section 1 is one model on one request; rates are unknown.

## 13. Decisions for the owner

| # | Decision | Recommendation |
|---|---|---|
| 1 | Infrastructure faults stop costing attempts (phase 2): on by default as a defect fix with a switch to reproduce, like STATUS question 7, or off by default? | On by default, with the switch; it only stops the harness charging the model for a dead engine. |
| 2 | Harness-fault quarantine (phase 3) and soft passes (phases 4 and 5) | **Decided (owner): self-healing by default** (3.6). The A/B measures it against a switched-off arm. |
| 3 | Who may waive | **Decided (owner):** a model arbitrator, with no user validation for a plan fault the worker cannot satisfy; it escalates when a heal is not viable and the fault recurs (3.6). Open: the proposed limits in 3.6, above all the order of escalation and what it may not change. |
| 4 | New terminal state `succeededWithDeficiencies`, `paused`, and distinct exit codes | Yes; never counted as a pass by any grader or tier gate. |
| 5 | Where deficiencies live | The journal as truth, projected to a Sub0Canvas `deficiencies` layer after backbone phase 3; no library change for the first version. |
| 6 | May a division or reshape change a contract that accepted tests cover? | No, unless the owner or the planner revises those tests explicitly; a contradicting fragment is refused. |
| 7 | Divisions carry accepted work in the fork (phase 6) | Yes, on by default once tested (it is the fork joining what the other executors already do). |
| 8 | The grain lever, its stops, `auto` as default, and the micro ladder as a proving rung | Yes; scripted first, then the local 35B; `expression` grain by the line-layout route before any Sub0Canvas column op. |
| 9 | Name anchors in Sub0Canvas (for deficiencies about functions not yet written) | Ask for them in Sub0Canvas when phase 8 needs them; not a blocker. |
| 10 | Scrum ceremonies as model calls (stand-up, retrospective) | No; only a manager call per wave that ends with open deficiencies, measured. |
| 11 | Correct plan-decomposition section 1.2 with section 1.3's finding | Yes, in the next edit of that brief. |

## Done means

Phase 0's report reproduces section 1 from the saved runs with no model. Fixture 1(c), run 4's planner replies, ends with a plan carrying a recorded
deficiency instead of no plan. Fixture 1(a), the pack class injected through a seam, ends with one H deficiency, the
rest of the item kept and no rung spent; fixture 1(b) pauses instead of disputing. A mock run with a quarantined section ends `succeededWithDeficiencies` and
says so on its first line, with a distinct exit. A division of a fork item keeps its committed sections and refuses a contradicting contract. The micro ladder
H0 to H2 passes with scripted agents, each injected fault raising exactly one deficiency of the right class. The A/B result is in
[EXPERIMENTS.md](../EXPERIMENTS.md) with its cost, and the defaults follow it.

## Environment and constraints

The owner's standing rules ([STATUS.md](../STATUS.md) sections 6 and 7): nothing leaves the machine and frontier stays off; a hosted-bridge run only when the
owner asks for that run; no downloads or installs without asking; agents start no engine, daemon, portal or real-model run; builds at `-j2`, one at a time;
new capability off by default; every manual fix is a catalogue row with a detector, a mend and a fixture; commit as you go and confirm before pushing; changes to
Sub0Canvas are made there first; this repository is public and never names a private repository.
