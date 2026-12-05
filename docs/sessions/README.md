# Handoff docs: briefs for follow-up sessions

A handoff doc is a self-contained brief for one piece of work that a fresh session (or a person) picks up without the
conversation that produced it. Start a session with: "Read `docs/sessions/<file>.md` and do it." The project-wide
state stays in [../RESUME.md](../RESUME.md) and [../BACKLOG.md](../BACKLOG.md); a brief is for one task.

## The workflow

1. **Write** one when work is found that belongs in its own session (a separate investigation, change or repository),
   instead of leaving it in chat. Copy the template below; name the file after the task (`kebab-case.md`); add it to
   *Open* below, and point the backlog item at it.
2. **Pick up**: the session reads the brief, sets `Status: in progress (<date>, <who or session name>)`, and works from
   it. It asks the owner where the brief is unclear rather than guessing.
3. **Close**: the result goes where it belongs (code, the backlog, RESUME, EXPERIMENTS). What is left open moves to the backlog and the brief is deleted: git
   keeps it, and `git log` is the record of the work done.

A brief never holds the evidence itself: it links to the doc that does, so the evidence has one home.

## Template

```markdown
# Follow-up session: <task>

Status: open (written <date>). Backlog: <link to the backlog item>. Evidence: <links>.

## Goal
<one paragraph: what to build or establish, and what not to do>

## What is known
<the facts the session starts from, briefly, with links>

## Steps
1. ...

## Done means
<the observable end state: which test passes, which doc says what, which run shows it>

## Environment and constraints
<machine, paths, engine, models; the owner's standing rules: ask before downloads or installs, nothing leaves the
machine (frontier off), no commits without the owner's go-ahead, ask before changes to Sub0Pipeline or Sub0Pub>
```

## Open

- [The unified workflow](unified-workflow.md) — **the one consolidated plan of the owner's 2026-12-01 concerns** (design for the owner's review): one
  delegation cycle for every discipline, the canvas as the one working surface, the plan as canvas documents, kept work and the arbitrator, generic harness,
  engine profiles and telemetry, one viewer, every activity on the canvas. Its phases are merged into the backbone plan below; its section 15 is the work that
  can start now (the owner's next priority, generic sizing and the daemon workflow, comes first there).
  - Detail it builds on, each with a header saying what it supersedes: [generic-harness.md](generic-harness.md) (the topic inventory, the daemon mistakes),
    [living-delivery.md](living-delivery.md) (fault evidence, classes, deficiencies, salvage, the micro ladder), [plan-decomposition.md](plan-decomposition.md)
    (the second run's evidence, the limits inventory, the consolidation harness, the shootout).
- [Engine capacity discovery](engine-capacity-discovery.md) — reconcile reported server slots with planner and workflow admission (folded into the unified
  workflow's engine telemetry, section 11.3).

- [Resume the tier work](tier-work-resume.md) — hello world end to end, reasoned planner sizing, then T0 to T2 on the 35B. Start here for the tier work.

- [Adopt Sub0Canvas as the backbone](canvas-backbone-adoption.md) — what is open of the migration, in order. **The Canvas backbone is the next milestone**, the
  viewer as the backbone of the portal view included. Start here for the backbone work.

- [Canvas reasoning workflow](canvas-reasoning-workflow.md) — measure structured thinking and design feedback from scratch checks.

- [The Canvas is the front door](canvas-front-door.md) — Squad as views, pages and controls inside Sub0Canvas's viewer: following a worker, the task graph as
  a layer view, links between layers. **The viewer part of the next milestone, the Canvas backbone**; seven owner decisions open.

- [Portal access and a Node.js viewer](portal-access.md) — receive a local summary viewer, then verify private remote access from a second device.

| Brief | Task | Written |
|---|---|---|
| [engine-registry-integration.md](engine-registry-integration.md) | Run the squad on Sub0LlmEngine and Sub0LlmModelRegistry instead of its own `llama-server` line | 2026-11-16 |
| [platform-unification.md](platform-unification.md) | Sub0Platform: the other repositories' move and the owner's decisions | 2026-11-17 |
| [design-first.md](design-first.md) | Module design first, card review, push-back on tests, rounds after green | 2026-12-02 |
| [tester-gate.md](tester-gate.md) | What a tester's tests must show to be accepted; the fixed share ended a run | 2026-12-03 |
| [many-writers-after-backbone.md](many-writers-after-backbone.md) | Many writers on one file, after the backbone steps | 2026-12-02 |
| [traceability-f1.md](traceability-f1.md) | Capture of every step, before the front door's F1 | 2026-12-02 |
| [section-write-claims.md](section-write-claims.md), [slot-model.md](slot-model.md), [contradicting-suites.md](contradicting-suites.md) | Designs with nothing built | 2026-12-02 |

Elsewhere: Sub0LlmEngine's `docs/sessions/` has the brief for isolating the Qwen3.8-27B UD-IQ3_XXS CUDA fault.
Sub0Canvas's `docs/sessions/` has the canvas briefs; its changes reach this repository from its `main`.

## Closed

Closed briefs are in git history; [../ARCHIVE.md](../ARCHIVE.md) links the older retired documents that code comments still cite.
