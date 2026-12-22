# Programme: the canvas's layered views and budgets as the backbone of Squad (Sub0Canvas and Sub0Squad together)

Status: in progress (2026-12-22, owner goal: complete, merged to main in both repositories). Backlog: [../core/backlog.md](../core/backlog.md). Both repositories are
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

## What already exists (checked in both repositories by an independent review, 2026-12-22)
- **Sub0Canvas:** project, folder or file as the root of one fold (`foldProject`); a shared budget with an audit of what it cut (`workspaceBudget`,
  `FoldBudgetAudit`); persisted, replayable session views with pins and anchors that report `moved` or `orphaned` (`ViewRecord`, `LogViewStore`); fork, stage and
  land for parallel edits (`Session`); claims enforced by `applyWithinClaims`; a view catalog; skeleton expansion; an MCP server.
- **Designed, not built:** filling a view up to a budget and a consumer-supplied cost function (folding design 4.5 and 8). Today the pass only folds down to a cap,
  in bytes. Not built at all: virtual regions inside a file (F6), scratch blocks (F7), fold state on a session view, a source over a live canvas and a composite
  source (virtual documents beside files), bounded header and listing rows.
- **Squad:** uses only the older single-file presets. It already delegates inside one file three ways: the fork executor (skeleton, then one agent per function,
  advisory claims, a whole-canvas copy per commit), `RunDocument`/`shared_page` (marker regions) and, unused, the library's sessions. These become one.
- Exact token counts are available from the engine (`/tokenize`).

## Where Squad builds what an agent sees
| Builder | Canvas folding today | Fixed cuts (characters) |
|---|---|---|
| canvas, session and fork workers; work card; validator | older presets | 120 to 7000 |
| planner: authors, reviewer, decisions | none (plain cuts) | 3000, 12000 |
| hosted command-line workers | none: whole files pasted | 3000 |
| node reviewer | none | gate and contract 2500 |
| architect, designer, briefings, overseer | none | 160 to 4000; the designer sends the whole brief |

## Steps
Each removes what it replaces in the same change. A view is one section kind of the [prompt composer](../architecture/prompt-composer.md), not a second fitting pass.
Baselines come from recorded-reply replays (free and repeatable); real runs decide only what a model must decide.

| # | Sub0Canvas | Sub0Squad | Removes | Proof | Needs |
|---|---|---|---|---|---|
| 0 | — | `validation/context_report.py`: what each role was sent, from a run's logs | — | tables from runs | — |
| 1 | the band: fill up to a minimum while the next level fits, never past the maximum; a cost function from the consumer; header and listing rows counted | characters per token measured per engine, passed as the cost | `*3`, `/3.5` estimates as stages move | outline tests: a small project whole, a large one at its minimum with focus open | — |
| 2 | source over a live canvas; composite source; source over staged edits | canvas worker folds its attempt as a project under the band | `draftView`, `compactFolds`, the per-file clamp, the read re-render | canvas worker tests; no more sent than before | 1 |
| 3 | fold state kept on a session view as anchors; native bookmark | views keyed by role, agent and work item; one READ dispatcher for every worker | four READ loops | a second pass opens with the first's expansions; a deleted one is reported | 2 |
| 4 | virtual regions (F6) as claim targets | fork, `RunDocument`, `shared_page` on library sessions | per-commit canvas copy, string bound check, `sectionViewFor` | fork and run-document tests; a cross-section edit is refused by name | 3 |
| 5 | (layer fold targets only if a measure asks) | plan, cards, contracts, findings, decisions as virtual documents for authors and plan review | the 3000 and 12000 cuts | no cut on cards or sources left in the planner | 3 |
| 6 | a filtered source if scope is not enough | reviewers and testers see by role policy; node reviewer through a view | reviewer cuts | a tester cannot open the implementation where policy says so | 3, 5 |
| 7 | write a canvas out as a workspace; names a file imports and exports, from the providers | gates read the canvas's workspace; harness mends are canvas transactions | copy code and the two JavaScript regex mends | structure test: no project write outside the projection; a Python case uses the same mend | 4 |
| 8 | multi-file publication over MCP | hosted workers get their view and the canvas MCP | pasted files and whole-file replies without a revision | one hosted paired run | 3, 7 |
| 9 | delete the older presets | delete leftover cuts | one path | no caller of the old presets | 2 to 8 |

## Decisions taken as the review recommends (the owner may change any)
1. A view belongs to a role, an agent and a work item. A different role never inherits it.
2. Kept expansions never expire by time: they re-anchor; a lost one is dropped and reported; a contract revision resets to the band and keeps them as suggestions.
3. A whole-text write must name the revision it was shown; a stale one is refused.
4. Virtual blocks are volatile regions, bound by assignment or claim.
5. The band: maximum is a share of the model's window after reply room; minimum is the item's files and its callers' signatures. Both are policy per role.
6. Plan and cards are read-only virtual documents first.
7. Accepted revisions are read by default; drafts only by a skeleton's integrator and for neighbours' signatures.
8. A tester may be denied the implementation it is to test.
9. A single-call role takes more turns only when its minimum does not cover the work.
10. Outside hosts use the same surface, over MCP.
11. Each old preset goes when its last caller moves.
12. The view and revision shown are recorded with every call.
