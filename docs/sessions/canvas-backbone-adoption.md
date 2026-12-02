# Follow-up session: adopt Sub0Canvas as the squad's backbone

Status: open. **The Canvas backbone is the next milestone (owner, 2026-12-01), and it includes the Canvas viewer as the backbone of the portal view.** What has
been done is in `git log`; this brief holds what is open. Backlog: [BACKLOG.md](../BACKLOG.md). The design and phase order of the wider plan:
[unified-workflow.md](unified-workflow.md). The viewer: [canvas-front-door.md](canvas-front-door.md). Several writers on one file:
[many-writers-after-backbone.md](many-writers-after-backbone.md). The library side is Sub0Canvas (`docs/BACKLOG.md`, `docs/BACKBONE.md` sections 8 and 10,
`docs/FOLDING.md`).

## Goal

Sub0Canvas is the one home of the canvas backend this repository uses. Backbone mechanisms are built there, never here. Behaviour must not regress on the
squad's tests or on T0.

## The owner's directions that bind it

**The squad works through the canvas (2026-12-01):**

> Lets include this into the Canvas backbone work plan - lets stop the current run and make the planned changes as the agent shall use the unified workflow at
> which the canvas allows access to any/all the necessary requested information - the model will be able to query, delegate, push-back etc.

* **Query:** whatever an agent asks to see on the project's canvas, it is given. The fold is what is shown without asking, never a wall. Each read is answered and
  recorded. What a role may **write** is unchanged, and the outside graders are not on the canvas.
* **Delegate:** it divides its part and hands the pieces down.
* **Push back:** it questions or asks for something to be included, and is answered ([unified-workflow.md](unified-workflow.md) 3.9).

**Forward only (2026-12-01):**

> The old/current Squad portal was based around pre-canvas architecture so legacy suport is not necessary - the plan is forward looking only

No old view, format or code path is kept beside its replacement, and no reader is built for data written before the canvas: a phase deletes what it replaces.
A switch that keeps a new capability off until it is measured is not legacy support; it goes once the measurement decides.

**One file, several writers (2026-12-01):**

> Lets park the single-file aspect (planner can reject this in theory) as its a need for the Canvas backbone support - it should be viable already but we need
> to run some more basic smoke prooving ground tests for this first. Consider and include into the backbone work

## Order of work

U0 and U1 (honest limits, uniform reads, the daemon and the engine) → U2 (faults and kept work) → the store → U3 (the plan as documents on the canvas,
deliverables as projections) → U4 (one delegation cycle) → orchestration → U5 (layers, temporary scopes, Sub0Canvas's viewer) with the whole record on the
canvas → U6 (micro-delegation), U7 (planning from code), U8 (the A/B shootouts and the T0 ceiling). Dependencies and deletions per phase:
[unified-workflow.md](unified-workflow.md) section 14. For one file with several writers, [many-writers-after-backbone.md](many-writers-after-backbone.md)
puts steps K1 to K4 first.

## Open

**The store** (`SUB0SQUAD_STORE=1`, off by default; today one store per attempt for the verdict and issues, and a daemon-written orchestration snapshot):

* One run store, with the daemon holding the run document (steps K1 and K2).
* The portal graph and the viewer draw from the orchestration layer; the status JSON stops being the graph's source once a test proves the two agree on a
  recorded workflow. A daemon-level test that the layer follows a running workflow.
* Only then may a scheduler subscription replace a direct call.
* The `control`, `test` and `bench` layers, and `sub0squad run coverage` reporting no model call, journal record or job that no canvas node reaches. Then the
  reply-file scan of `run coverage` is deleted.
* Per-section write claims in the fork executor ([section-write-claims.md](section-write-claims.md)).
* Alongside: the job journal onto Sub0Fabric's log, behind an option, after Fabric's protocol and transports.

**Evidence owed (owner-run or needing a real model):**

* A short T0 on the simple profile on the cases that exercise refusals and cut-offs (`half-written`, `undeclared-member`; `validation/tiers/run_t0.sh`),
  compared with the last cohort. The one intended change is that `applyReply` is all-or-nothing.
* One attempt with several turns opens in the Sub0Canvas viewer and *Trace across turns* follows an issue by `id`.
* A real attempt with compiler diagnostics at several places, to replace the converted `fixtures/golden` in Sub0Canvas (R-U1-4).

**One file, several writers.** The proving rungs run with scripted workers in `tests/test_single_file.cpp`. What they leave open:

| Open | Where it is mended |
|---|---|
| S3: two items contributing to one file are refused by the plan check ("editable sets must be disjoint") | steps K1 to K4, then block ownership |
| S4: a syntax fault in the composed page has no `file:line:` form, so it reaches no section | `src/fork.cpp` reading `script N, line L`, or `pageScriptSyntax` reporting `index.html:L` |
| S4: a section that parses but throws passes the web gate, which never runs the script | the web gate, and tester guidance to run the inline script on the fake DOM (`tests/data/ladder/page-run.test.mjs`) |
| A planner cannot decline or question a requirement (GW22) | the planner: say which, why and what it proposes; the owner answers |

## Done means

The store holds the run, the portal and viewer draw from it, every activity is reached by a canvas node, the old side files and portal are deleted, and the
evidence above is recorded in [LAYERED_DOCUMENT.md](../LAYERED_DOCUMENT.md) with every regression named.

## Environment and constraints

[STATUS.md](../STATUS.md) sections 6 and 7 and Sub0Canvas `AGENTS.md`. A change to the library is made there first and pushed before the change here that needs
it; CI fetches its `main`.
