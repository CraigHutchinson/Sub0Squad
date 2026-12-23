# Backlog

Open work only, one place for each item. **Done work is in `git log`; direction is in [project.md](project.md); open owner decisions are in
[status.md](status.md#4-open-owner-decisions).** Consolidated 2026-12-23 from the earlier lists, the [review ledger](../sessions/squad-review-2026-12-23.md)
and the [rule audit](../sessions/harness-rule-audit-2026-12-23.md) (ids in brackets; the case for and against each is there).

## Next phase, in order

Before adding a rule, find the cause in the run's evidence and ask whether an existing rule is the fault.

| # | Change | Why | Proof | Needs |
|---|---|---|---|---|
| 1 | **Let a plan review give work to a module that does not exist** (an `unowned` blocking finding adds it); re-measure designer refusals since row 188 before mending unknown needs | A reviewer can demand what no role can do: calc-11 asked five times (M22, D06, row 188) | Scripted review reply; refusals counted over the next runs | none |
| 2 | **Split `planner.cpp`** into per-module, single-document and review units with one builder for the plan-review request; then **review after polish**, keeping the earlier plan if polish adds blockers (V16) | One function of about 1,200 lines holds two engines, so fixes land on one of them (V01 was that) | Add the per-module path to the prompt census first; bytes identical across the move | none |
| 3 | **The daemon says what it could not do:** check the writes of `plan.json`, mends, loop script and enhancement base; `project retry` closes the node's own blocker requests; a harness-fault pause of a root step gets a bare route; a job cancelled by `down` keeps its attempt number; `project wait` does not exit 0 for `paused` | Silent failures, and recoveries that need hand work | Daemon cases with an unwritable path, and each verb | none |
| 4 | **Plan review converges and is proven:** the default process reviews its plan; dropped `FINDING` lines are logged or asked for once; the parallelism bar becomes advice after one ask; a kept signature yields to a request that names the function; `plan-review.json` marks polish rounds | Unreviewed default plans had hollow acceptance; the stops are unmeasured (V14, V19, M17) | Replay recorded review rounds; cost on the small request | 2 |
| 5 | **The harness derives what it already knows:** `gate.minTests` is not asked of a model; a developer's card includes its tests on every path | About 1,100 mends and refusals for numbers the harness overwrites (M01, M11) | Recorded plans; census | none |
| 6 | **Passing work and small suites:** never set aside the only test of a contract statement; one near-pass rule with a low floor; one plain retry before an interface gap rewrites the card; a rewritten card is checked against its worked examples | L13, G06, L06, S06 | `test_judge`, `test_loop_engine` cases | none |
| 7 | **Language and project rules become kit data:** page-markup module names, source path per module, stub and import forms, mend and hint patterns, overseer guidance, triage blueprint; widen the page-test refusal; the kit brief and the test audit say the same about waiting | Web rules apply everywhere while C++ and Python lack their equivalents; a new language needs C++ (D10, K03, K04, M16, M15, L21, T09, G13, L14, M24, Q08) | Kit fixtures; census | none |
| 8 | **Type the decision record** (action, reason, revision) and read root `done` predicates as parsed terms | State is inferred from strings and from searching JSON text | Workflow tests unchanged; a combined-predicate case | none |
| 9 | **Validator rules that fit any project:** rank sources by what failures name and by imports, not by one past project's file names; one product-tree walk | Ledger R13, R14 | Scripted validator run | none |
| 10 | **A bad part costs only itself:** the session executor keeps the good edits; a stray file is dropped and recorded; a validator retry sees its reply; a module with nothing to export is allowed; the entry module is chosen by who wires, not by order | T01, G01, Q07, V05, V07 | Gate and adapter tests | none |
| 11 | **Canvas views replace every fixed cut** ([adoption programme](../sessions/canvas-view-adoption.md), steps 2 to 10); with it, bound the design brief (revise, not append) and give workers whole included files | D16, T02, T06, T07, T08, G12, Q05 | That brief's measures | its own steps |
| 12 | **What delivery claims is exercised:** journeys past the runner's limit are reported, not dropped; one proved, failed or not-exercised row per observable; reachability means use, not import; the fake DOM's `getElementById` returns null for what nothing made; a browser that cannot start is an infrastructure verdict | A report can say more than was checked (Lylat run-2, flight slice) | Runner and kit-helper tests | 7 |

## Proofs that need a model (each on the owner's request)

A module-planned run since the planner changes of 2026-12-23; qwen elements E2 to E7 ([qwen-element-tests](../proving/qwen-element-tests.md)); real `iterative`
runs and T0, S0 to S4 ([experiments](../proving/experiments.md)); the scope lever's three levels; the list in [status.md](status.md#2-not-yet-verified-on-a-real-model).

## Programmes with their own briefs

- Phase order and groundwork items: [unified-workflow](../sessions/unified-workflow.md). Loop increments B and C: [loop-core](../architecture/loop-core.md).
- [design-first](../sessions/design-first.md), [verification-shape](../sessions/verification-shape.md), [on-demand-context](../sessions/on-demand-context.md),
  [visual-evidence](../sessions/visual-evidence.md), [delivery assurance](../sessions/generalised-delivery-assurance.md),
  [canvas backbone](../sessions/canvas-backbone-adoption.md), [many writers](../sessions/many-writers-after-backbone.md),
  [multi-engine](../sessions/multi-engine-backbone.md), [portal access](../sessions/portal-access.md),
  [engine registry](../sessions/engine-registry-integration.md), [3D production](../sessions/3d-production/production-roadmap.md).

## Kits (owner, 2026-12-14)

Kits are data over built-in runners ([kit-core.md](../architecture/kit-core.md), [kits and parts](../architecture/kits-and-parts.md)). In order: planning with
kits and parts (per node, reusing work); a terminal app kit (pseudo-terminal, with the OS sandbox and `cpp/library`); more web app kits; a windowed app kit;
kit versions side by side. External kits and parts need an explicit flag and user-defined trust
([rules](../architecture/tool-box.md#in-house-first-owner-2026-12-14)). Then: [Windows verification](../sessions/windows-verification.md) and the
[kit designer](../architecture/kit-designer.md) follow-ons.

## Later

- **Workflow:** carry a slice's findings, decisions and requirements into the next; guidance that changes behaviour amends the card; concerns on a passing
  attempt are read; disputes of one clause are capped; a reply with no file says so on retry; repeated replies are detected and a retry sees a short pass
  history; an end marker may be implied; the planner triages a node that keeps failing.
- **Tooling:** `sub0squad metrics`, `--json` on `project wait`, agents raising inbox requests; a portal view for the human-engine inbox; remote portal remainder.
- **Capability:** drive and look at a running app during review; a sandboxed browser distribution; an asset library; the
  [tool box](../architecture/tool-box.md); the [prompt composer](../architecture/prompt-composer.md) (awaits the owner).
- **Hygiene:** `printf` to `std::print`; prompt prose still in code ([inventory](../proving/prompt-remnants-2026-12-21.md)); a tests-to-files map with a
  changed-files selector; CI toolchain update and a declared compiler floor; split `test_workflow.cpp`; flakes (`test_planner`, `test_e2e`, `test_idle`,
  `test_loop_cases` 12.11); test directories left behind; a regression fixture for a refused runner thread (row 146).
- **Sibling repositories:** Sub0Canvas gaps ([unified-workflow](../sessions/unified-workflow.md), [front door](../sessions/canvas-front-door.md));
  `Sub0Platform#1`; `Sub0LlmEngine`, `Sub0Pub` and `Sub0Llm` CI failures.
