# Programme: the canvas's layered views and budgets as the backbone of Squad (Sub0Canvas and Sub0Squad together)

Status: open (2026-12-22, owner). Backlog: [../core/backlog.md](../core/backlog.md). Both repositories are
ours: this is one set of work, planned together, with each change made where it belongs. A planning session of its own. Part of it:
[on-demand-context.md](on-demand-context.md) (what an agent may ask for).

## Why
Squad was written before Sub0Canvas had layers and multi-file folding views. Each stage grew its own way of choosing, cutting and pasting what an agent sees. The
canvas now offers one: a view over any of the project, unfolded around an area of interest within a token budget.

## Target (owner)
Every stage's view is an agent, work item or job view on the canvas. Its area of interest is unfolded within a token budget; a turn may expand it, and the
expansion persists into later work on the same thing. Project files are canvas blocks, file-backed; the canvas manages the files.

**Every view is a view into the project** (owner). There is no single-file or multi-file view, only scopes: whether code is one file or many is abstracted away.
Sub0Canvas provides persistent views and levels of folding and unfolding; Squad should use them and not rebuild them.

**Blocks carry delegation** (owner). Virtual blocks may be file-backed, or live inside a single file as areas handed to parallel agents. One agent may write a
skeleton and others each take a view into one of its function folds, working on that area with the rest folded around it.

**The budget is a band** (owner): everything starts as one line, or a short context, except the areas of interest; the view then grows to at least a minimum
useful size and never past a maximum. Small work gets what it needs at once and pays no turns to unfold; large work starts focused and unfolds what it was not
given. Canvas work for this, and counting in the model's own tokens, is on the Sub0Canvas backlog.

## Where the harness stands (counted in `src/`, 2026-12-22; re-count before planning)
| Builds what an agent sees | Canvas folding today | Fixed cuts (characters) |
|---|---|---|
| canvas worker, session worker, forked sections | older single-file fold presets | many, 120 to 4000 |
| work card (all local workers) | older presets | 7000 per included file |
| planner: authors, reviewer, polish, decisions | older presets in two places | 3000, 12000 |
| hosted command-line workers | none: whole files pasted | 3000 |
| node reviewer | none | gate and contract 2500 (files now whole, sized to the window) |
| architect (divide, revise, answer, repair review) | none | 300 to 4000 |
| designer | none | none: the whole brief every time |
| validator (audit, repair, visual) | none; its own line-range READ | 400 |
| briefings, overseer | none | 160 to 2500 |

Sub0Canvas offers `DocumentSource` (`source.hpp`), `foldView` and `foldProject` with budgets (`outline.hpp`, `fold_budget.hpp`), layers (`layer.hpp`,
`doc_layers.hpp`), saved views (`view_catalog.hpp`, `view_definition.hpp`) and visibility (`visibility.hpp`). No Squad source calls `foldView`, `foldProject` or
`DocumentSource`.

## What to plan
1. **One view builder.** A single harness entry: who is looking, the area of interest, the budget; it returns the folded view and records what was shown and cut.
2. **Everything as layers.** Request, brief, design, plan, cards, contracts, findings, decisions, gate results and source: which become canvas documents, which
   projections, and who writes each.
3. **Budget from the model's window,** shared across sources by the canvas, replacing the fixed cuts.
4. **View identity and persistence:** keyed by agent, work item or job; what expires when a shown file or contract is revised.
5. **The write path:** edits and whole-file replies applied as block operations; harness mends as block edits, not string edits.
6. **What Sub0Canvas lacks** for this, listed and built there first.
7. **Order of migration,** one stage at a time, each measured (tokens sent, what had to be asked for, pass rate) against the run before. Candidates: the node
   reviewer and hosted workers first (no folding today, most calls), then the planner, then the rest.

## The work, as one programme
Each step ends in something measurable. A step that needs a canvas capability builds it in Sub0Canvas first, then adopts it, and removes what it replaces.
Canvas item names are from its folding design and backlog; re-read their state before planning.

| Step | In Sub0Canvas | In Sub0Squad | Done when |
|---|---|---|---|
| 0. Baseline | — | record what each stage sends today: size, cuts, what the agent then lacked | a table per stage from real runs |
| 1. Budget | the band (minimum and maximum) from focus; a token-counting seam; what is left of the budget picker (F4) | pick each stage's band from the model's window | the same view fits, and small work needs no unfold |
| 2. One view builder | `DocumentSource` and `foldProject` serve a harness consumer; gaps found are fixed there | one entry: viewer, areas of interest, band; node reviewer and hosted workers first | two stages on it, their old builders deleted |
| 3. Everything is a layer | layers as fold targets (O2), addresses for things that are not files | request, brief, design, cards, findings, decisions and gate results as sources | authors and reviewers read cards and findings through views |
| 4. Unfold and keep | saved views and their identity | one READ dispatcher; expansions kept per work item, expiring on revision; a record of what was shown | a second attempt opens with what the first unfolded |
| 5. Write through blocks | scratch blocks, claims, volatile regions and edit routing (F6, F8) | replies and harness mends applied as block operations | no harness code edits project text as strings |
| 6. Remove the old | the older fold presets | fixed cuts and per-stage prompt assembly | one path remains |

Views in the portal and the run's coverage follow from steps 2 to 4: what a person sees is what the agent saw.

## Open questions
- Does the older preset folding get removed as each stage moves, leaving one path?
- Is a view saved in the run store, so a person can see exactly what an agent saw?
