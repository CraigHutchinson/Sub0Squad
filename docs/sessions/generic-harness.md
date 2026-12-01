# Follow-up session: a harness with no project-specific assumptions

Status: open (written 2026-12-01). **Next priority** (owner), ordered in [unified-workflow.md](unified-workflow.md), the one consolidated plan of the day:
parts A and C are its phases U0 and U1 and groundwork GW1 to GW10 (first, now); part B's design is its section 7.3 (built in U4) and its T0 proving is U8. That
design supersedes this brief's Steps and Done means; this brief keeps the owner's words, the topic and size inventory (A) and the table of daemon-driving
mistakes (C). Backlog: [../BACKLOG.md](../BACKLOG.md) "Next priority". Related: [plan-decomposition.md](plan-decomposition.md).

## The owner's request

> Make it next priority from this work to remove project specific assumptions from the sub0squad harness - including sizing, scope, topic etc. For the test
> and split instead of having a desired parellism have the model report it's own derived ceiling as a hard limit etc. This will be a separate exercise for a
> T0 tier proving test to devise a mechanism that extends parellism on larger works but hello world falls into a justified-serial mode etc.
> Also improve our agentic workflow for the daemon to avoid mistakes and make token efficient.

Added by the owner the same day:

> We could also consider that the Hello World sample could be panellised via micro-delegation of work. So for example one agent writes the `int main(){}` one
> writes the `str = "Hello World", one job writes the "return ..." etc. This is an extreme, fragmented, fast case of what actually occurs in a larger project -
> so getting the delegation/split/canvas workflow working at this fine/small case could infact be a valid proving ground. This would need introducting a
> lever/slider a system promp level for size-delegation. This would normally be auto-derived by a plan agent but the lever could be pushed for the test towards
> the point of considering delegation on a line-by-line basis, and in some places to parts of a line which is semantically the same just this actually could
> flag some early deficiencies.

So the two hello world modes are one mechanism: the lever left automatic gives the justified serial mode, and the lever pushed by the test gives
micro-delegation. Design: [living-delivery.md](living-delivery.md).

## Goal

Three pieces of work, each landing on its own:

* **A. A generic harness.** Nothing in the shared code knows a topic (the calculator), a scope or a size. What is specific to a fixture lives with the
  fixture (a blueprint, a test) and the shared code reads it from there.
* **B. Parallelism reported, not wished for.** The planner is no longer held to a desired speedup. It reports the ceiling it derives for this work, with its
  reasons, and that ceiling is a hard limit on how far the work is run in parallel. Proving it is its own T0 exercise.
* **C. An agent workflow around the daemon** that is hard to get wrong and cheap in tokens.

## What is known

### A. Assumptions found on 2026-12-01

A starting inventory from a text search, not an audit: the first step is to make it complete.

| Kind | Where | What |
|---|---|---|
| Topic | `src/cpp_templates.cpp`, `src/web_templates.cpp`, `src/py_templates.cpp` | calculator references, tests and stubs (47, 32 and 31 lines mention it); decide which part is a fixture and move it out of the harness |
| Topic | `include/sub0squad/calculator_spec.hpp`, `src/calculator_spec.cpp`, `clarify.cpp` | calculator questions and specification in shared code |
| Topic | `src/harness_cpp.cpp` (integration) | integration runs `build/calc_cli` with `'2^3^2'` and reports a calculator application |
| Topic | `src/triage.cpp` | routing to a blueprint; `asksOnlyForCalculator` (added 2026-12-01) is a word allowlist that is itself calculator-specific. A blueprint should be asked for by name, or declare what it claims |
| Topic | `src/triage.cpp` | the complexity score is a word list ("scientific", "matrix", ...) |
| Topic | `src/planner.cpp` | the prompt teaches with a calculator example |
| Topic | also `harness_web`, `harness_py`, `harness_common`, `scenario`, `plan_checks`, `cli`, `fork`, `first_use`, `blocks`, `mends.hpp`, `contract.hpp` | smaller mentions; classify each as behaviour, example text or comment |
| Size | planner prompt | "under about 2500 tokens", cards of about 1500 tokens, prose of about 450 words |
| Size | `src/agent_card.cpp` | an included file is cut at 7000 characters (it hid 15 of 41 tests in one run) |
| Size | planner checks, near-pass repair | test counts and thresholds (350 plus 30 per test; 10 tests or 15 %; 70 % failing on stubs) |
| Size | `src/planner.cpp` reply limit (about line 257) | the planned process passes the planner no `--max-tokens`, so a run's 24,000 is ignored and a reply is capped at 7,000; on a reasoning model the reasoning counts too. First local run (Inkling 2 Mini, 2026-12-01): turn 1 cut off |
| Size | `src/planner.cpp` edit turns (about line 363) | capped at 3,500 tokens; the same run's later turns were cut short or empty of any plan |
| Scope | `src/process.cpp`, `registry/processes/planned@1.json` | `--max-turns 8 --min-speedup 2.0` |

[plan-decomposition.md](plan-decomposition.md) has a longer table of hard limits and proposes a token count as a lever that REQUESTS division. Use it; do not
make a second table that can disagree.

Seen in the same local run and not a size: in four of 8 turns the model asked to read part of the plan (`=== READ: plan.json LINES a-b ===`, the squad's own
block form). The planner offers no read, so each was 'unreadable' and spent a turn. The planner job failed with no valid plan and was retried.

A limit that only guards cost or the host (turns, wall time, calls) may stay, as a named setting with its reason. A limit on how much detail or division a
plan may have is what goes.

### B. The parallelism ceiling

* Today the plan must reach `--min-speedup` (a Monte Carlo over unknown item sizes) or it goes back to the planner. Since 2026-12-01 the bar is at most 0.75
  per slot and there is none on one slot, which only stops it being impossible.
* Seen: a calculator planner spent 8 turns and ended at 1.31x ([../RESUME.md](../RESUME.md) section 3); a browser OS planner spent turns on a bar one slot
  could never reach. Every split in the saved hosted run came from the bar, not from the work ([plan-decomposition.md](plan-decomposition.md)).
* Wanted: the model states the ceiling the work supports (how many items can really proceed at once) and why, and nothing schedules or demands more than it.
  The effective parallelism is that ceiling, the engine's slots and the plan's ready width, whichever is least.
* **Justified serial** is a first-class answer: hello world should end there, with the reason recorded, in one planning turn.
* Not decided, and for the exercise to settle: how a reported ceiling is checked (against the dependency graph at least), what stops a model reporting 1 to
  avoid the work of dividing, and what moves the ceiling up as work grows (architectural blocks are one candidate).

### C. Mistakes made driving the daemon (all on 2026-12-01)

| Mistake | Cost | Mend to build |
|---|---|---|
| `project wait` on a workflow that does not exist waits the whole timeout | a run that never started was waited on | fail at once, with the known ids |
| `do` failed and the run script went on to wait | the same | a committed runner that stops on a failed `do` and prints its error |
| the running daemon or a `project wait` client held `sub0squad.exe`, the link failed, and `ctest` passed on the OLD binary | a false pass | tests depend on a successful link, or a preflight that refuses while the binary is in use; check what a stale binary reports |
| stopping a task left its children (waiters, the bridge) running | leftover processes, then cleanup by command line that once hit the wrong shells | `down` ends everything the run started; the bridge exits with its parent |
| `down` stopped the daemon and left the running planner job (and a waiter) alive (again at 2026-12-01 run stop: a fork job went on generating on the shared engine until it was stopped by hand) | the job could go on spending model calls; the binary stayed locked | `down` ends every job it started and says what it ended; a test with a job running |
| a commit made while `git push` ran its hook was pushed with it (HTTPS): the hook had checked the commit before it | an unchecked commit reached the public `main` (docs only; scanned afterwards, clean) | commit nothing while a push runs, or push by commit id (`git push origin <sha>:main`) from the runner |
| a command waited on standard input | hung tool calls | every runner closes standard input |
| `project status` and `wait` print long output | tokens on every look | a compact summary: state, items, turns, calls, spend, the last problem; details on request |
| the bridge's call budget was seen only when it ran out | a run stopped at 250 of 250 | show calls used and left in the summary |
| no preflight before a model run | failures found after calls were spent | one command that checks binary freshness, ports, engine reachability and the budget |

Built the same day: `cmake/CheckBuildCurrent.cmake` (the test `build_current`, which every test requires, and a preflight for run scripts) and
`cmake/CheckNotInUse.cmake` (before a Windows link: says the link will fail and which processes hold the program). The first row of the table about the
stale binary is mended; the rest are open.

Each is a missing rule in the sense of [../STATUS.md](../STATUS.md) section 6, "Self-mending": catalogue it in
[../INTERVENTIONS.md](../INTERVENTIONS.md) with a detector, a mend and a regression fixture.

## Steps

In [unified-workflow.md](unified-workflow.md) section 15, in order: the engine profile keys and the planner's derived reply budget (GW1a, GW1b; the local run
showed the run's 24,000 tokens never reaching the planner), the prompt rendered from derived values (GW2), the daemon mends of table C (GW7a to GW7e, with the
preflight for stale or contending runs), named engine profiles with the off-machine flag (GW8), telemetry (GW9) and the topic test (GW10). Behaviour, then prompts,
then size limits, each with a test seen failing first; the calculator stays a fixture and passes through the same generic path. Part B: the reported ceiling and
justified serial are designed in that brief's section 7.3; the T0 exercise on two sizes, same seeds, is its phase U8.

## Done means

* The topic test passes and the allowed list holds only fixtures and tests.
* No plan is refused, or asked to shrink, for its length or item count.
* On T0: hello world is planned serially in one turn with a recorded justification; the larger work is run wider than hello world, never beyond its reported
  ceiling; results are in [../EXPERIMENTS.md](../EXPERIMENTS.md).
* Each mistake in table C has a catalogue row, a detector and a test, or a written reason why not.

(Unchanged; the same criteria are part of [unified-workflow.md](unified-workflow.md) "Done means".)

## Environment and constraints

The standing rules in [../STATUS.md](../STATUS.md) sections 6 and 7. In particular: new capability is off by default; real-model runs are the owner's to ask
for; the engine on port 8092 is shared. Proving is on the local engine: the hosted-model bridge only when the owner asks for that run.
