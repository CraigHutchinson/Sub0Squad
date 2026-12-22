# Rolling the game forward by vertical slice

Status: plan *(2026-12-22, owner direction)*. Plans may be imperfect; a later stage must be able to send a fault back to planning, and the project moves one reviewed slice at a time.

## First: plan feedback (the harness increment before the next slice)

A later stage that finds the plan wrong must change the plan, not only retry the code. Seen in the flight slice: a contract with two owners of one value, a contract whose own clauses could not be met, an interface consumer and producer named differently, a composer without its parts in `Needs`.

| Signal (already produced) | Today | Wanted |
|---|---|---|
| a node exhausts its passes | the workflow fails | the node's card and its neighbours go back to the planner's revision turn (`planner/revision.md`) with the failures as findings, once; then the node is rebuilt |
| test and code dispute twice on one clause | tester sent round again | the clause goes to the planner as a finding |
| validation or a measurement finds an unowned behaviour or a call nothing exports | repaired in place or left | a plan amendment: an item gains the behaviour, or a new item is added |
| the reviewer raises `ask-parent` | recorded | the same revision path |

Rules: each fault is sent back once (keyed, like enhancement), a revision that changes a contract rebuilds the dependents that call it, and the plan history keeps what changed and why. **Built (2026-12-22):** the mechanical check that every call a contract makes on another module is named by an item it depends on (`unmetCalls`, plan_checks.hpp). The per-module planner sends each hit back to the authors of the calling and the called module (two rounds at most, then a warning); the single-plan path asks once. On the saved 130-item plan it flags three calls, all real, and none on the flight-slice plan. It reads prose, so it misses a call the contract only describes in words. Not yet run with a model. The first signal is built too, as `decide.sendBack` (on in `full-polish`): a leaf the ladder would fail asks its parent's revise job, once, to change its contract. A revision rewrites the tests of the old contract first and gets a fresh set of passes; a refusal fails the node, or asks the owner. It changes that node's card only: a fault that lies in a neighbour's contract is still not reached. The other three signals are not built.

## Then: the slices

Each slice is planned, reviewed at its plan gate, built, measured (`measure.mjs`), driven by its own acceptance checks, scored by someone who did not steer it, and only then joined by the next. An earlier slice's checks stay in the regression set. Scoring: [../proving/slice-review.md](../proving/slice-review.md).

| Order | Slice | Adds | Passes when |
|---|---|---|---|
| 0 | flight core (done, 8.9 of 10 in its areas) | ship, corridor, input, camera, HUD, pause | open: starfield visible, wings inside walls (both now measured) |
| 1 | combat | enemies that spawn, move and fire; player fire; hits, damage and health; aim by mouse and touch | a shot moves and hits; an enemy shot can hurt; health and score change |
| 2 | progression | sectors, a boss, score, end screens, restart | a run can be won and lost |
| 3 | presentation | lighting, particles, audio | audible and visible without costing playability |
| 4 | AI pilot and demo | autopilot using the same commands as input | the demo flies and fights by itself |

The engine quota is reset for each slice's run, and the run's cost and manual steers are recorded with its score.
