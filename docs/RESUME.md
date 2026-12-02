# Resume here (2026-12-02)

**Start with section 4**: where the current test stands and the order of work. Sections 1 to 3 are the proving ladder and the tier work as they were on
2026-11-23, when that work was paused (its brief: [sessions/tier-work-resume.md](sessions/tier-work-resume.md)). The owner's goals and ways of working are
[PROJECT.md](PROJECT.md): prove the harness builds projects from a bare request with local models, and nothing leaves the machine unless the owner asks for
that run (frontier stays OFF). Earlier versions of this page are in git history ([ARCHIVE.md](ARCHIVE.md)).

## 1. The proving ladder

Each rung is run only once the rung below passes; a larger project waits until the calculator is achievable.

| Rung | What one run is | Where it stands (2026-11-23) |
|---|---|---|
| **Hello world** (new lowest bar) | `sub0squad do "Write a hello world app in C++"` through the planned process | First run failed every attempt on a harness defect, now fixed (section 2). Passed on 2026-12-01 with a hosted model ([the smoke](sessions/canvas-backbone-adoption.md#outcome-phase-2-2026-12-01)); **not yet re-run on a local model**. |
| **T0** | One worker, one seeded edit on the reference calculator (`validation/tiers/run_t0.sh`, `gate_t0.py`) | Not passed. Last full cohorts: 73/78 within budget (legacy visible-range arm, `fd4d8eb`) and 69/78 (default think-plan-act, `7ec8209`). The failures are in the whole-engine cases: wrong-approach and skeleton 1/3, write-feature 2/3. |
| **T1** | One worker builds the whole calculator against the owner's tests (`run_tier.sh <repo> 1`) | Closed: it needs a T0 PASS. Forced runs are diagnostic only ([T0_LAYERS.md](T0_LAYERS.md) 2.4). |
| **T2** | The same plan with forked sections | Closed behind T1. |
| **Clean slate** | The scientific calculator from the request alone (planner, testers, developers, integration) | The 2026-11-20 run (`out/runs/calculator-e2e-20261120-161815`) built and passed 16 tests, but it shows the two design gaps in section 3. |

**T0 in detail.** The run defaults to the **simple** profile: the fixture plan, one Canvas worker, think-plan-act (`SUB0SQUAD_THINKPLAN=read-handoff`),
no ladder past the worker's turns. `T0_PROCESS_PROFILE=legacy` replays the broader worker policy; the two profiles never share an output directory.
The simple profile has **not yet had a full cohort**, and its token calibration is separate from the legacy one. Commands, the isolated operator
session and the watch tool: [DEV_SETUP.md](DEV_SETUP.md#isolated-t0-and-t1-operator-session). The design of the tree, the modes, the token
accounting, the edit-address shootout and the golden retry paths: [T0_LAYERS.md](T0_LAYERS.md). The history of the 2026-11-18 iteration (early stop,
half-written cut-off hint, undeclared-member/-many, the thinking A/B): [BLOCK_PROVING_GROUNDS.md](BLOCK_PROVING_GROUNDS.md).

**What thinking showed (2026-11-18/19).** Before then, every T0 and T1 run had thinking off. With it on, undeclared-member and undeclared-many went
10/10 in 2 or 3 turns, against 1/5 and 5/5 without. But the 35B drafts the whole code inside its reasoning, so on larger edits the thinking ran to its
cap and was thrown away. That is why think-plan-act is now the default: hidden thinking is followed by a visible plan with no code, then an act turn with
thinking off. The open arms (bounded options, a short thinking budget, presence 1.5, compact repair context, scratch checks) are in the
[canvas reasoning brief](sessions/canvas-reasoning-workflow.md).

## 2. Fixed on 2026-11-23: the harness assumed a library

The C++ harness's CMakeLists declared a `calc` library from every `src/*.cpp` except `main.cpp`. A hello world has only `main.cpp`, so configure
failed ("No SOURCES given to target: calc"). The tester could not change the harness's file, so all five attempts of its one item failed. Now an
app-only project gets an INTERFACE library (`src/cpp_templates.cpp`). I checked it by hand on that run's workspace: the tester's test fails on the stub
and passes on a real hello world. No unit test covers it yet (BACKLOG).

## 3. The design direction the owner set on 2026-11-23

Recorded in [BACKLOG.md](BACKLOG.md), "Now: the proving ladder and reasoned workflow decisions":
1. **A reasoning or evidence step in each workflow decision**, not a hard limit. The planned process's `--min-speedup 2.0` bar sent the calculator's
   planner round 8 turns and still ended at 1.31x, and the same bar would split a hello world. A threshold becomes evidence for a recorded decision.
   (Since 2026-12-01 the bar is the smaller of 2.0 and 0.75 times the slots, and there is none on one slot. The reasoned decision is still to build.)
2. **A test plan before tests.** In that run the CLI tester was accepted with 3 tests and nothing asked whether more were needed. Plans per area (code,
   tests, interfaces, and others the agents raise) are living documents, revised as work lands and checked before the project is accepted.
3. **Hello world first, then the calculator, then larger projects.**

Earlier direction still in force: no pre-built plan or reference in the harness ([CLEAN_SLATE.md](CLEAN_SLATE.md)); repairs are edits, not
regenerations; every change to how the squad works is an A/B on the same seeds ([EXPERIMENTS.md](EXPERIMENTS.md)).

## Design-first work: where it stands (2026-12-02)

The design and its slice order: [sessions/design-first.md](sessions/design-first.md), with "as built" notes under each part. **No built-in process uses any of it,
so a real run is unchanged.**

| Piece | State |
|---|---|
| `design.md` projection, `mock-designer`, planner `--design` and its check | Built and tested. |
| `llm-designer`, with `--directives` and `--core` | Built and tested on recorded replies. Two real trials without those flags; none since. |
| Nested marker regions, region claims, claim-checked commit (Sub0Canvas) | Built and tested. |
| One-page skeleton; the shared page (claims, renewal, release, region line edits, failure owner) | Built as library calls. Nothing in a run calls them. |
| Test-name ratchet (`--ratchet 1` on a gate) | Built; no process passes it. |

**Next, as one piece of work:** many jobs writing one page, end to end. It is the canvas-target switch (the rest of L2) and then M1: the planner's region items,
the web harness's plan check, fork sections inside a region, and `test_workflow` scenario `three-leaves-one-page`. After it: S1 scoping, P1 prompt lineage,
D3 card review, the rest of D4, D5 push-back on tests, D6 rounds after green, and the rating kit.

**Resequenced (owner, 2026-12-02: many writers may wait for the backbone):** [sessions/many-writers-after-backbone.md](sessions/many-writers-after-backbone.md).
M1 is not built on the file harness; backbone steps K0 to K4 (region folds, one run store, the run document held by the daemon, acceptance as a revision, faults
to regions) land first. R1, S1, P1, A1's rest, D3 to D6 and the rating kit go ahead. Six owner choices are open there, each with a default.

**Folding, which the many-writers work rests on:** Sub0Canvas [FOLDING.md](https://github.com/CraigHutchinson/Sub0Canvas/blob/main/docs/FOLDING.md) (detail levels,
one view for one file or many, pluggable sources, errors shown inline). It names what this repository will have to change: its fold-line parsing, the
`path:line` text round trip for issue focus, and calls to the older view functions.

## 4. Priority order for the next session

**The browser OS request, from the next run on (owner, 2026-12-01):** the "Bijan Browser OS v2.7" prompt, kept word for word in
[requests/browser-os.txt](requests/browser-os.txt). It replaces the earlier request; the runs described below used the earlier one, so their results do not
compare directly with later ones. Its "single script" gets no special building yet: one file with several writers is backbone work, behind smoke tests
([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md), "One file, several writers").

**Where the 2026-12-01 browser OS test stands:** no deliverable yet. Three hosted-bridge runs found harness faults (the last two: a one-line stub made an
unsatisfiable section declaration; a plan size limit refused all 8 planner turns), each fixed with a test. A first run on the local engine (Inkling 2 Mini,
one slot; run data under `out/`, not committed) planned on its second planner job and was cancelled; what it had shown is in the unified workflow's
section 2 (the run's 24,000 tokens never reached the planner, which capped replies at 7,000 then 3,500; READ requests the planner does not offer; testers that
could not read the module they test).

**The second local run ("local2", the earlier request, code `fa812d0`, owner-cancelled after about 220 minutes)** planned 20 items in 14 minutes; 19 were
accepted, the file manager was not, and integration never ran. **The page does not work:** its accepted `index.html` still holds the outline's forward
declarations (`function openApp(appId);`) and a C++ `#include` line, so it fails to parse; with those removed it parses but is blank (an empty style block, nothing
called at load); its gate passed on word checks. What it showed, as rows: GW23 (built the same day: the outline's fixed 1,500-token limit, the C++-style expansion of a page's outline,
a gate that never parsed the script), GW24 (the outline-then-delegate workflow for a page, parked), GW25 (a developer's concern reaches no one; conflicting
accepted test suites). A record (the squad's state, the merged project, the checks, screenshots) is kept locally, outside the repository.

**Later on 2026-12-01 (pushed; the suite passes):** the page outline and gate faults the local2 run showed were fixed (GW23, rows 99 to 101); the planner's live
reply shows in the portal (row 98); the single-file smoke rungs S0 to S4 run with scripted workers ([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md),
"Smoke rung results"); S1 as specified failed because Sub0Canvas expanded an `.html` outline as C++, was mended there and pinned (rows 102 to 103); the first small runs on
the local engine (a counter page) found three page faults, mended and checked (GW27, rows 104 to 106), and a test that cannot pass costing two fork attempts while three
sections' concerns went unread (GW29, with GW25). Backbone phase 3 steps 1 and 2 (the verdict, then the issues, through a `Store` with a canvas-events-1 file sink; `SUB0SQUAD_STORE=1`) are built, off by default. Small groundwork rows landed: GW3, GW7a (unknown workflow id on `wait`), GW7c (`down` ends every running workflow and job, and says which), GW7e and GW10 (the topic test: the code names no project, an allowlist that can only shrink). Groundwork rows built in whole or part on 2026-12-01 and 2026-12-02: GW16 (`run coverage`, report only), GW7b (compact `project status`), GW7d (`preflight`), GW8 (off-machine engines refused without `--allow-off-machine`), GW9 ("not reported" against "unreachable"), GW12 (rung L0, `test_ladder`), GW5 (a 502 at the planner pinned), GW26 item 9; backbone phase 3 step 3 (the `orchestration` layer, with a reader that agrees with it) and the review in [reviews/2026-12-01-backbone-step3.md](reviews/2026-12-01-backbone-step3.md). The full suite is 52/52; it failed `test_planner` once under `-j2` and passed on every rerun alone and in parallel, so a rare timing flake there is not ruled out. Design directions recorded, not built:
what the run does not say (GW26), the layered, iterative planning workflow (GW28), blocks by content and incremental discovery (Sub0Canvas `BLOCK_DISCOVERY.md` 4.8). The
local records of the two big and two small runs are kept outside the repository. The long validation runs wait until the backlog is nearly done (owner).

**2026-12-02 (pushed; the suite passes, 52/52):** more groundwork rows closed in whole or part. GW26 items 1 to 3 and 6 to 9 (what an acceptance checked, fork counts, skeleton finishes, the integrator note, resume refused across builds, `checkedBy` and the unverified-acceptance line); GW8 in full but for shipped profiles (`offMachine` in `agent.json`, `fork.json`, the ledger and the report, and `--engine NAME` from `<state>/engines/NAME.profile`); GW7d (`preflight` reports a hung daemon); GW12 (rung L1 as pending data); the portal page reads the orchestration layer in a node's panel; review decision D5 (status replies read as JSON through `statusEntries`). **Still open, in order of the backbone:** the portal graph and viewer drawing from the orchestration layer (D2), `run coverage` from deleting the reply-file scan of `run coverage` once old saved runs no longer matter (D3: every executor and the planner write `calls.ndjson` now), per-section write claims in the fork executor, the Sub0Canvas front door (F1, owner decisions open), GW9's neutral snapshot, GW12 L2 to L3 and the faulted daemon runs, GW13 (the I classifier and `paused`), GW25 and GW29 (a concern reaching a person), GW26 items 4 and 5, GW5's remaining fixtures. `test_e2e` failed once under `-j2` and passed alone: load, not ruled out as a timing flake. **Fixed after the run (2026-12-02):** `SUB0SQUAD_STORE` reaches jobs; in one-file assembly a local `fetch` or Worker now leaves a served site with a warning, `defer`/`async` scripts keep their meaning (as `data:` URLs) and an unresolved relative import fails; the web plan check requires the page to depend on every module's item, and any developer item on those its card says it imports from. The browser OS run was stopped at the owner's request with 7 of 14 items accepted, to restart the engine with two slots. **Engine since 2026-12-02:** Basalt 0.5.7, Inkling 2 Mini on port 8092 with two slots of 32,768 (`basalt serve ... --max-context 65536 --kv fp8 --vision dynamic --spec 1 --parallel 2`; 78,848 does not fit). Two requests at once decoded at about 19 tokens a second each, against about 33 for the one-slot server. Basalt 0.6.0 loads but crashes on its first request (`inkling2 experts_gate_up: the experts' formats or shape`). `scripts/run-request.sh` defaults to the two-slot engine. Newer upstream Basalt and llama.cpp main may help; neither is built or measured here.

**The two-slot browser OS run (2026-12-02, Inkling 2 Mini, build `11e1212`, about four hours): all 14 items accepted and integration passed; the page opens
from disk but falls short of the request.** Seen in headless Chrome: five windows, a moving wallpaper, and both games respond to real key presses; no page
errors were reported by the probe. **Gaps the gates did not see:** all five windows open stacked at the top left and cannot be dragged (no move handler);
closing a window and reopening it from the taskbar gives an empty window; the "GTA clone" is a straight road with no city, and its speed never falls on its
own; the delivered `index.html` carries its own `boot`, while the tested `src/main.js` is accepted yet never adds the taskbar. So the shell and page tests
check too little: nothing exercises close and reopen, and nothing ties the page to the module it was tested as. **Next:** a design for gates that drive the
built page (not designed). Capture recorded 146 model calls in 22 files (3.8 MB), one with an error. The plan dependency rule held. The record is kept
locally, outside the repository.

**Next before F1 (owner, 2026-12-02):** [sessions/traceability-f1.md](sessions/traceability-f1.md): capture on by default, gaps T1 to T5 first, then the storage layout and lifetimes.

**Decisions answered later on 2026-12-02** (front door section 11, unified workflow section 17): GW13 (retry, then pause) and GW22 are now to build; F1 may start. A real counter run on Inkling 2 Mini passed its gates with a page that was blank from disk; web integration now writes `standalone.html`. Saved runs are copied to a local records folder, so the `run coverage` reply-file scan may go. **What the open items waited on before those answers:** owner decisions: the Sub0Canvas front door (seven of eight open), GW13's `paused` default (decision 1), GW22 and the single-file assembly. A second engine or a real-model run (which an agent does not start): GW9's neutral snapshot and client floor (the engine calls run in the agents' processes, so a floor needs job metrics first), GW12's faulted daemon runs on a model, the new browser OS run. Design before code (GW29's early dispute is built behind requests, by a named-test-file rule, unproven on a model): per-section write claims (designed in `docs/sessions/section-write-claims.md`; the claims API needs one writer per section, and the fork shares one store), GW25's remainder (a developer's concern is answered by the planner and raised as a proposal, behind requests; the contradiction check is not built), GW26 item 5 (designed in `docs/sessions/contradicting-suites.md`: a static literal-vs-literal check behind requests, one question open), GW12 L2 and L3 (the slot model, designed in `docs/sessions/slot-model.md`, behind the U2 grain lever). Mechanical and still open: GW5's pack-class and invisible-module fixtures (their seams are not named in the code), and deleting the reply-file scan of `run coverage` once old saved runs stop mattering.

**The next milestone is the Canvas backbone (owner, 2026-12-01)** ([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md)), **which
includes the Canvas viewer as the backbone of the portal view**. The viewer part is designed as the front door
([sessions/canvas-front-door.md](sessions/canvas-front-door.md); its work by phase is in [BACKLOG.md](BACKLOG.md)). None of the viewer part is built; seven of its eight
owner decisions are open.

**The one plan (2026-12-01), ahead of the list below:** [sessions/unified-workflow.md](sessions/unified-workflow.md) resolves all of the owner's concerns of the day
as one package and is merged into the backbone phases ([sessions/canvas-backbone-adoption.md](sessions/canvas-backbone-adoption.md), "The consolidated order").
Of its section 15 groundwork, **built later on 2026-12-01**, the local run having been stopped (its results kept under `out/`): GW18 (any project file can be
read), GW17a to GW17c (push-back wording in every stance but `closed`; a tester's request answered by the planner, off by default), GW19, GW20, GW1a, GW1b, GW4
and GW2. Each row of section 15 says what was built and what was not. **No real-model run has used any of it.** The other early packages serve the owner's next priority
([sessions/generic-harness.md](sessions/generic-harness.md): no project-specific assumptions, a reported ceiling with justified serial, a safer and cheaper daemon
workflow). The open owner decisions are its section 17. It changes how items 2 and 3 below are reached. Detail it builds on:
[sessions/living-delivery.md](sessions/living-delivery.md) and [sessions/plan-decomposition.md](sessions/plan-decomposition.md).

1. **Hello world end to end.** Add a test that configures an app-only workspace, run the request through `do`, and grade it. Fix what it finds the same
   way: a defect in the harness is fixed in the harness, and the model is never asked to work round it.
2. **The reasoned decision step for planning size**, so hello world is not forced into parallel items. Then the test-plan step for testers.
3. **A simple-profile T0 cohort** on a fresh output directory, with the calibration kept apart. Work the whole-engine cases through the cases they
   require (write-engine, replace-function), using the canvas reasoning brief's arms.
4. **T1** once T0 passes, then T2. Then the 9B on T0.
5. The tracked workstreams in [BACKLOG.md](BACKLOG.md) (issues 2 to 7): the manager-led second attempt, workflow extension seams, prompt
   restatement, unary-minus proving grounds, the calculator receiving case.

## 5. Engine and host

**On 2026-12-01 on the Windows host** port 8092 is a local OpenAI-compatible server (not `llama-server`) running Inkling 2 Mini, started outside these sessions:
one slot, a 94,208-token context,
the thinking returned separately from the reply, and about 40 tokens a second in that day's run. It is shared: query it only. The name to pass is
`--engine inkling=http://127.0.0.1:8092/v1,model=Inkling 2 Mini,ctx=94208,slots=1` (quote the whole value).

**On 2026-11-23** the 35B (`Qwen3.6-35B-A3B-APEX-I-Compact.gguf`) ran on `llama-server` on that port, alias `qwen35`: `-c 131072 -np 4`,
`--reasoning-budget 2048`, `--jinja`, flash attention, q8_0 KV cache, `--sleep-idle-seconds 900`, and sampling defaults of temperature 0.6, top-p 0.95,
top-k 20, presence 0. The owner's goal for the ladder is that the 35B is the minimum bar. Model-specific guidance (the card's sampling,
`enable_thinking`, templates) belongs to Sub0LlmEngine (`docs/MODEL_BEHAVIOR.md`). Another session owns tuning the llama configuration. A 9B is
downloaded for T0 once the 35B passes.

## 6. Rules that still bind

The owner's standing rules are in [STATUS.md](STATUS.md) section 6, and that list is complete. In short: STOP AND ASK before downloads or installs,
credentials, the final project name, enabling frontier, and changes to Sub0Pipeline or Sub0Pub. Commit as you go; push and merge done work. One
CPU-heavy job at a time. Report only what was observed. An experiment switch reaches a job only when `src/shim.cpp` passes it through (a lesson from
2026-11-18). One `run_t0.sh` loop at a time (it takes a lock).
