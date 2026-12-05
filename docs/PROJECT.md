# What Sub0Squad is for: goals, scope, method and workflows

Read this first. It says what the project is trying to do and how work on it is done. It is the one home for these; other documents link here and do not
restate them. **It states direction, not progress:** what is built is in [STATUS.md](STATUS.md), and the design and order of what is not yet built is in
[sessions/unified-workflow.md](sessions/unified-workflow.md). The owner's words behind each principle are quoted in [BACKLOG.md](BACKLOG.md).

## Goal

**Many small minds, one whole solution.** A squad of model-driven experts delivers complete solutions as part of your team. Small work: be the expert and do
it as well as it can be done. Larger work: divide it well, and make sure the separation and the interactions hold.

What success looks like, in this order:
1. **A complete deliverable that works when a person uses it**, not only one that passes its own checks.
2. **Work is kept.** Discarding done work is a failure of the harness.
3. **More detail as work grows**, by dividing it, never by squeezing it into less text.
4. **Small work stays cheap.** Hello world is done directly, and says why it was not divided.

## Scope

* **Any request, any discipline.** Planning, architecture, design, development, test and QA are all squad work.
* **No project-specific assumptions in the shared harness:** no topic, scope or size is built in. An example project (the calculator) is a fixture and goes
  through the same path as anything else.
* **Any engine.** Local engines are the normal case. A hosted model is used only when the owner asks for that run, and every engine says whether prompts leave
  the machine.
* **Not in scope:** a second scheduler or message bus ([DECISIONS.md](DECISIONS.md)); a reference answer or a pre-written plan inside the harness
  ([CLEAN_SLATE.md](CLEAN_SLATE.md)); keeping old forms alive once replaced (there is no legacy).

## How the squad works

### One cycle for every discipline

Outline, fold, split and delegate, compose, check, keep coherent. Only the task differs: what is produced, what folds away, what the parts must agree on, and
how they are checked. A plan can be far larger than any one reply, because each worker sees the outline folded, its own part, and the agreements of its
neighbours.

### The canvas is the one working surface

**A worker is given whatever it asks to see on it**, and works through it: it queries, delegates and pushes back. The fold is what is shown unasked, not a
wall; what a role may write is its own part. File, folder, view, line and block are abstractions of the canvas ([Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas)). How the work is laid out in
a deliverable (one HTML file, many modules, a source tree) is a projection the harness makes. The plan lives on the canvas as prose and layers. Every
activity is visible there, thinking and problem solving included; temporary working documents clean themselves up after anything worth keeping is saved.
There is one canvas viewer, and it is the **front door**: the squad is not a portal beside it but views, pages and controls within it, looking forward only
(owner, 2026-12-01; [sessions/canvas-front-door.md](sessions/canvas-front-door.md)). The next milestone is the Canvas backbone, which includes this viewer as
the backbone of the portal view ([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md)). Links that share
context stay wanted.

### Every flow is two-way

Work goes down and requests come back up, and each is as normal as the other. **Whoever receives work can push back on it and ask for what is missing to be
included:** a tester who cannot observe a promised behaviour asks for it to be made observable; a developer questions a test; a planner questions the
request. Every role is told this openly, as part of what the role is, not as an exception. A request goes to the owner of the thing it is about, and **is
answered**: included, refused with a reason, or passed up. The answer reaches the one who asked, and an unanswered request is visible. No check may leave a
worker only the choice between inventing work and failing.

### Planning never stops

Development is planning: working code is the strongest form of the design. The plan is reconciled with the work as it lands. A part that would help other
parts (a shared helper, a test facility) is raised to the architect, who may reorder or reshape the work.

### Roles

A SCRUM-like team of experts, with no ceremony that costs tokens without showing its worth. Each part has one owner. The **architect or overseer** keeps the
whole coherent for the life of the project. An **arbitrator** judges a fault a worker cannot get past.

### Faults

The workflow heals itself by default. A fault caused by a plan an agent wrote, which the worker cannot satisfy, needs no user validation to waive: a model
arbitrator reads the planning excerpt and the issue. Where healing is not viable and the fault keeps coming back, it escalates. A waived fault is a recorded
**deficiency**, resolved later or reported; it is never shown as a clean pass. **A defect in the harness is fixed in the harness**: the model is never asked to
work round it.

### Limits

No hard numeric limit on how much detail or division work may have. Budgets come from the engine (its context and reply room, reasoning included). A size in
tokens may be a lever that ASKS for more division, never for shorter text. How finely to delegate is a lever the planner sets and a test can pin. The planner
reports how far the work can really run in parallel, with its reason; that is a ceiling, and "serial, because ..." is a good answer. Cost and host guards
(calls, time, memory) remain, named, with their reasons.

## How we develop Sub0Squad

* **Proving ladder:** the smallest case first (hello world, down to dividing it line by line), then larger ones. Machinery is proved with scripted agents and
  no model calls before any model run ([EXPERIMENTS.md](EXPERIMENTS.md)).
* **Evidence:** a test is seen failing before its fix. A change to how the squad works is an A/B on the same seeds. One run on one model says nothing about
  others. What was not verified is said.
* **Every manual fix is a missing rule:** catalogued with a detector, a mend and a regression fixture ([INTERVENTIONS.md](INTERVENTIONS.md)).
* **Old results must not pass for new:** build, read the build's result, then test; a stale build or a failed link shouts
  ([DEV_SETUP.md](DEV_SETUP.md)).
* **Shared things are respected:** one build at a time, none while a real run needs the machine; never stop or retune a shared engine; stop only your own
  processes; look for stale or contending runs before starting one.
* **Sub0Canvas is ours:** a gap is fixed there first, and Squad builds from the local checkout, so a fix needs no new tag.
* **Standing rules** (pushes, downloads, privacy, style) are complete in [STATUS.md](STATUS.md) section 6 and 7. They bind.

## Where to go next

| For | Read |
|---|---|
| where the work stands | [RESUME.md](RESUME.md), [STATUS.md](STATUS.md) |
| the design and phase order | [sessions/unified-workflow.md](sessions/unified-workflow.md), [sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md) |
| what is not done | [BACKLOG.md](BACKLOG.md), [sessions/](sessions/README.md) |
| the code's layers | [COMPONENTS.md](COMPONENTS.md) |
| building and testing | [DEV_SETUP.md](DEV_SETUP.md) |
