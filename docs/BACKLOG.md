# Backlog

Work that is understood but not done, in three horizons. Updated 2026-12-01. Each item names where its design lives. The focus is the proving sandbox: every
change to how the squad works is an experiment on the local engine, with a hypothesis, a fixture and an A/B on the same seeds
([EXPERIMENTS.md](EXPERIMENTS.md)). What is done is in [STATUS.md](STATUS.md); the older backlog is in git ([ARCHIVE.md](ARCHIVE.md)).
**Resuming the tier work?** [RESUME.md](RESUME.md) (2026-11-23) is where it stands and what comes next; the brief is
[sessions/tier-work-resume.md](sessions/tier-work-resume.md).

## The Canvas is the front door: Squad injects its views and controls (owner, 2026-12-01)

> look at the Squad portal and how it could be an extension/layer/view on the Sub0Canvas - this is an opus design task. For instance the current Portal canvas
> view tracks just the current/latest but ideally the canvas viewer shall allow following a session/user focus etc. For the task graph this is a specialisation of
> a layer view to allow a extension to the presentation of the data it shows - also considering how the cross-layer linkage/coherency is cross referenced or if it
> sits in a partition etc.

> An axis to consider is that the Squad portal is not a seperate thing and the Canvas is the active entry point viewer to the workflow. The Squad would inject new
> views, and workflow pages/panels into the viewer. So for example 'new project' and running project views and controls.

> The old/current Squad portal was based around pre-canvas architecture so legacy suport is not necessary - the plan is forward looking only

> For item 8 - keep this open as deep links for sharing context is of value for other work, so its not dropped, just reprioritised.

> Continue - ensure all related projects have the planned backlog updated respectively as the forward looking design is the next milestone for the full backbone
> integration .

> Clarify the next milestone is the Canvas backbone which includes the Canvas Viewer as the backbone of the portal view

**The next milestone is the Canvas backbone** ([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md)): the whole of the squad's move
onto the canvas, **including the Canvas viewer as the backbone of the portal view**. This section is that viewer part: part of the milestone, not the whole of
it. Nothing of the viewer part is built. Design: [sessions/canvas-front-door.md](sessions/canvas-front-door.md). In short: Sub0Canvas's viewer becomes the shell,
Squad an extension of it and the provider behind it, and Squad's data are layers; following needs a new activity record; the task graph is the `orchestration`
layer drawn by a generic graph view, in the project's one logical store rather than a partition of its own. The first slice follows scripted workers: a
canvas item and a forked one. Decisions 1 to 7 of its section 11 are open and the plan is carried on their recommendations; 8 is answered: deep links are kept
open and reprioritised.

| Phase | This repository's work (design section 8) | The other repositories |
|---|---|---|
| **F1** follow a worker | SQ0 the provider's server and its security rules; SQ1 a snapshot at every commit; SQ2 activity records (pulls the per-attempt log part of the store phase forward); SQ3 the served shell and the Squad extension, with a Runs page; delete the old Canvas tab | Sub0Canvas FD1a to FD5, E7, FD12 |
| **F2** the run lives in the Canvas | SQ4 Run, Home, Evidence and Engines pages; then SQ7, delete the old portal | Sub0Canvas FD6 (answering), FD7, FD8a |
| **F3** graph and links | SQ5 the daemon's `orchestration` layer | Sub0Canvas FD8b, FD9, FD11 |
| **F4** controls | SQ6 spend and steer commands, after a security review | Sub0Canvas FD6, the rest |
| **F5** the whole record | the control, test and bench layers (backbone phase 5) | Sub0Canvas FD10 |
| no phase gate | | Sub0Canvas FD13, deep links for sharing context (provisionally after F1) |

The Sub0Canvas side: its [front door brief](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/sessions/canvas-front-door.md). Sub0Fabric (the
transports, W4; the shared viewer contracts, W7) and Sub0LlmEngine (what the Engines page can show) note their parts in their own backlogs.

## The canvas gives what is asked for; agents query, delegate and push back (owner, 2026-12-01)

> Lets include this into the Canvas backbone work plan - lets stop the current run and make the planned changes as the agent shall use the unified workflow at
> which the canvas allows access to any/all the necessary requested information - the model will be able to query, delegate, push-back etc.

In the backbone plan ([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md), "The squad works through the canvas"). The local run was
stopped for it. This settles unified-workflow decision 4, and goes further than its recommendation: bodies are readable too.

## Every flow is two-way: the tester first (owner, 2026-12-01)

> Its possible the tester is in a hard place wihtout knowing about pushback "Hmm, actually — wait. Let me reconsider the pong contract. "step() advances the
> ball." So step() changes the ball's position. Observable? No position getter. Score changes when ball passes paddle. So the only non-vacuous pong test is
> score changes. OK."
> The tester should be openly defined with push back to delegate requests back for inclusion - all communication and flows is bi-directional and should be
> emphasised as such.

Designed in [sessions/unified-workflow.md](sessions/unified-workflow.md) section 3.9; groundwork GW17a to GW17c (section 15). **They go first** (owner,
2026-12-01: "Pushback first"), before the planner's reply limits.

**Seen in the local run** (`items/test-games`, attempts 4 and 5):
* The contract gives the pong game one thing to observe, `getScore()`, yet its worked examples promise that `movePaddle('left')` shifts the paddle (and that
  eating food raises the snake's score). The tester worked this out ("there's no public API to observe paddle position") and had nowhere to send it.
* The gate requires 7 in 10 tests to fail against the stub (`src/harness_common.cpp`). It refused the tester at 0 of 8, 2 of 10 and 6 of 15, so the tester
  went looking for tests that fail, not for what was wrong. The share is also a fixed number of the kind [PROJECT.md](PROJECT.md) "Limits" argues against.

**The item then failed**, after five attempts. The full trace is [sessions/unified-workflow.md](sessions/unified-workflow.md) section 2.1: the stub the
harness asks for already returns the right starting values, so no test that keeps to the contract could fail on it; the 8 tests that did fail assert invented
rules, and fail the same way on a different, allowed implementation; two attempts were lost to reads that were never answered; and the card rewriter was
given no failure evidence. Groundwork GW18 to GW20.

**What existed then** (read from the source):
* The `CONCERN` block was told only under `--stance specialist`, which is off by default; this run used the baseline, so no worker was told of it. **Changed since
  (GW17a):** every stance but `closed` now tells every worker how to push back.
* It is still one-way. It is appended to the attempt's `concerns.md`, and the only other reader found is `sub0squad replay`, which counts and points at
  it. The workflow, the daemon, the planner and the portal do not read it. The acknowledgement told the worker it was "recorded for the owner of what you
  questioned", which nothing did; it now says only that the concern is recorded with the attempt.
  **Changed since (GW17c, off by default):** a failed tester attempt's concerns can be answered by the planner ([sessions/unified-workflow.md](sessions/unified-workflow.md) 3.9).
* The workflow has request records (`raiseRequest`, answered by a person) that a worker's request could travel on.

## The one plan for the 2026-12-01 concerns: the unified workflow

Every 2026-12-01 entry below is resolved in ONE design, [sessions/unified-workflow.md](sessions/unified-workflow.md) (its section 1 traces each owner concern to a
design section and a phase), and its phases are merged into the backbone plan ([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md), "The
consolidated order"). Work that can start now, with no open owner decision: its section 15. Open owner decisions: its section 17.

## Agent tooling: a milestone watch on the command line (owner, 2026-12-02)

> We should add agentic tooling like this to the projects. The cli work is not complete and it's possible something on that is relevant to document on the plan.

An agent supervising a run polled `project status` text with its own script to get a few reports as the run moved. Make it a command:
`project watch ID [--since CURSOR] [--timeout SEC] [--json]` returns when an item settles (accepted, failed, dropped), a stage finishes, a blocking request
opens or the run ends; starts and retries are not reported. It prints the milestones and an opaque cursor for the next call, so nothing is lost between calls.
Exit 0 progress, 1 run ended, 2 usage or unknown workflow, 3 daemon down (after `--grace`, default 300 s), 124 nothing new. **First slice**, test seen failing
first: a scripted run with two items gives two watch calls, each reporting one acceptance, and a stopped daemon gives exit 3. In the same change `project wait`
exits 3 when the daemon is down: today it ignores that and polls the journal until its timeout. It can land beside the canvas store work, which stays first.
(Done 2026-12-02: `project wait` exits 3 after about 3 s without a daemon.)
**Built 2026-12-02** as `project watch ID [--since CURSOR] [--timeout SEC] [--grace SEC] [--json]`: it polls the status (no daemon change); the cursor is the
list of milestones already told, so it grows with the run. A run waiting for a plan is told once as `run awaiting-plan`.
Once run state is on the store, the same contract reads a canvas subscription (Sub0Canvas backlog item 23).

Other unfinished command-line work: `metrics`, `process mends`, `--json` on `project wait`, a workflow resume verb, and agents raising inbox requests.

## Fidelity beyond "tests pass": review each node before work, iterate past green (owner, 2026-12-02)

> From thr image I'm surprised the browser os isn't better and higher fidelity. It's possible the test first was restricting what the developer did to satisfy tests
> and was less open to flex and evolve? This should be something the milestone/iterarive/backbone should aid in resolving. The goal is iterative chunks but not
> limiting of work, so delegation and working harder to exceed what a single session should create. So in the case of the game creator it should be the planning,
> split, breakdown the work into it's parts and responsibilities so that before starting a work the node could be reviewed for if it could be improved by a plan
> and delegation etc.

**What the 2026-12-02 browser OS run shows** (record kept locally): writing tests first holds the work back only in part. The planner's first reply fixed the
racer's formulas before any design, and moved the games to pure maths because the fake DOM has no canvas. The developer card said "implement exactly" with
"rendering is the shell's job" (the module is 37 lines). The page declares that logic again instead of importing it, its tests search the text, and the
integration only fetches files. Nothing asks for more once the tests pass. The "GTA clone" is a straight striped road.

Builds on GW28, the unified workflow's write-or-divide step (3.2) and grain lever (7.2), GW24, GW25 and GW29. The gap: nothing reviews a card before work
starts, contracts are written before the design they belong to, nothing measures whether the page is good, and no round follows green. Each step is behind a
switch and proven by A/B on the local engine:

1. **`web.drive`, report only:** headless Chrome over its debugging protocol (Node's own WebSocket, nothing installed; recorded as "not checked" without
   Chrome): console errors, open and reopen each application, send keys, compare canvas frames. First test seen failing: a page whose canvas never changes
   under input is reported static.
2. **`leaf.review` before work:** for a card of complexity 3 or more, or carrying a requirement a person sees: write it, divide it (outline, then delegate), or
   design first; frozen formulas may become observable behaviour. Test: a scripted run with a racer pair gets a design part ahead of the tester.
3. **Rounds after green:** the drive report goes back to the milestone's owner, who revises the design; the tester revises its tests from it; the page imports
   the tested modules. Provisional: two rounds, stopping early when the drive result stops improving.

**Step 1 as built (2026-12-02), part of it:** `SUB0SQUAD_WEB_DRIVE=1` (off by default) makes a web integration drive `standalone.html` and write `drive.txt`
in the workflow directory: script errors, five keys and up to 20 buttons, whether each 2d canvas ever changed; `SUB0SQUAD_CHROME` names a Chrome elsewhere.
It never fails the run. **Not yet:** reopening applications, dragging, mouse input on canvases, WebGL canvases, a verdict that anything reads. A canvas that
animates by itself reads as "changed" whether or not it answers input. The 2026-12-02 browser OS page drives with no errors and both canvases "changed", so
this step does not see that run's gaps.

**Measure** (same seeds, off against on; five for a look, twenty to decide): the owner's blind rating of paired screenshots against a checklist from the request;
applications that open without error; canvas change under input; shipped lines a test runs; calls and time. The four choices here (which cards, how many
rounds, Chrome as a dependency, who judges) are provisional until the owner says otherwise.

**Accepted (2026-12-02): module design is the first stage, and freedom for experts is a core pillar.** The design, which replaces steps 2 and 3 above, is
[sessions/design-first.md](sessions/design-first.md): recursive module design, a card review, push-back on tests behind an honest gate, and rounds after green,
in slices D1 to D6, with vision tooling, a knowledge store for larger projects and sandboxed dogfooding recorded for later.

## Next priority: no project-specific assumptions, a reported parallelism ceiling, a safer daemon workflow (owner, 2026-12-01)

Brief: [sessions/generic-harness.md](sessions/generic-harness.md) (it quotes the owner). Ordered as the unified workflow's phases U0 and U1 (first) and the ceiling in
U4, proved in U8; its groundwork packages GW1 to GW10.

## Soft faults, kept work and ongoing planning (owner, 2026-12-01)

> Lets also allow for repeated failures to allow soft-faults to pass through so they can be addressed in a follow up so for example the pack() issue could be
> explicitly ignored - and potentially resolve at the next step or kept as a deficiency for follow up manager/architecture/planner update. The effectiveness of
> work is a critical lever - discarding done work is a failure of the harness, especially when its over small matters such as this. Make a detailed opus review
> and consolidation plan as to how to support this. Consider if a new canvas layer could accommodate recording these issues etc. Also note the intent was that
> planning is an iterative thing that should be ongoing, evolved, the development itself is a form of planning also, so planning via actual code is the strong
> form of the architectural design. The system should encourage modularisation, and shared components and dependency ordering - so for example if a test
> feature could be utilised to make other/all later work better the common blocks should be passed back upto a planning/manager to consider a reshape etc. The
> Squad shall be a SCRUM like team of experts etc.

The pack() issue: the harness made a wrong section declaration from a one-line stub, then refused every reply against it until the run's call budget was gone
(fixed the same day; the point is that the work should have been kept and the fault recorded). Design (Opus):
[sessions/living-delivery.md](sessions/living-delivery.md) (detail), ordered and fitted to the one cycle by [sessions/unified-workflow.md](sessions/unified-workflow.md)
section 8 (phases U2, U5, U7).

## Who waives a fault: a model arbitrator, self-healing by default (owner, 2026-12-01)

> Who can waive a fault - the fault, where it is from a plan an agent planner made a mistake and worker cannot satisfy needs no user-validation to waive - We
> should have a model oversee as an arbitrator on the fault with the planning excerpt, and the issue as input - so that the workflow should be self healing by
> default. Where a heal is not viable and keeps reoccurring the arbitration could then escalate.

Design: [sessions/living-delivery.md](sessions/living-delivery.md) section 3.6; in the one cycle, [sessions/unified-workflow.md](sessions/unified-workflow.md)
sections 3.4 and 8.3 (escalation climbs the ownership tree; the proposed limits are its owner decision 3).

## Micro-delegation: hello world as the proving ground for splitting (owner, 2026-12-01)

> We could also consider that the Hello World sample could be panellised via micro-delegation of work. So for example one agent writes the `int main(){}` one
> writes the `str = "Hello World", one job writes the "return ..." etc. This is an extreme, fragmented, fast case of what actually occurs in a larger project -
> so getting the delegation/split/canvas workflow working at this fine/small case could infact be a valid proving ground. This would need introducting a
> lever/slider a system promp level for size-delegation. This would normally be auto-derived by a plan agent but the lever could be pushed for the test towards
> the point of considering delegation on a line-by-line basis, and in some places to parts of a line which is semantically the same just this actually could
> flag some early deficiencies.

The delegation lever is normally derived by the planner (hello world: justified serial) and pushed by hand for the proving test. Design:
[sessions/unified-workflow.md](sessions/unified-workflow.md) sections 7.2 and 14.2 (phase U6), detail in [sessions/living-delivery.md](sessions/living-delivery.md) section 9.

## Make it easy to switch between a hosted and a local engine (owner, 2026-12-01)

Today a switch means editing a long `--engine` line in an uncommitted run script, starting or stopping the bridge by hand, and remembering what leaves the
machine. Wanted: named engine profiles chosen with one word (a hosted-model bridge, a local server), each carrying its URL, model, context, slots and
whether prompts leave the machine; a preflight that checks the engine answers and says which one a run will use. With "Engine telemetry for any inference
option" below. Design: [sessions/unified-workflow.md](sessions/unified-workflow.md) sections 11.2 and 11.4 (groundwork GW1a, GW7d, GW8).

## The plan is larger than any one reply: division by skeleton, fold and split, held together by the architect (owner, 2026-12-01)

> Clarification - The output was limited to 7000 and then 3500 tokens. Is the harness trying to plan the entire project as a single document? The idea is to
> employ a delegation - for example via skeleton/fold/split workflows so that the entire plan can be much larger than each part. But the overseer/architect is
> responsible for ensuring the plan remains coherent throughout the project

**Today (verified in `src/planner.cpp`):** yes. One planner conversation writes one `plan.json` (every item, card and gate) plus the stubs, in one reply. A
repair turn sends the whole numbered `plan.json` back and takes edits to it. Nothing folds or splits the plan; skeleton, fold and split are used on code at
build time, and a division of an item happens only after failures. So the whole plan must fit one reply, here 7,000 tokens, then 3,500 for edits.

**What the clarification changes in [plan-decomposition.md](sessions/plan-decomposition.md):** it recommended division as a separate `blocks` process, off by default
(its owner decision 1). Division through skeleton, fold and split is instead how planning is meant to work; the monolith stays only as an A/B arm until the
comparison is made. And coherence is a standing duty of the overseer or architect for the whole project, not a consolidation at the end of planning: it owns
the skeleton, judges proposed interface changes, and re-checks the plan as work lands ([living-delivery.md](sessions/living-delivery.md) section 7, and 3.6 for
escalation). **Revised in [sessions/unified-workflow.md](sessions/unified-workflow.md)** (sections 3 and 7; the local run of the same day, its section 2,
shows the same one-reply plan and the run's 24,000 tokens never reaching the planner).

## One way of working for every discipline (owner, 2026-12-01)

> The sample delegation/split workflows should apply for all disciplines - so a coherant strategy should be found that works across
> planning,development,test,qa,architecture,design etc - they should share the thematic ways of working, its only the task at hand that differs.

So delegation by skeleton, fold and split is ONE mechanism for planning, architecture, design, development, test and QA; a discipline supplies only what
differs about its task. **Proposed here (for the owner to correct):** one cycle (skeleton, fold, split and delegate, compose, check, keep coherent), and for
each discipline four things: its artefact, how that folds into an outline, what its parts must agree on, and how one part and the whole are checked. The
delegation-grain lever, ownership, recorded deficiencies, the arbitrator and escalation are shared, not rebuilt per discipline. **Written:**
[sessions/unified-workflow.md](sessions/unified-workflow.md) section 3 (the cycle; section 3.8 per discipline and where "only the task differs" breaks).

## Project documentation states the goals, scope, method and workflows (owner, 2026-12-01)

> We shoudl also update the project documentation to instil the project goals/scope.methodology/workflows

Done the same day: [PROJECT.md](PROJECT.md), linked from the README, AGENTS.md and the standing rules. Keep it current as the unified workflow lands.

## Consolidate 2026-12-01's reviews into the canvas backbone plan (owner)

> Todays review tasks likely need to fit wihtin the canvas backbone integration plan - so note on the folow up to ensure the consolidation is made

**Done (2026-12-01):** [sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md) carries the consolidated order ("The consolidated order"; its
"Consolidation to make" is resolved), and the design is [sessions/unified-workflow.md](sessions/unified-workflow.md). Build from that order.

## Follow-up, potentially a major rework: the plan as a prose layer on the canvas, not fixed JSON (owner, 2026-12-01)

> The gap in the planning could be the json plan notation - this was prior to the Sub0Canvas backbone and ideally the planning is a prose/plan layer on the
> canvas instead of a fixed json. Ensure this is included on the follow up as its a potential major reworking that is needed.

**Part of the same follow-up** as the two entries on one way of working and on dividing the plan: settle this first in that design, because how a plan is
folded, split and kept coherent depends on what a plan is.
* **Today:** the plan is one `plan-2` JSON object (`include/sub0squad/plan.hpp`), included by 19 files under `src/` and `include/`; the planner, checks,
  executors, harnesses, replay and daemon read it. It was designed before Sub0Canvas became the backbone.
* **Seen in the first local run:** in the failed first attempt, replies were refused as incomplete JSON or an unclosed string, and edits were against line
  numbers of one laid-out JSON document. The stubs already had to leave the JSON as plain file blocks. That the JSON notation CAUSES the planning gap is the
  owner's hypothesis, not yet tested; the same attempt also hit the planner's own reply limits.
* **To settle (proposed questions):** which facts the machine still needs typed (items, owners, dependencies, gates, files) and whether they are read from
  the canvas layer's blocks, anchors and links rather than written by the model as JSON; how the layer folds and splits; how the architect keeps it
  coherent; what Sub0Canvas must provide (changes are made there first); and an A/B against the JSON plan on the same seeds. No legacy: once the layer wins,
  the JSON form is removed.
* **Related:** [sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md); [sessions/living-delivery.md](sessions/living-delivery.md)
  section 6 (canvas layers); plan-decomposition's optional model-written `plan-3` JSON facts are superseded if this is taken.
* **Designed:** [sessions/unified-workflow.md](sessions/unified-workflow.md) section 5 (plan documents with one-line fact lines, a deterministic projector to the
  typed facts, section edits by heading id, migration and what is deleted; phase U3) and section 13 (the Sub0Canvas gaps, CG1 to CG5).

## Planning adds detail by dividing the work (owner, 2026-12-01)

With the parallelism theme. A planner turn of the 2026-12-01 browser OS run was sent back with "the plan is 16437 bytes; keep it under 16000 (short cards,
one-line examples, no filler)". The limit is meant to make the planner split the work, but as worded it asks for less text: it is unclear whether the next turn
divided anything or only abbreviated and lost detail. **Goal:** more detail through modularisation, delegation and division: an architectural plan divided into
many small work plans, each with MORE detail, owned by focused experts who collaborate.
* No hard-coded numeric boundaries. A per-plan size, as a token count, is a configurable lever that REQUESTS a division or modularity pass.
* An A/B shootout of planning shapes: one monolith, parallel plans, and architectural blocks (a precursor to reason over, not necessarily parallel).
* The harness's division workflows must raise the overall level of detail. Token count can reward repetition, so a codified harness consolidates all the
  plans, removes duplication and infers how much of the detail is new.

Design (Opus): [sessions/plan-decomposition.md](sessions/plan-decomposition.md) (evidence, the limits inventory, the consolidation harness, the shootout arms);
the lever and the order: [sessions/unified-workflow.md](sessions/unified-workflow.md) sections 7 and 14.

**Related, seen the same day:** the first OS plan had no item writing the page, and the planner believed it had one slot because only llama-server reports
slots, then spent every turn on an unreachable speedup bar. Both fixed (the bar is now at most 0.75 per slot, none on one slot). Whether 2.0 is the right bar
is open. **The item limit is removed** (owner, the same day: more division is wanted): the 8-item check, the 32-item and 8-stub limits in validation, and the
prompt's "at most 8", "more than 6 is cut off" and "few items".

## The web harness and a large web request (seen 2026-12-01, a hosted model)

The harness could build only its own calculator. Fixed that day, each with a test: the integrator's serve check named the calculator's modules; every web
workspace held the calculator's stubs and a fake DOM that knew its three fields (now a generic one, and the calculator's stubs are its blueprint's); a request
that only MENTIONED a calculator got the calculator blueprint; a non-ASCII request was refused on Windows; a web plan could have no item writing the page; a
one-line stub became the section declaration `export function pack() { return ''; } {`, which no reply could repair. **Open:**
* The browser OS request has not produced a deliverable yet. Re-run it (the owner asks for each hosted run).
* A single-file deliverable: modules pass their gates and nothing inlines them. Designed as a projection of the canvas with a source map, not a planning rule
  ([sessions/unified-workflow.md](sessions/unified-workflow.md) section 4; groundwork GW14).
* **The plan size limit is removed** (the owner saw it): the fourth OS run's 8 planner turns were all refused for that one problem. The plan shrank from
  20,504 to 19,026 bytes over turns 2 to 4, partly by deleting lines, then came back essentially unchanged until the turns ran out. The planner prompt still
  names reply and card sizes; a token lever that asks for DIVISION is [sessions/plan-decomposition.md](sessions/plan-decomposition.md).

## Engine telemetry for any inference option (owner, 2026-12-01)

The portal's Engines panel must be extensible: it reports llama-server only, and many inference options are to be considered. **Today** it is llama.cpp
throughout: `src/portal_sampler.cpp` reads `/slots`, `/props` and `/v1/models`; the snapshot it publishes is built from slots; `web/portal.js` draws a slot table
and says "No llama-server found yet"; `engineSlots` (`engine.hpp`, used to size a plan) reads `/slots` too. Any other engine answers HTTP 404 and shows as
"unreachable" although it is serving (the hosted-model bridge on 2026-12-01).

**Proposed shape** (for review, not yet decided):
* **One neutral snapshot, every part optional:** the adapter's name, health, model identity, requests running and waiting, capacity, token rates, units of
  concurrency (llama.cpp's slots are one kind), cost and call limits, and **whether prompts leave the machine**. The panel draws what is reported and says
  "not reported" for the rest; it never shows a zero for an unknown.
* **A floor that needs no server API:** the squad's own client sees every request, so health, requests in flight, token rates and time to first token can be
  measured for any OpenAI-compatible engine. An engine with no adapter shows these instead of "unreachable".
* **Adapters add what only the server knows**, behind one interface (probe, sample, capacity), chosen by a profile key such as `telemetry=` with a probe as the
  default. Not `kind=`: that key says who starts the server. llama.cpp is the first adapter, moved as it is.
* **The same adapter answers capacity** ("Engine capacity discovery" below), so planning and the portal cannot disagree.
* **The off-machine fact feeds the ledger**, which today calls any loopback engine `local` and prints "nothing was sent anywhere".
* **Candidates** (what each one exposes is to be verified before it is relied on): vLLM, SGLang, TGI (metrics endpoints), Ollama, LM Studio, MLX servers, NPU
  servers, and hosted APIs or bridges (no server telemetry: the floor, plus cost and limits).
* **Where it lives:** engine supervision moved to Sub0LlmEngine; keep the interface free of portal types so it can follow.

**Order:** (1) the snapshot, the floor and the llama.cpp adapter, tested against recorded replies with no engine; (2) ONE second real adapter, for the engine the
owner means to run next, which is the test of the interface; (3) others when wanted. In the one plan: [sessions/unified-workflow.md](sessions/unified-workflow.md)
section 11.3, phase U1, groundwork GW9.

## The canvas as the one working surface: file, view, line, block and folder are abstractions (owner, 2026-12-01, critical)

> Also for the perspective of the Sub0Canvas a 'file' is less rigid, as the 'single html file' rule on the existing plan doesn't fit without proper
> Sub0Canvas concepts applied - this is a critical aspect that a file/view/line/block/folder are abstract so it should be possible to have the squad stick to
> working in a unified file manner - it becomes a harness detail abstraction etc. There will liekly be requiremnts and work to be delegated to improve the
> sub0canvas as/if gaps are identified. This may also need extension to consider canvas temporary and self-cleanup for working documents, temporary notes and
> so forth which could be needed for tracking work progress. The portal currently embeds an old concept of the canvas viewer - the canvas project has its own -
> we should use and extend as needed as to unify the apporahc.

Design: [sessions/unified-workflow.md](sessions/unified-workflow.md) section 4 (workers address blocks; a deliverable such as one HTML file is a projection with a
source map, so faults land on blocks; the per-file assumptions and what replaces each), section 9 (temporary scopes and cleanup), section 12.1 (the portal uses
Sub0Canvas's viewer; its own is deleted) and section 13 (the Sub0Canvas work packages CG1 to CG11, each sized for a delegated worker).

## Integration and QA oversight on the work graph (owner, 2026-12-01, a later follow-up)

> For a later follow up - I should note that the current daemon planned work splits out to work packages but the work graph has no integrator/qa oversight
> visible on the graph. If such an item was planned is unclear.

Answered from source in [sessions/unified-workflow.md](sessions/unified-workflow.md) section 12.2: `planned` has no QA step (only `reviewed@1` adds a rule-based
review), its integration is a stage job the graph does not draw, and no coherence owner exists; in the unified workflow the graph is drawn from the orchestration
layer, with the architect, each composition check and the QA parts as nodes (phase U5).

## Every activity canvas-visible: control, test and bench layers (owner, 2026-12-01, for the full backbone)

> For the full canvas backbone we should add that we shall need to test that every activity is canvas-visible, be it intermediate think, problem resolution
> etc - current canvas view some work is not visible as it sits outside a node/canvas so we should ensure that there is a hollistic code cleanup and control,
> test, bench layers.

Design: [sessions/unified-workflow.md](sessions/unified-workflow.md) section 12.3 (what sits outside a canvas today, the three layers, a coverage test that fails on
any model call, journal record or job no canvas node reaches, the side files removed, size and retention of thinking); backbone phase 5; groundwork GW16.

## Engine capacity discovery

The server's reported slot count is not yet consistently received by planning and workflow leases. See the
[capacity discovery brief](sessions/engine-capacity-discovery.md); until then set the engine profile's `slots` to the actual server capacity.

## Now: the proving ladder and reasoned workflow decisions (owner, 2026-11-23)

**The ladder.** "Write a hello world app in C++" is the lowest bar: one request through the planned process (planner, tester, developer, integration),
before the calculator. The calculator (T0 then T1) must be achievable before any long computation goes into larger projects; a more complex scenario
is designed but not run until then. The first hello-world run (2026-11-23, `D:\tmp\.local\state\sub0squad`) failed every attempt of its one tester
item: the C++ harness's CMakeLists declared a `calc` library from every `src/*.cpp` except `main.cpp`, and an app-only project has none ("No SOURCES
given to target: calc"). Fixed in `src/cpp_templates.cpp` (an INTERFACE library when there are no library sources; checked by hand on that run's
workspace). An app-only workspace is now configured and built by `test_platforms` (2026-12-02). TO DO: the hello-world request run end to end and graded; it becomes the first rung of the
tier runner (a request-level tier below T1).

**Seen on the 2026-12-01 smoke** (Claude Haiku 5.5 through the engine bridge; the request passed, which says nothing about a local model, so the rung above
stays open):
* The planner took 8 of the run's 13 calls on the speedup bar and still ended at 1.00x against 2.00x. On the way it split hello world into more items; the
  accepted plan also asks for a named greeting and a usage error that the request did not.
* The report and the integrator tell a hello world's reader to run `build/calc_cli '2^3^2'` (`src/harness_cpp.cpp`).
* The ledger counts any loopback engine as `local` and prints "nothing was sent anywhere". Behind the bridge both are false: an engine needs to say whether it
  sends prompts off the machine.

**A reasoning or evidence step in each workflow decision, not a hard limit.** Fixed thresholds stand in for judgement in several places: the planned
process's `--min-speedup 2.0` (`registry/processes/planned@1.json`) sent the 2026-11-20 calculator planner round 8 turns chasing parallelism it never
reached (1.31x, `barMet: false`), and the same bar would push a hello world into parallel items it is too small for. Each such decision (split or not,
how many items, parallel or serial, a retry or a different approach, accept or ask for more) should be made by a step that states its evidence (the
plan's size, the lint's slot fill, the history of attempts) and its reasoning, recorded with the decision; a threshold becomes an input to it, not the
verdict. First cases: the speedup bar (a small project may stay serial, with the reason recorded), the near-pass repair, the attempt limits.

**A test plan before tests, and area plans as living documents.** In the 2026-11-20 calculator run (`out/runs/calculator-e2e-20261120-161815`) the
CLI tester's file was accepted with 3 tests and nothing ever asked whether more were needed (16 tests in all). The tester should first write a test
plan (what the contract promises, the cases and edges that cover it, what is out of scope), which is reviewed against the contract and then drives
the tests; coverage is judged against the plan, not a count. Plans per area (code, tests, interfaces, and others the agents raise) are documents that
live with the project and are revised as work lands or a gap is found: an agent that finds a gap raises it against the plan, and a later pass (or the
integrator) checks the plan is met before the project is accepted. Design to build on: the layered document and the canvas (plans as canvas
documents with revisions), the CONCERN channel (raising a gap), the planner's contract sections.

## Now: the sandbox request is "scientific" (owner, 2026-11-16: it had slipped)

The sample project is a SCIENTIFIC calculator (web first: "write a scientific calculator as a web page"). The clean-slate C++ runs used `write a calculator
in C++` and so built a four-function calculator: every result so far proves the machinery, not the scientific project. Done: `scripts/campaign.py`,
[CLEAN_SLATE.md](CLEAN_SLATE.md) and [RESUME.md](RESUME.md) say `scientific`; `validation/grade_blackbox.py --scientific` adds twelve cases (sqrt, powers,
sin, cos, tan, inverses, log) and fails the plain calculator 0 of 12. TASKS: run the scientific request through the planner and the squad (nested trig
expectations: the tester's wrong-literal failure at its hardest, which is also what E1 tests); make the planner raise ONE scope clarification for a broad
product word ("basic arithmetic only, or scientific functions, and degrees or radians?") through the inbox that already asks for the platform; decide
whether degrees mode is part of "scientific" or an owner answer. Runs wait for the llama.cpp configuration work in its own session.

The next [clean-slate calculator receiving case](CLEAN_SLATE.md#end-to-end-receiving-case-for-the-scientific-calculator) exercises planner, tester, developer and integration handoffs. [Issue #7](https://github.com/CraigHutchinson/Sub0Squad/issues/7)

## Now: the experiment queue

[Canvas reasoning workflow](sessions/canvas-reasoning-workflow.md) carries the next Tier 0 experiments for structured alternatives, model sampling and scratch edits.

Backlog [workflow extension seams](sessions/canvas-reasoning-workflow.md#workflow-extension-seams) for run-scoped providers, named prompt insertion points, and traceable capability changes. [Issue #3](https://github.com/CraigHutchinson/Sub0Squad/issues/3)

Backlog [prompt restatement during reasoning](sessions/canvas-reasoning-workflow.md#prompt-restatement-during-reasoning) as a signal for paired wording and placement experiments. [Issue #4](https://github.com/CraigHutchinson/Sub0Squad/issues/4)

Backlog [a manager-led second isolated attempt](sessions/canvas-reasoning-workflow.md#manager-led-second-isolated-attempt) for production jobs that cycle without progress, with a verified fork of the original Canvas viewpoint. [Issue #2](https://github.com/CraigHutchinson/Sub0Squad/issues/2)

Backlog [staged unary-minus proving grounds](sessions/canvas-reasoning-workflow.md#staged-unary-minus-proving-grounds) to isolate source-view, diagnostic, and replan limitations. [Issue #6](https://github.com/CraigHutchinson/Sub0Squad/issues/6)

The queue, with hypotheses, arms, measures and commands, is [EXPERIMENTS.md](EXPERIMENTS.md) section 8. In order:

1. **E1, the specialist stance and the contest channel.** Built 2026-11-16 (`--stance specialist`, the CONCERN block, `replay --accepted`, stance in
   `scenario run` and `scenario compare`). To do: the replay on seed 1000 with the known-wrong tests, then the paired replays and a campaign pair
   ([EXPERIMENTS.md](EXPERIMENTS.md) section 9). Needs the owner's engine.
   **The planner arm is the owner's wording A/B** (2026-11-16): the planner's line "The workers are small local models: each sees ONLY its own work card, so
   every card must be exact and short" (A, today) against B "Each worker operates as a dedicated specialist executing a single, self-contained work card; make
   every card atomic, precise, and fully self-sufficient", C "Workers execute in strict isolation with visibility limited to their assigned card, so scope each
   card to a distinct, self-contained unit of work with exact specifications", D "Treat each worker as a focused specialist working in isolation on a single
   assignment: define every work card with surgical precision and zero reliance on outside context", E "Workers are isolated specialists that see only their
   assigned card; make every card self-contained, atomic, and exact". Prompts as DATA (a registry of named variants a stage reads, so a variant is not a
   rebuild; `--stance` is the first such switch); same seeds and engine per variant, at least 10 seeds each; measure valid-plan rate and turns to valid, reply
   tokens, items per plan and slot fill, cards passing the plan checks first time, and for workers attempts to accepted. Hypotheses, not assumptions: "atomic"
   may raise the item count (good for slots, bad for reply size); dropping "short" may lengthen replies and cause cut-offs; "isolated specialists" may change how
   much the model invents beyond the card. The same applies to the over-allocation paragraph, the examples rule, the edit syntax and the repair messages.
2. **E2, the window plan.** Read the KV cost per token from the engine's start log; decide fewer larger slots for planning, a larger total, or a window per role
   ([CLEAN_SLATE.md](CLEAN_SLATE.md) section 6.1). Every role reads its window from the profile.
3. **E3, `plan-lint` into the planner's repair turn** and the slot goal in its prompt ([CLEAN_SLATE.md](CLEAN_SLATE.md) section 6.2).
4. **E4 and E5, the plan format.** Measure the format-only failure share on the planner records; then a prose plan with per-item format calls in parallel against
   the single reply; then a grammar or schema for the format step only; then a schema-guided tolerant parser in place of one mend per slip
   ([CLEAN_SLATE.md](CLEAN_SLATE.md) section 8). The grammar needs the owner's yes.
5. **E6, slot save and restore** (`--slot-save-path`, `/slots/{id}?action=save|restore`): check it on our build, then time the prefill saved and the disk and
   memory cost per slot.
6. **E7 to E10**: the executor comparison (decides the default executor), the decode curve against concurrency, a spec-check first turn, the clean-slate
   campaign of 20 seeds (the number the project is judged by).

## Next: what the experiments need

**Layered document** ([LAYERED_DOCUMENT.md](LAYERED_DOCUMENT.md); slice 2 done 2026-11-18, brief closed and retired ([ARCHIVE.md](ARCHIVE.md)))
- Measure the layer where it acts: off against adaptive on bugs-10 and other clipped cases, 10 runs per arm; inline detail against the summary alone
  (`SUB0SQUAD_ISSUE_INLINE=0` against 3). A pull request here with no library change.
- The backbone, sources (git, GitHub) and scale work is planned and briefed in Sub0Canvas (`docs/BACKLOG.md`, `docs/sessions/`). Each of its steps that
  changes what the squad sees reaches this repository's next build from Sub0Canvas `main` (Sub0Canvas `docs/INTEGRATION.md`); review and measure those
  here. The migration plan, with its phases, the next step's exact changes here and the evidence each needs: [sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md).

**Measurement** ([METRICS.md](METRICS.md))
- Accounting that reconciles with the engine (a blocker for every efficiency figure): the ledger records a fraction of a forked run's tokens (1.4k, 38k and 40k
  against 397k, 221k and 273k in the fork attempts' own records, runs v9 to v11). Per-session usage records with a `purpose`, a reconciliation check against the
  engine's counters, `--metrics` on the engine start line.
- Engine ticks as the load-independent clock; a scorecard per run (`sub0squad metrics WORKFLOW`, `metrics.json` in the archive, a portal panel), `metrics backfill`
  for archived runs, `metrics compare` with intervals and a regression gate in `block run`.
- Concern counts (raised, by kind, by role) in the campaign report and in `scenario run` results.

**The contest channel, after E1** ([PROMPTS.md](PROMPTS.md) section 4, [CONTEXT_AND_PLANNING.md](CONTEXT_AND_PLANNING.md) section 5)
- Route a concern to the owner of what it questions (tester, planner, keeper); a rule-based keeper first (accept, modify, reject with a reason); the answer delivered
  back to the worker. Agents raising requests through the inbox instead of guessing.
- The specialist wording for the architect (`decompose`, `rearchitect`) and the fork primer.

**Clean slate** ([CLEAN_SLATE.md](CLEAN_SLATE.md))
- Plan review: a distinct role checking contracts against their examples, argument order on test cards, a division finer than the budget, items with no acceptance;
  findings go to the planner as concerns.
- Expectation QA as an explicit gate step: tests against the contract's worked examples and a second independent reading, `ok` or `suspect: <line, why>`; a suspect
  routes to the owner of the expectation, never to the developer's retry loop.
- Planning in phases: design (rare, wide window) and execution-wave planning (frequent) as a looping stage list; `WorkItem::stage` and `Plan::extended` so a stage
  can create items ([PROCESS_DESIGN.md](PROCESS_DESIGN.md) section 13, limits).
- The campaign driver with no blueprint by default, the grader after every run, report columns for plan validity, repairs, review findings and reference verdicts.

**Portal: show the planning layers** (owner, 2026-11-16)
- A planning node ahead of the items (later the layers of [CLEAN_SLATE.md](CLEAN_SLATE.md) section 8: plan prose, plan form, work prose, work source), with
  state, turns and a transcript: `planner/live.txt`, `planner/prose.md`, `planner/turn-N.txt`, `planner/conversation.md`.
- Per planner turn: the problems raised, the mends applied (`mendPlan`, `repairJson`: today only on stderr, so also into `planner.json`), edit or whole plan, the
  document as it stood (`planner/doc/turn-N/`) and the diff between turns.
- The plan-lint scalars beside the plan; dispute edges (`reviseTests`), the gate exit class and the one-failing-test rung in the decision log view.
- The supplied-plan path (`plan.supplied`) and the planner's retries as separate nodes; model-built versus mechanically mended work; the grader's verdict beside
  a finished run. Concerns (the stance experiment) as a node badge.
- Done 2026-11-16, first slice: a Planning card (`#planning` in `web/portal.html`, `renderPlanning` in `web/portal.js`): request, plan prose, plan form
  (turns, conversation, live watch), plan, items; a row per planner turn; the mechanical mends; the plan-lint text; the re-runs. `planner.json` records
  `kinds`, `mends`, `prose`, `slots` and, for a supplied plan, `supplied`; `?wf=ID` shows an earlier workflow. Covered by `tests/portal_page_test.js`.
- Done 2026-11-16, second slice: planning is a node in the work graph (`planningItem`, `withPlanning` in `web/portal.js`), the root every item without a
  dependency waits on; clicking it opens the planning card. Not yet: the dispute edges and gate classes in the decision view, the model-built versus
  mended marker, the grade beside a finished run, a workflow selector in the page.

**Healing and repair** ([PROCESS_DESIGN.md](PROCESS_DESIGN.md) section 14, [INTERVENTIONS.md](INTERVENTIONS.md))
- Route a failing test whose exception message names one function to that section, with the assertion quoted (row 64 a).
- A mend per mechanical catalogue row (10, 12, 25); `process mends` to list the table; the portal's `healed` badge; a command to install a per-workflow mends table;
  end-to-end tests for Python `add-section` and `helper-never-defined` and for the put-back of removed sections.
- Repair by edits for developer and tester repairs outside the canvas executor; proving-ground cases for resuming an interrupted item from its persisted document.
- Idea, not adopted (2026-11-16): when ONE test fails and a repair left the developer's files unchanged, send that test back to its tester before the `think`
  rung (the wrong-literal case in w-000013 and w-000020 cost an extra attempt). With no oracle a right and a wrong test look alike, and `test_nearpass` pins the
  current order; the cheaper discriminator is expectation QA's independent check of the literal (or a worker's CONCERN under the specialist stance).
- Open catalogue rows: 19 (a lease class so structural jobs are not queued behind workers), 22 (a deterministic clock for the shed watcher), 25/26, 58 (the
  `test_shim` flake, not reproduced).

**Scenarios and blocks** ([SCENARIOS.md](SCENARIOS.md), [BLOCK_PROVING_GROUNDS.md](BLOCK_PROVING_GROUNDS.md))
- The remaining scenarios: interface gap, decompose, reviseTests, read-then-edit, integrate. The sandbox has a separate live length-continuation diagnostic on the unmodified `fix-op` plan ([runner and evidence](T0_ITERATIVE_SANDBOX.md#dedicated-reply-continuation)).
- Blocks 7 to 10: section integration seams, division, golden decision logs, process as data as a block.
- The fork executor inside a workflow through the daemon (`llm-fork --agent-exit 1` as the agent job) has no test.

**Tier 0 proving for the design-first parts** (owner, 2026-12-02: "mark follow up for T0 gate proving tests for the new aspects"). All of these are proven only
by model-free tests, and none has a T0 case. Each needs a seeded case with an independently checkable outcome, run beside the current gate, which stays frozen
until a case is calibrated and promoted:
- [ ] a worker edits its own region in the whole file, folded elsewhere, and reads common code it needs from another region;
- [ ] a write outside the region is refused and the worker recovers (a note or a proposal, not a retry loop);
- [ ] two workers write one file side by side with nothing lost (needs M1);
- [ ] a test failure reaches the region that owns the function (needs M1);
- [ ] the designer divides a request: core first, no name offered twice, both games divided (`--core`, `--directives`);
- [ ] a developer cannot drop an accepted test without a decision (`--ratchet`).

**Tier 0 layers** ([T0_LAYERS.md](T0_LAYERS.md), design 2026-11-18: the T0 cases as a tree, quick / release / dig-down modes)
- The tree report, shadow tier sets and scoped runner are implemented. The three new composites passed model-free seed and positive controls. Run their live calibration before deciding whether to promote them or change `GATE`. [Migration](T0_LAYERS.md#5-migration-with-no-behaviour-change-until-switched).
- A failing composite reported as blocked by its failing requirements, not as a failure of its own (2026-11-18: wrong-approach fails while write-engine
  and replace-function fail on their own; `gate_t0.py` does not read `REQUIRES` yet).
- Calibrate optimizer, QA, DRY and best-practice exercises with independently checkable outcomes. Include named numerical limits and comments
  that explain invariants needed in folded source. Keep the current gate frozen while testing these criteria. [T0 layers](T0_LAYERS.md#25-optimizer-qa-and-dry-exercises).
  The Sub0Canvas prose verification brief covers revision-bound evidence, author and QA acknowledgment, and a scoped code-and-comments view.
- Half-written follow-up, parked until incomplete source blocks a later workflow. Some appends close the current function and leave required declarations or the public entry point missing. Cascade diagnostics can then send the worker back into the correct prefix. Try a hint that derives a short list of unresolved names and missing public definitions from the compiler diagnostics, header and visible contract. Keep the fixture, output scope and gate fixed, and leave the missing implementation to the worker. [T0 evidence](BLOCK_PROVING_GROUNDS.md).
- The near-pass repair attempt goes past `--max-local` in the t0 process: decide whether tier 0 keeps it.
- Token usage as a gate measure, T0 and up (owner, 2026-11-18): an expected budget per case, and the usage broken down by area, so a workflow that
  passes by going round the harness (rework, rereads, rewrites, restarts) shows up even when the tests pass. What exists: agent.json `tokensIn` and
  `tokensOut` per attempt, gate.md's out tokens per case, and the ledger's estimates (`tokens.work`, accepted against rework tokens, prompt overhead,
  harness bytes; `project status`). To build:
  - **Areas** (per turn, summed per attempt, case and run). Workflow and process: planning, rearchitect and card rewrites, attempts after the first,
    manager strategies. Harness, the prompt: system and card, the canvas view, verdicts and gate output, read answers, carried reads and reasoning,
    the issue layer, prefill and continuation context. Model, the output: the accepted deliverable, thinking (kept, and stopped or carried), replies
    stopped while streaming (wasted), continuations, rework (edits later undone, replaced or reverted), and read-only turns. Most of this is known at the
    point of sending (the message parts are built separately) and of the reply (the stream guard and the verdicts): record it as it happens, in
    agent.json, not estimated after.
  - **Expected usage per case**, worked out, not fitted: the reference solution's size in tokens (what an ideal worker writes), the prompt of an ideal
    path (system, card, the view at the case's file size, one verdict per turn) times the turns that path takes (a one-line fix: 1; skeleton: one per
    method), plus allowances for thinking. In make_t0.py beside each case (`expect`), derived from the case's own files where it can be.
  - **Watermarks**: a warning flag in gate.md when a run passes at more than k times its expected usage (k about 3 to start), or when one area's
    share is out of line (rework or wasted output over half of the output, reads over a set count): the case passed but the path was not the expected
    one. A warning first; a gate failure only once the expectations are calibrated over a few gates. The same flags for T1 and T2 runs (their plan has
    the same expected budget, built from its items).
- The [portal work overview](PORTAL_WORK_OVERVIEW.md) now shows registered homes, backlog and staged items, gate and scenario reports, and sandbox campaigns. Verify the received view under real live load and on Linux before selecting further indexing or layout work.
- Context compaction for continuations (owner, 2026-11-18). A cut-off reply is now continued as itself (the canvas sends its text, cut to the last complete
  line, back as the assistant's unfinished message: a prefill, measured on the 35B to continue cleanly at a line or word boundary and to stop at once mid-token).
  It needs the prompt, the partial and the reply's budget to fit the context, and falls back to the tail prompt when they do not (`prefilled` against `continued`
  in agent.json says how often). Compaction keeps it on the prefill path: fold the canvas view of a file the reply is replacing whole (FILE over a stub, or after a
  restructure), drop the issue and stance sections on a continuation turn, and size the reply budget to what is left. Measure first: how often the fallback is taken.
- Loops (owner, 2026-11-18; built in one reply, multi-turn left for real evidence). Code repeats itself by design, so there is no repetition penalty, DRY
  sampler or chunk hash on it: Gemini CLI's loop service turns its content check off inside code blocks for that reason, and keeps tool-call repeats and
  an LLM check for the rest. Within one reply a loop is caught after the fact (`detectRunaway`: verbatim whole lines only, at counts hand-written code does not
  reach: one line 10 times, a short cycle 5 times, a block of 7 to 80 lines 3 times, the same definition head a third time in one FILE), then rolled back to
  where the loop began (its first copy kept) and continued after an interception that names what repeated, says what is written once is done, and asks for a
  different angle. A second loop in a row starts afresh, unrolled (Gemini recovers once with feedback, then stops). Open: loops ACROSS turns (the same edit
  re-sent, the same SEARCH failing, A→B→A edits; OpenHands flags four identical action/observation pairs or three identical errors). Today's partial cover
  is the no-progress escalation (2 tested revisions without progress allow a restructure) and the restate guard. Deep-dive once a real run shows it: compare
  each transaction with the last few (the same edit bodies, the same canvas hash after applying), then roll the conversation back to before the repeat and
  intercept, as within a reply. Also when a case shows it (owner, 2026-11-18): an escalation ladder past the interception and retry, a penalty added
  dynamically but only over the scope of the loop (its repeated lines or block, e.g. a logit bias or DRY limited to those tokens), never globally: in normal
  turns the model is free to make its own judgement.
- Loops in the thinking (owner, 2026-11-18). Built: the reasoning stream is judged by the same verbatim rules (every 400 characters); a loop stops it where
  the loop began, the rest is carried named as a loop, and the next turn decides with thinking off: the ladder's "summarise and change strategy, fresh
  decoding state" step, without a penalty. Not built, for when a run shows loops it misses or a second loop after the decide turn:
  - Semantic loops (the same idea reworded): verbatim lines miss them. Cheap signals first: similarity of recent reasoning paragraphs (word shingles),
    no new identifiers or line numbers named for N paragraphs. Candidate-set recurrence (the same top-k next tokens repeating, reported to catch loops
    earlier than text) needs per-token `n_probs` from llama.cpp's stream, a cost on every token: measure it before adopting.
  - A scoped, adaptive penalty (nudge, then escape): llama.cpp takes `repeat_penalty` with a recency window `repeat_last_n`, `presence_penalty`,
    `frequency_penalty`, DRY (`dry_multiplier`, `dry_allowed_length`, `dry_penalty_last_n` as its window, `dry_sequence_breakers`) and `logit_bias`, all per
    request, but for the whole request: there is no switch between reasoning and answer within one. So a penalty scoped to thinking needs a turn that
    only thinks (continue the reasoning, then answer in a separate turn with no penalty): the decide-turn split already exists. The experiment: four arms
    (none / fixed scoped / adaptive scoped / summarise-and-restart) on real loops AND on repetition-heavy work (proofs, table-driven tests), scored on
    correctness, tokens and premature stops.
- New leaves, none built yet (evidence: `out/runs/t0-101e19c/gate.md` and `out/runs/wa-scope-v1..v4-partial`):
  - Continuation seams on a long FILE with recorded replies (model-free replay of cut-off replies through `joinContinuation` and the line-boundary resume: lost
    spaces, stray fences, SEARCH/REPLACE of the tail, file restarts). Parent: write-engine.
  - Continuation re-emits functions already written (redefinition): a replayed continuation that repeats a finished function must not leave two copies. Parents:
    write-engine, skeleton.
  - Scope-stop compliance: under an edits-first scope the model must stop when told it is rewriting; `refused` 7 to 11 a run in wa-scope-v2. Parent: replace-function.
  - Escalation trigger: restructure allowed after 2 tested revisions without progress or 2 replies stopped for growing into a rewrite (replay of `turn_control`).
    Parent: replace-function.
  - Skeleton decomposition: skeleton-fill (one stub method), skeleton-expr (the expression layer: expr, term, unary), skeleton-primary (number, name, call);
    skeleton passed 1 of 3 with 80 turns and 48k tokens. Parent: skeleton.
  - Thinking-stop behaviour in attempts after a card rewrite: wa-scope-v3 runs ended with 25 to 60 reply tokens, 17 to 18 aborted turns and 3 thinking stops. Parent:
    replace-function (a replay of attempts 2 and later).
  - A grammar-precedence leaf: only `unary_minus_binds_looser_than_power` (`-2^2` is -4), the test that recurs in the failed rewrites. Parent: replace-function.
- From the tier 1 smoke (b155485, forced past an incomplete gate, `out/runs/t1/qwen35-20261118-150840`): 10 of 22 tests failing after attempt 1, unchanged
  through attempts 2 to 5. Two defects in one 447-line calc.cpp: `peek()` returns a character only for OP tokens while `(` `)` `,` are their own token types
  (every function call and parenthesis fails), and `^` is tokenized but has no grammar level. What T0 does not test, as leaves:
  - **fix-folded** (the main gap): a defect inside a function the view folds (a file of about 450 lines at ctx 16384; every T0 file is shown whole). T1
    showed: the same READ ranges asked turn after turn and attempt after attempt (31-102 and 135-364, at least 6 times), reads used up and turns spent on
    refusals, a SYMBOL edit whose SEARCH copied the fold marker (`... (72 lines folded: 31-102; tokenize)`), an empty SYMBOL edit, a long-search stop.
  - **fix-contract**: two functions that disagree on a representation (a token kind against a character); either side may be fixed, the tests name neither.
  - Harness, not a case: a READ of lines already answered in this attempt is the multi-turn loop of the Loops entry (only the latest answer stays in
    view, so the worker reads again). Built (2026-11-18): what was read stays open in the view (it joins the view's focus); where the window has no room
    (ctx 6144) it is answered again from the file as it stands, above a view folded further; a repeat on an unchanged revision is named as one.
    Open (owner, 2026-11-18, just noted): should the repeated-read guard have a forced override, a way for the worker to insist it needs those lines
    again (e.g. a `FORCE` on the READ, answered without the note)? Today a repeat is still answered and only counts against the read allowance.
- Fold markers that carry a status (owner, 2026-11-18; A/B, to iterate): `... (16 lines folded: 37-52; term)` could also say what the worker knows of it,
  e.g. `unchanged since you read it (turn 2)`, `changed since you read it`, `not read`, `stub` / `no content` (a body that only raises or returns a
  neutral value). Measured as an arm against today's markers on fix-folded and the T1 plan: reads per attempt, repeated reads, turns, pass rate. The
  markers are rendered by Sub0Canvas (`foldedView`), so the status needs a per-region annotation passed in (by name or line range).
- Measure what folding saves (owner, 2026-11-18): the trade is not free. A fold marker costs a line, and a read costs a turn plus the answer; folding a
  three-line body saves little, and folding a body the worker then reads costs more than showing it. Per run: the view's characters folded against
  whole, prompt tokens per turn, reads and repeated reads, and the share of folded regions later read. Then tune the fold threshold (today a body of two
  lines or more folds) and try folding only what is far from the focus. A model-free first pass: render the T1 calc.cpp at ctx 6144 / 8192 / 16384 and
  count the characters each view and each read answer takes.
  - Length is not the measure; what the extra code is, is. Analysed 2026-11-18 (T0 write-engine run 1, attempt 1, `canvas/src_calc.cpp.r2` against the reference
    `validation/reference/calculator-cpp/src/calc.cpp`): the 587-line file was two engines (a class parser cut at line 328, then a continuation that wrote a second,
    free-function engine instead of finishing it: a seam, fixed by the new-block join). Part 1 alone: 2 661 code tokens, cut before pow/min/max and `evaluate`, against
    1 759 for the complete reference (about 1.7 times when finished; lines exaggerate it, 2 times, through formatting). The extra was not added expertise: the same
    feature set and checks as the reference, and no more; per-function copies of the arity check and the degree conversion (20 copies against one shared check and
    `toRad`/`fromRad`); dead code (an unused `Token` struct, an unused `get()`, `parse_primary` defined and never called); 14 lines of precedence reasoning left in
    comments; a hand-written number lexer four times the reference's `strtod`, with a defect (`std::stod` throws `std::out_of_range`, not `std::runtime_error`, on
    `1e999`); and a grammar that cannot work (`parse_unary` and `parse_power` call each other with no way down to a number: endless recursion), less specific error
    messages ("wrong argument count" against "sin takes one argument"). So the fix is quality, not brevity: tell the worker its reply limit and ask for one place per
    rule, no dead code, no reasoning in comments (done in the canvas turn tail, 2026-11-18); and measure it in quality_t0: repeated blocks, unreferenced functions and
    types, comment-reasoning lines, code tokens against the reference, never a line count alone. Parents: write-engine (where it shows), write-function (cross-cutting).
  - fix-missing-check, 19 turns and 0 of 3 first attempts for one missing check (against 3 turns for the other single edits), and bugs-3 at 1.29 defects a turn against 3.0
    for bugs-6: a leaf that separates "does not know where to add" from "adds it wrongly". Parents: fix-missing-check, bugs-3.
  - write-file, 1 of 3 first attempts and 22 turns for a 43-line app: a smaller leaf (argument parsing only) to tell the file length from the content. Parent: write-file.
- Gate judging from run data the summary rows hold but the gate ignores: attempts to pass (wrong-approach passed on its 5th attempt), aborted turns and thinking stops;
  the WEAK state of T0_LAYERS.md section 3.2.

**Getting started and run hygiene**
- `project submit --task calculator-cpp` should consult the harness registry (`harnessWithBlueprint`) instead of stopping at `needs a plan`.
- `up` warns when an older daemon is running; `up` starts the portal by default in the scripts (`scripts/start-campaign.sh`) and prints its address.
- The daemon writes `run-info.json` at workflow start and the portal shows it. No `v*` tag exists yet, so the version is 0.0.0 plus the commit count.
- Wizard, not built: the plan shown and editable before it runs, a blueprint picker ([PROCESS_DESIGN.md](PROCESS_DESIGN.md) section 16). Building and
  supervising `llama-server` moved to Sub0LlmEngine's backlog (`docs/BACKLOG.md` there); offering and fetching models to Sub0LlmModelRegistry's providers
  (`python -m sub0llmregistry fetch`, which asks before any download). The wizard calls both.
- Planning questions not yet asked: the bar for done and the engine (they need the process and engines replaceable after submission; section 15), choices from the
  harness registry instead of the calculator's three.

**The engine and models from Sub0LlmEngine and Sub0LlmModelRegistry** (owner, 2026-11-16; both are ready to use, the squad does not use them yet; session brief: [sessions/engine-registry-integration.md](sessions/engine-registry-integration.md))
- Start, stop and query the engine through `python -m sub0llmengine start|status|stop` instead of `scripts/start-campaign.sh` building its own `llama-server`
  line (`LLAMA=`, its flags and model path). The campaign reads the slot count, context per slot and endpoint from `status` (the `squadCtx` key is the context to
  plan per request), so E2 (the window plan) takes its KV cost per token from the engine's facts, not the start log.
- Name models by registry alias (`qwen36-35b-a3b`, `qwen38-27b-q4_0`), resolved by `sub0llmregistry`; record the registry id and the engine's build label in
  `run-info.json` and the campaign report, so every result names its exact weights and build.
- Choose the engine configuration from evidence: the runtime explorer's *Export selection + evidence* proposal (`python -m sub0llmengine selection`) is the
  configuration a campaign starts with, kept with the run; an A/B on the engine is an experiment like any other (same seeds, both selections recorded).
- Take the bench lock (`out/bench.lock`) into account: a campaign must not run while Sub0LlmEngine benches, and benches refuse while the engine serves.
- **Dynamic context by default** (owner, 2026-11-16): a request plans against a soft target (`squadCtx`), not a hard ceiling,
  keeps going past it while the shared KV pool has room, and reacts when it runs out, so one agent can take more while
  others are idle. What llama-server does (upstream `c7518db`, `tools/server/server-context.cpp`), which the reactions must
  follow:
  - With unified KV a slot's own limit is the whole pool (`llama_n_ctx_seq`), unless `--kv-unified-per-slot N` caps it.
    Reaching it ends that request with `finish_reason: "length"` (truncated). Reaction: compact or summarise the
    agent's context and continue, or split the task.
  - When the pool is full, the server first clears idle slots (saved to the host prompt cache with `--cache-idle-slots`),
    then halves the batch. Idle capacity is reclaimed automatically, which is the case this design wants.
  - When it is still full with every slot busy, it fails **every** active request ("Context size has been exceeded.")
    and clears their contexts (an upstream TODO says it should end only the largest). One greedy agent can therefore
    cost all running work. Reactions: retry with back-off, re-prefill from the host prompt cache; and avoid the case:
    admission control on pool headroom (start or grow a request only with room left), a ceiling per slot above the
    fair share (`--kv-unified-per-slot` at about half the pool), and an upstream fix to end only the largest sequence.
  - Early warning into the agent's context, **only when the level changes** (owner, 2026-11-16), not in every message:
    the engine's pool watermark (`status --json` `pool`: used / reclaimable / free, levels `ok`, `notice` 70 %,
    `warning` 85 %, `critical` 95 % used) is read by the squad, which tells an agent once when the level crosses a band,
    up (worse) or down (better), with exact figures at that moment: `context: shared pool now 9.4k of 64k free
    (warning, was notice); you hold 12.1k`. Rules:
    - Every note costs tokens in the pool it warns about, so near exhaustion notes must be rarer, not more frequent:
      one note per crossing per agent, never a repeat at the same level, and nothing while the level is unchanged.
    - Hysteresis so a level near a threshold does not flap: go up at the threshold, come back down only 5 points below
      it (for example `warning` from 85 % up, back to `notice` below 80 %); a level must hold for one engine poll
      before it is announced.
    - Timely: the squad polls the engine between turns (and on a cadence while generations run) and attaches a pending
      note to the agent's next message; a crossing to `critical` reaches every active agent at its next turn.
    - Precise and actionable: the figures at the crossing and one instruction for the level (`warning`: finish the
      current step and compact; `critical`: stop and hand back a summary). `ok` after a warning says the room is back.
    - Squad-side action does not wait for the note: at `critical` the squad stops admitting or growing requests.
    - Place the note at the end of the newest message, never in the system prompt or earlier turns, so the cached
      prefix is kept.
  - Fixed budgets stay available as a mode for experiments (same seeds must mean the same limits). The watermark line is off or fixed in experiments, since it depends on the other agents.
  - **Where the squad is today** (owner, 2026-11-17, after the 35B C++ calculator run on an engine started with `-c 65536 -np 4 -kvu`, so the
    context is one shared pool and not 16k per slot): the squad still treats the engine line's `ctx=` as a fixed window per request. The session
    and canvas agents fold the file view to fit `ctx - maxTokens` (`llm_agent.cpp`, `canvas_agent.cpp`), the planner sizes its reply from it
    (`planner.cpp`), and every reply has a fixed cap (`--max-tokens`, the fork's 1,500-token skeleton). With a pooled cache these are guesses that
    leave room unused while other slots idle, and the run showed the cost of a fixed cap: with reasoning on, the skeleton spent its whole 1,500 on
    thinking twice and wrote nothing (fixed for the skeleton since: reasoning gets the `think` budget, `fork.cpp` `kThinkingMaxTokens`). Steps:
    take `ctx` as the target above, read the pool (`/slots`, `/metrics` with `--metrics`) to size views and replies, and treat `finish: "length"` as
    "grow or compact", not as the attempt's failure.
- Later: workload-adaptive configuration (a prefill-tuned engine for the planner's long first prompt, then the serving configuration with the KV kept, measured in
  Sub0LlmEngine's reconfiguration spike) once the engine offers it as a request-level switch. Known model faults to avoid meanwhile: Qwen3.8-27B UD-IQ3_XXS is wrong with
  CUDA offload (use `qwen38-27b-q4_0`), and Qwen3.8-Flash-Next differs on the first long prefill after load (Sub0LlmEngine `docs/issues/`).

## Later

**Many experts, one result: injected faults.** Once the setup works end to end: a seeded-fault campaign, one defect per role and fault class (a wrong test literal,
a swapped argument, a contract contradicting its example, a missing export, a wrong dependency, a false review finding, a bad lesson), each scored **raised**
(who noticed), **routed** (did it reach the owner), **resolved** (by whom, in how many turns and tokens) and **contained** (did the project finish with no silent
workaround; bending correct work to fit a wrong artefact is scored worst). Faults are data (`registry/faults/*.json`), injected by `--inject` generalised to
every role. Needs expectation QA, the routed CONCERN channel and the habit scores of [METRICS.md](METRICS.md) section 4a.

**Workflow**
- The V, remaining: attribution of a failed integration by a model; review against the card; send-up proposals against a parent's interface; bubble-up to a
  rearchitect of the parent when the round-trip budget is spent. Contract amendments from a leaf to its coordinator, versioned contracts, dependents marked stale.
- Leaf drafts as first-class outputs for siblings and the integrator; capacity reserved for structural jobs; a cost rule for dividing instead of the size rule.
- Parallelism inside a node: areas with interface skeletons, redundant forks on idle slots, prefix reuse across forks (E6).
- A project-manager pass on idle capacity filing proposals; a model-backed overseer for the `owner` class; a reporter step for non-web deliverables.
- The knowledge register and the dreamer (rule-based first, then a model on idle slots, preemptible); a project-level register that outlives workflows.
- Shed jobs requeued without costing an attempt; memory-aware engine leases; reuse of accepted outputs across workflows by content hash.
- The keyed history store and the Sub0Log trace stream (`history-1`, `export`, `compare`).
- Skills fetched when needed (format texts injected at the turn that needs them, `NEED <name>`); a retry shows only the failing tests plus the names of the rest.
- A debugger worker (the failing case under an inspector: expected and actual, divergence, trimmed stack); QA scan on idle capacity; browser smoke test; web lint.
- The frontier stub has no reference for a planned item: a real reference path or a stated "the stub cannot help here".

**Portal**
- Node tree, still open: collapse a finished container, zoom and pan, a mini-map, the V lanes and round markers, edge bundling, focus on the active frontier, a
  unit test of the layout (crossings and containment on a fixture plan).
- "Copy as prompt" on the briefing; node detail with card, last prompt and gate output side by side; engine and memory gauges; cached tokens as a figure;
  quotas and the frontier switch as governance requests.
- A canvas pane: claims, presence, notes ([CANVAS.md](CANVAS.md) slices 1 to 4).
- [Portal access and a Node.js viewer](sessions/portal-access.md) — prototype a limited viewer on loopback first. Prefer Tailscale Serve for private remote access. Evaluate authenticated ngrok for a time-limited external demo. Real data and remote activation require owner agreement.

**Platform and CI**
- The platform library ([Sub0Platform](https://github.com/CraigHutchinson/Sub0Platform) since 2026-11-19; the record of the layer as built here is in [ARCHIVE.md](ARCHIVE.md)): slices 0 to 4 built 2026-11-16 (the system-header check; one process launcher; process identity
  and host facts, `ProcessId` out of the public headers; files, with one copy of the read and write helpers; sockets and the instance lock), each with
  Windows backends. Slice 5 (the daemon's and the shim's wait loops, the log follower, the pidfd watch) is done, and the program runs natively.
- `std::format`/`std::print` and `contains`/`starts_with` ([DECISIONS.md](DECISIONS.md) 25): piloted 2026-11-16 on `replay.cpp` and `sandbox.cpp` (the
  specifier mapping checked byte for byte against `printf`, rounding cases included). Left: about 380 `printf`-family calls in 35 files, 28 `snprintf`,
  77 `find(...) != npos`. One layer per change, kernel upward, with the goldens as the guard; a layer is done when `git grep printf` is empty in it.
- Windows and macOS builds, after the platform library (about 3,000 lines for Windows: the retired PLATFORM.md section 6, in [ARCHIVE.md](ARCHIVE.md)). The platform layer's
  Windows backends are built and tested natively (MinGW-w64); slices 4 and 5 are done the same way, and the program runs natively under MinGW-w64; next is the domain layer under MSVC. The HTTP stack on Boost.Beast and Asio
  behind the seam ([DECISIONS.md](DECISIONS.md) 18).
- CI for the squad: build, tests, ASan and UBSan, TSan, clang-tidy, and a GCC job (the GCC build was made clean on 2026-11-16).
- Split the largest files (`test_workflow.cpp`, `client.cpp`, `portal.cpp`).
- A larger sandbox project, the knowledge store (design only:
  [KNOWLEDGE_STORE_SCOPE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/KNOWLEDGE_STORE_SCOPE.md), archived).
