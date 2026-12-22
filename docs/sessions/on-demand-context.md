# Follow-up Session: agents can ask for what they need (plan, code and other layers, on demand)

Status: open (2026-12-22, owner). Backlog: [../core/backlog.md](../core/backlog.md). Planning session first: no code until the needs below are confirmed.

Part of the programme in [canvas-view-adoption.md](canvas-view-adoption.md) (steps 3 and 4).

## Goal
In many situations an agent should be able to read and unfold the plan, or code from other areas, when it needs it, through the canvas and the CLI/API, instead of
relying only on what was pushed into its prompt. Plan the gap in Sub0Canvas and Squad so it extends to any kind of layered data. Do not add a second reading
mechanism beside the ones that exist.

## The target (owner, 2026-12-22)
Every stage and every view onto the project is an agent-centric view on the canvas, identified by who is looking (agent, work item, job), with its area of
interest unfolded within a token budget. A turn may expand the view, and the expansion persists into later work on the same thing.

Towards it today (to re-verify): the canvas executor keeps what was read unfolded on later turns of one attempt when the window has room (`test_canvas_agent`,
"canvas-readfocus"); Sub0Canvas folds views and projects to a shared budget. Not there: a view with an identity that outlives the job, the same for every stage
(design, planning, review and hosted workers build their own prompts from pushed text), expansion recorded per work item, and what happens to a kept expansion
when the contract or the file it shows is revised.

## First: project files are canvas blocks (owner, 2026-12-22)
The intent ([project.md](../core/project.md)) is that project files are handled as canvas blocks, file-backed, with Sub0Canvas managing the files; paths still
apply and the whole project is visible through the canvas. Today this holds only in part:
- Hosted command-line workers get file text pasted into the prompt, reply with whole files, and those are written to disk (`src/cli_backend.cpp`).
- Gate workspaces are assembled by copying files (`src/kit_gate.cpp`).
- Some harness mends edit source as strings (the promised-name stubs in `src/kit_gate.cpp`, `mendScaffoldImports` in `src/plan_checks.cpp`).
The plan should cover the write path as well as reading, and move these onto canvas blocks.

## Needs seen in real runs (2026-12-22)
| Who | Needed and did not have | What was done instead (a push, each with a limit) |
|---|---|---|
| Module author, on revision | the contracts of the modules it calls and that call it | pushed, cut at 3000 characters |
| Module author and plan reviewer | the source of existing modules | pushed, cut at 12000 characters |
| Tester of a changed module | the module as it is | added to its card |
| Developer and tester workers | to check a value's source outside their own card | nothing: they can only raise a concern |
| Any role | earlier decisions, findings and concerns of this and earlier slices | a Decisions section in the brief, this slice only |

## What exists and what does not (from a read-only audit; re-verify before building)
- Can READ today: the session and canvas executors, the planner's prose and single-plan turns, validator repair (line ranges only). Cannot: per-module authors,
  every reviewer, the architect, the designer, forked sections, hosted command-line workers. No role can READ the plan, cards or contracts.
- Sub0Canvas has `DocumentSource` (`source.hpp`), `foldView`/`foldProject` with shared budgets (`outline.hpp`), and the paged `query-1` protocol
  (its query document). Squad still uses the older fold functions and none of these three for agents.
- Stored and addressable in principle: run-store layers `planning`, `issues`, `code`, `control`, `concerns`, `orchestration`.
- Related notes: [prompt-composer.md](../architecture/prompt-composer.md) (sections with rungs, a manifest of what was cut), [unified-workflow.md](unified-workflow.md)
  ("any role may READ any canvas block"), [canvas-reasoning-workflow.md](canvas-reasoning-workflow.md), [../core/project.md](../core/project.md)
  (the worker sees what it asks to see), the folding design in Sub0Canvas.

## Gaps
1. No address for a thing that is not a file (a card, a contract, a finding, a gate result, a decision, a trace).
2. Four separate READ answering loops with different grammar and budgets.
3. Nothing tells an agent up front what it can ask for, so the push keeps growing.
4. No access policy per role (testers and implementation, reviewer independence, off-machine data).
5. A READ answers the current state: no pinning to a revision for review or replay.
6. Read limits are counts, not derived from the room left; offers, reads and cuts are not recorded.
7. A one-shot hosted worker cannot ask at all.

## Agenda
1. Need first: list from recorded runs what each role lacked or was flooded with.
2. Model: a source is a provider of addressable, revisioned, foldable nodes (list, read at a level, search). Decide between `DocumentSource` with virtual paths,
   `query-1` layers, or one seam above both. Lean: reuse.
3. One address grammar, extensible by namespace without new verbs.
4. One surface: the in-reply READ, the same operations on the CLI and as tool calls, one dispatcher for every executor; say what lives in Sub0Canvas.
5. Push against pull: what is pushed, what folded index is offered, how this joins the prompt composer.
6. Policy, budgets and loop detection, and behaviour for one-shot workers.
7. Evidence: record every offer and read; measure push only, push with an index, and pull, on defect rate and tokens.
8. First slice: module authors read sibling contracts and existing source (replacing the clipped pushes), then the plan reviewer, then workers.

## Open questions for the owner
- What is a view's identity, and what persists: per agent, per work item or per job? When does a kept expansion expire?
- Must plan and cards become real canvas documents first, or are read-only projections of `plan.json` enough?
- May an agent read accepted work only, or siblings' drafts too?
- Is reading ever restricted to keep a reviewer or tester independent?
- Is a multi-turn loop acceptable where a role is a single call today, given cost?
- Should outside hosts (MCP) use the same surface?
