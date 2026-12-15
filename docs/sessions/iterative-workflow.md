# Follow-up Session: one iterative workflow at every level

Status: designed; increment A has a build design, [loop-core.md](../architecture/loop-core.md) *(owner, 2026-12-15: "Continue, plan
steps and implement")*. Backlog: [../core/backlog.md](../core/backlog.md).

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
5. What replaces the tester and developer split, and the fail-on-stub rule ([decision 16](../core/decisions.md#active-adrs)).
6. How this meets [unified-workflow.md](unified-workflow.md) and [kits and parts](../architecture/kits-and-parts.md):
   each kit supplies the checks and evidence a review can use.

## Review (2026-12-14, Opus-class, provisional)

Design and expansion: [../architecture/iterative-workflow.md](../architecture/iterative-workflow.md). It answers points 1 to 6 and keeps
the direction above. In short:

- **Loop:** plan and confirm scope, spike and design in code, critique, decide, delegate, and one added stage, **integrate and hand
  up**, so a plan can be revised from below (today it cannot). A trivial leaf runs one cheap pass.
- **Acceptance floor** at every level: the contract's acceptance statements, evidence the harness runs itself, and a reviewer who is not
  the author; without them, acceptance is a recorded deficiency. Tests declare an intent (new, preserve, fix, guard) checked against a
  baseline, replacing fail-on-stub. Roles author, reviewer and arbitrator replace tester and developer.
- **Critique rubric:** gap, depth, more (the owner's questions), plus constraint, wrong and evidence; each finding traced to the
  request or marked `extra`; extras go to the register unless small, valuable and in budget. Worked on the city game.
- **Termination:** the agent proposes stop; the harness enforces budget, convergence, oscillation and diminishing returns.
- **Register:** an `ideas` canvas layer with dedupe, triage by the anchored node's owner, and a lifecycle that never deletes.
- **Disciplines** enter as lenses inside critique, applied only where the node touches them.

Challenges to the direction, for the owner: tests after the code must not become self-certification; the agent's "enough" needs a
harness that can overrule it; process data forbids cycles, so the loop is a bounded construct (`process-2`), rebuilt clean-room.

Increments: A loop and acceptance core; B critique, register and visibility; C measured adoption.

## Decisions and build design (2026-12-15)

The eight decisions of the design's section 15 are taken with their recommended answers, **provisional**
([decision 17](../core/decisions.md#active-adrs)). Increment A is planned in nine steps in [loop-core.md](../architecture/loop-core.md):
pure process and judgement parts first, then the engine beside today's, parity on the scripted suite, then the flip that deletes
`process-1`, personas and the tester rules. Its deviations: trivial leaves are reviewed mechanically without a deficiency; today's
processes keep their behaviour and `iterative` stays opt-in until increment C; no re-plan of the whole request yet; ladder rungs L2 and
L3 wait for the slot model. The backlog items it replaces are folded into one entry.

## Done Means

A reviewed design with its increments, the owner's decisions recorded and the replaced backlog items removed. *(Done; the build is
tracked in the [backlog](../core/backlog.md).)*
