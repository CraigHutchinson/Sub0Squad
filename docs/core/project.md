# Project: Goals, Scope, and Method

One home for what Sub0Squad is trying to do and how work is done. Other documents link here and do not restate it. **Direction, not progress:** built capabilities are in [status.md](status.md), current state in [resume.md](resume.md), and the unbuilt design order in [../sessions/unified-workflow.md](../sessions/unified-workflow.md).

## Goal

**Many small minds, one whole solution.** A squad of model-driven experts delivers complete solutions as part of your team. Small work: do it directly as well as it can be done. Larger work: divide it well and keep separation and interactions coherent.

Success, in priority order:
1. **A complete deliverable that works when a person uses it**, not only one that passes its own checks.
2. **Work is kept.** Discarding done work is a failure of the harness.
3. **More detail as work grows**, by dividing work—never by squeezing it into shorter text.
4. **Small work stays cheap.** Hello world is done directly and records why it was not divided.

## Scope

- **Any request, any discipline.** Planning, architecture, design, development, testing, and QA are all squad work.
- **Generic shared harness (codified platform):** no project topic, scope, or size is built in; the harness exposes a codified, machine-checked CLI and tool surface. Example projects (e.g., calculator) are fixtures routed through the same path as any other request.
- **Any engine.** Local engines are the default. A hosted model runs only when the owner asks for that run; every engine declares whether prompts leave the machine.
- **Out of scope:** a second scheduler or message bus ([decisions.md](decisions.md)); reference answers or pre-written plans inside the harness; keeping superseded forms alive once replaced (no legacy).

## How the Squad Works

- **One cycle for every discipline:** outline, fold, split/delegate, compose, check, keep coherent. Only the artefact, fold, sibling agreements, and checks differ. A plan can exceed any single reply because each worker sees the folded outline, its own part, and neighbour agreements.
- **The canvas is the one working surface:** a worker sees whatever it asks to see on it and works through it (query, delegate, push back). The fold is what is shown unasked, not a wall; write scope is the role's own part. File, folder, view, line, and block are canvas abstractions ([Sub0Canvas](https://github.com/CraigHutchinson/Sub0Canvas)); deliverable layout (single HTML file, modules, source tree) is a harness projection. Every activity is canvas-visible; temporary working docs clean up after promoting what is worth keeping. One canvas viewer is the **front door** ([../sessions/canvas-front-door.md](../sessions/canvas-front-door.md); next milestone: [../sessions/canvas-backbone-adoption.md](../sessions/canvas-backbone-adoption.md)).
- **Folded API docs & progressive zoom-in:** a small (16k-context) worker starts with a compact folded API card summarising capabilities within a strict token budget, and zooms into deeper sections on demand using Sub0Canvas folding (`READ ... SYMBOL`) ([../tooling/cli-card.md](../tooling/cli-card.md), [../proving/shootout/README.md](../proving/shootout/README.md), [../sessions/folded-api-docs-and-tool-validation.md](../sessions/folded-api-docs-and-tool-validation.md)).
- **Every flow is two-way:** work goes down and requests come back up equally. Any role may push back and request missing observables, question a test, or question the request. Requests go to the owner of the subject and **must be answered** (included, refused with reason, or escalated); unanswered requests stay visible. No check may force a worker to choose between inventing work and failing.
- **Planning never stops:** working code is the strongest form of the design. Plans reconcile as work lands; shared helpers or test facilities are raised to the architect to reorder or reshape work.
- **Roles:** a SCRUM-like team of experts without token-wasting ceremony. Each part has one owner. The **architect/overseer** keeps the whole coherent; an **arbitrator** judges faults a worker cannot get past.
- **Faults:** self-healing by default. Agent-plan faults that a worker cannot satisfy are waived by a model arbitrator (reading the planning excerpt and issue) without blocking on the owner; recurring unhealable faults escalate. Waived faults are recorded as **deficiencies** (never shown as a clean pass). **Harness defects are fixed in the harness**—never worked around by prompting the model.
- **Limits:** no hard numeric limits on detail or division. Budgets derive from engine capacity (context + reply room, reasoning included). Token sizes act as a lever requesting *more division*, never shorter text. Delegation grain is a planner lever a test can pin. The planner reports the real parallelism ceiling with its reason ("serial, because ..." is valid). Named host/cost guards (calls, time, memory) remain.

## How We Develop Sub0Squad

- **Proving ladder:** smallest case first (hello world down to line/slot division), then larger ones. Prove machinery with scripted agents and zero model calls before any model run ([../proving/experiments.md](../proving/experiments.md)); validate small-model tool calling directly against the codified harness.
- **Evidence:** see tests fail before fixing; A/B workflow changes on identical seeds; one model's run proves nothing about another; state what was not verified.
- **Every manual fix is a missing rule:** catalogue with detector, mend, and regression fixture ([../proving/interventions.md](../proving/interventions.md)).
- **Fresh builds only:** build everything, read the build result, then test (`STALE BUILD` / `LINK WILL FAIL` guard in [../dev/dev-setup.md](../dev/dev-setup.md)).
- **Shared host discipline:** one build at a time (`-j2`), none during real runs; never stop or retune the shared engine on port 8092; stop only your own processes.
- **Sub0Canvas is ours:** fix canvas gaps there first; local builds consume the sibling checkout (`CPM_Sub0Canvas_SOURCE`).
- **Standing rules:** complete and binding in [status.md](status.md#5-standing-rules).

## Navigation

| Need | Read |
|---|---|
| Current state & rules | [resume.md](resume.md), [status.md](status.md) |
| Unified design & phase order | [../sessions/unified-workflow.md](../sessions/unified-workflow.md), [../sessions/canvas-backbone-adoption.md](../sessions/canvas-backbone-adoption.md) |
| CLI agent card & reference | [../tooling/cli-card.md](../tooling/cli-card.md), [../tooling/cli-reference.md](../tooling/cli-reference.md) |
| Open work & briefs | [backlog.md](backlog.md), [../sessions/README.md](../sessions/README.md) |
| Code layers & build/test | [../architecture/components.md](../architecture/components.md), [../dev/dev-setup.md](../dev/dev-setup.md) |
