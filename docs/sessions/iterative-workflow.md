# Follow-up Session: one iterative workflow at every level

Status: parked for the next major planning session *(owner, 2026-12-14)*. Backlog: [../core/backlog.md](../core/backlog.md).

## Goal

Design, clean-room and as a big foundation, one data-driven workflow that the project and every delegated piece of work
follow, whatever its size or depth. Processes are already data (`registry/processes`); this is about their shape. Do not
extend today's tester-first stages step by step.

## The shape

| Level | Stages |
|---|---|
| Project | plan and design → critique and review → delegate |
| Each delegated piece | plan, confirm the scope is understood → spike, design in code → critique and review → delegate further |

- The same loop repeats at any depth of nesting, on any kind of work, with iterations inside it.
- **Tests are a consequence of the work, not a separate duty.** A plan or a review may add, change or remove tests; the
  gate that follows is implied by that. Writing the tests is itself a plan, develop, review loop.
- The usual shapes: plan, implement, then test what is needed; or test when something depends on the result, such as a
  refactor or a fix.
- Why: in the browser-OS runs tests written first held the code to a narrow, inelegant minimum ("testing paralysis")
  instead of edges being found and widened as it was written.

## Critique asks for more, not only for faults

The review's questions: *is something missing, is there a gap in the detail, could there be more to it?* For the city
game: the mechanics exist, but is the city alive (people, traffic, birds), is there a sky, are there shops?

- The agent decides how many passes are enough, within a budget.
- Ideas it does not take now go into a **register**, kept in a canvas layer, so they can be picked up later from anywhere
  in the project.

## To settle

1. The stage and loop vocabulary in process data, and how a delegated workflow inherits or narrows its parent's.
2. How a pass budget is set, spent and reported, and what ends a loop.
3. The register: what an entry holds, who may add and take one, and how it is shown.
4. What a gate is when tests arrive during the work: what must still be true before work is accepted, and by whom.
5. What replaces the tester and developer split, and the fail-on-stub rule ([tester-gate.md](tester-gate.md)).
6. How this meets [unified-workflow.md](unified-workflow.md) and [kits and parts](../architecture/kits-and-parts.md):
   each kit supplies the checks and evidence a review can use.

## Done Means

A design an Opus-class agent has reviewed, with its increments, and the backlog items it replaces removed.
