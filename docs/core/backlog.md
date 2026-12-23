# Backlog

Open work only, one place for each item. **Done work is in `git log`; direction is in [project.md](project.md); open owner decisions are in
[status.md](status.md#4-open-owner-decisions).** Consolidated 2026-12-23 from the earlier lists, the [review ledger](../sessions/squad-review-2026-12-23.md)
and the [rule audit](../sessions/harness-rule-audit-2026-12-23.md) (ids in brackets; the case for and against each is there).

## Next phase, in order

Before adding a rule, find the cause in the run's evidence and ask whether an existing rule is the fault.

| # | Change | Why | Proof | Needs |
|---|---|---|---|---|
| 7 | **What is left of language and project rules as kit data:** stub and import forms (`checkWebScaffoldImports`, `stubPromisedNames`: adoption step 8); JavaScript mend patterns (G13: no web mend has fired, and `add-section` is unproven on JavaScript); the overseer's fatal signs and guidance (L21: only under `--ask`); the web kits' style preferences (K04: a prompt experiment, needs a model) | A new language still needs C++ for these | Kit fixtures; census | 11 |
| 11 | **Canvas views replace every fixed cut** ([adoption programme](../sessions/canvas-view-adoption.md), steps 1 to 10); with it, bound the design brief (revise, not append) and give workers whole included files (T02: 7,000 and 1,500 character clips) | D16, T02, T06, T07, T08, G12, Q05. Done: the call record, the composite and edited sources, `@plan/`, one union of accepted work | That brief's measures; most rows need replays and then a paired model run | Canvas API named per step in that brief |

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
  changed-files selector; CI toolchain update and a declared compiler floor (owner decision, issue #19); split `test_workflow.cpp`; flakes (`test_planner`,
  `test_loop_cases` 12.11); a regression fixture for a refused runner thread (row 146).
- **`test_idle` under load** counts voluntary and forced context switches together; only voluntary ones show a polling loop. Needs
  `Sub0Platform`'s `ProcessUsage` to report `voluntarySwitches` and `involuntarySwitches` apart; the test then holds the voluntary count to the same limit.
  An exclusive lease was weighed against it: it delays every other holder and still cannot keep processes outside the lease off the machine.
- **Sibling repositories:** Sub0Canvas gaps ([unified-workflow](../sessions/unified-workflow.md), [front door](../sessions/canvas-front-door.md));
  `Sub0Platform#1`; `Sub0LlmEngine`, `Sub0Pub` and `Sub0Llm` CI failures.
