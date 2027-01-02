# Backlog

Open work only, one place for each item. **Done work is in `git log`; direction is in [project.md](project.md); open owner decisions are in
[status.md](status.md#4-open-owner-decisions).** Consolidated 2026-12-23 from the earlier lists, the [review ledger](../sessions/squad-review-2026-12-23.md)
and the [rule audit](../sessions/harness-rule-audit-2026-12-23.md) (ids in brackets; the case for and against each is there).

## Next phase, in order

Before adding a rule, find the cause in the run's evidence and ask whether an existing rule is the fault.

| # | Change | Why | Proof | Needs |
|---|---|---|---|---|
| 7 | **What is left of language and project rules as kit data:** `checkWebScaffoldImports` (web-only plan check); JavaScript mend patterns (G13: no web mend has fired, and `add-section` is unproven on JavaScript); the overseer's fatal signs and guidance (L21: only under `--ask`); the web kits' style preferences (K04: a prompt experiment, needs a model) | A new language still needs C++ for these | Kit fixtures; census | — |
| 10 | **Requirements and module contracts:** phase 1 of the [requirements layer](../sessions/requirements-layer-2026-12-24.md#8-phased-plan), including [Lylat Qwen's override and stale interface evidence](../sessions/requirements-layer-2026-12-24.md#12-lylat-qwen-evidence-2026-12-28), effective-card handoff after assembly mends and evidence-backed dependency revisions under the graph owner's checks | One current contract and traceable standing prevent contradictory copies from being reconsidered in every review; repeated normalisation and impossible dependency changes are settled once | Recorded calculator and Lylat fixtures, then paired Qwen element calls | — |
| 11 | **Close the [adoption programme](../sessions/canvas-view-adoption.md#what-is-left)**: read a paired model run of the one view (executors, validator, reviewer) | Tokens, turns and repairs under the views are unproven | The paired run's `run_kpis.py` and `context_report.py` | A model run the owner approves |
| 12 | **What is left of the run's record**: the bundle as a rendering of a Canvas export (`layered-doc-1` holds items and not their bodies, so an export alone would lose the texts); role handover by inbox subscription; screenshots as items with their content id; the Python tools that still open a working copy (`gate.txt`, `verdict.json`, `plan.json`, `observation.json`, `contract.json`) asking `run_record.py` instead | One record of a run, findable by everyone who may read it; what stays a file is listed in `run_artefacts.hpp` | `test_project`, `test_golden_run`, `test_element_run` | Bodies in Sub0Canvas's export, for the bundle |
| 13 | **The front door on a large run** ([responsiveness](../architecture/portal-work-overview.md#large-run-responsiveness-2026-12-20)): an incremental source and read model, the heavy history rebuild off the request loop, work and evidence in pages, a responsive shell and inspector (Sub0Canvas) | The viewer must stay responsive while a source is rebuilt | A live run of many nodes and an archive, at desktop and phone widths, with measured refresh latency | |
| 14 | **Independent harness diagnosis** ([provisional brief](../sessions/harness-resilience-2026-12-24.md#independent-harness-reviewer-owner-2026-12-28-provisional)): scoped Canvas evidence, a read-only Qwen or Codex Terra/Sol reviewer, diagnostic reports linked to calls and revisions | A reviewer of the harness can see failures between roles that each product agent cannot | Recorded packet and response fixtures; bounded Qwen and Terra/Sol diagnostic comparison | — |
| 15 | **The [harness plan](../architecture/harness-plan.md)**: findings stages 5 to 8, context stages 5 to 8, the open faults of the audit and the Emberwake review by class, the experiments and their order | One index: status, evidence, shared module, offline test and dependencies of each item are there and not repeated here | As each item says | Its experiments need hosted runs the owner approves |

## Proving ladder (goal state)

The owner set this goal on 2026-12-24: one product proven on three models, then a larger one. Each run is compared with `validation/run_kpis.py` (keep the usage test's output as `accept.txt` in the run folder), and
each hosted rung needs the owner's go-ahead and cap ([claude endpoint review](../sessions/claude-endpoint-review-2026-12-24.md)).

| Rung | Product | qwen | Claude Haiku 5.5 | Claude Sonnet 5.6 | Gemini (`agy` 1.5.29) |
|---|---|---|---|---|---|
| 1 | The tiny calculator (`docs/proving/element-runs/request-calculator-tiny.txt`) | the gate (calc runs) | `asked` scope proven and accepted (`calc-haiku-13`, `-14`); full-polish/ambitious not yet: `calc-haiku-full-10` was built and validated with all 28 items accepted, then paused at the $10 cap in its enhancement round, which had re-opened 10 (2026-12-27); its product fails the usage test: a second ÷ clears the operator. Resumed and finished 2026-12-28, same fault. `calc-haiku-full-11` (fresh, `65cbb90d`): every behaviour check passed, validation failed on two added requirements that contradict (below). Planning-only qwen slice `slice-qwen-wiring-1` converged. `calc-haiku-full-12` (`02e42d13`) succeeded and passed every usage criterion, the first clean full-lever run; its independent review accepted it. `calc-haiku-full-13` (`e3f15031`) passed every criterion again ($0.66, 70% of passes rework). `calc-haiku-full-14` (`5f41121d`) passed too ($0.85, 60% rework), once the test read a button's accessible name ("+ Add" with a hidden sign) | after Haiku (cap $10) | proven: `gemini-4-hydrogen-low` (`asked` + `ambitious` + hardened smoke `calc-gemini-hydrogen-4`: 4/4 first-pass, 0 diagnostics, $0.43 notional), `gemini-helium-low`, `gemini-4-neon-medium` ([review](../sessions/gemini-endpoint-review-2026-12-26.md)) |
| 1 (windows) | The same calculator as a C++ Qt program (`docs/proving/element-runs/request-calculator-qt.txt`, usage test `calculator-qt.accept.py`) | after its web form | proven and accepted by independent review (`calc-haiku-qt-3`, 2026-12-27) | after Haiku | after its web form |
| 2 | Emberwake, a 3D rail shooter (`docs/requests/emberwake-3d.txt`; runs to 2026-12-28 used the Lylat Wars brief it replaces, in git history, so compare with care) | after rung 1 | after rung 1 | after rung 1 | `gemini-4-hydrogen-low` proven on `asked` (`lylat-gemini-hydrogen-1`: 22/22 accepted, 68/68 tests, 3/3 journeys, 0 diagnostics, $4.77) and `full-polish --scope ambitious` (`lylat-gemini-hydrogen-full-1`: 20/20 accepted, 61/61 tests, 5/5 journeys, 0 diagnostics, $3.10, one-shot 17m26s); `lylat-gemini-hydrogen-polish-1` (`--polish high`, `28b474dc`) proved `burst` contact sheets + 3D `craft` telemetry then paused in `validate` to preserve last 4% weekly quota; `gemini-4-neon-medium` (`lylat-gemini-neon-1`) completed `design` cleanly and paused in `plan` ready to resume after weekly reset ([review](../sessions/gemini-endpoint-review-2026-12-26.md)) |

**Order of runs on a rung (owner, 2026-12-24).** Haiku-class runs, with `--harness-diagnostics`, until the diagnostics and the clean-run bar are quiet;
then one Sonnet check and one Opus check, in that order. Larger models get a minimal set of calculator runs unless their findings justify more: the
cheaper model weeds out the harness's faults first. Every run is still reviewed by us, as before ([run faults as classes](#left-from-the-run-fault-classes)).

**Parked by the owner (2026-12-28): a reasoning-effort lever** ([K1](../architecture/harness-plan.md#k-cost-and-limits)), set by task and role (card drafting and audits are the candidates: hidden reasoning is about
three quarters of output tokens on Haiku, and `claude_bridge.py` ignores `enable_thinking: false`). Not before the current variables settle.

**Prompt cache layout on the Claude bridge** (Opus design review, 2026-12-28; owner: backlog, not now). Savings are the CLI's API-equivalent US$ per calculator
run, calc-haiku-full-12/13/14 (US$1.15 / 0.66 / 0.85). No measurable time gain on Claude.
- A. Done (the five-minute lifetime is asked for, `claude_cli.py`). Open: confirm on a Haiku run that cache reads do not fall by role
  (`SUB0SQUAD_CLAUDE_CACHE_1H=1` switches back).
- B. The harness tells the bridge where the stable text ends (today `Prefixes` learns it from the second call): at most US$0.07. About a day. Revisit after a Sonnet run.
- C. Reorder prompts within roles so stable text comes first: at most US$0.05 beyond B, days of work and the prompts proved again. Qwen already reuses 95 to 99%.
- D. Messages API with the tail left uncached: at most US$0.08 beyond B, plan calls only; needs a new transport and an API key.

**Minor, from the review of calc-haiku-full-15** (2026-12-29): the craft critic scores states no screenshot shows (hover, inset shadow), and that score then ended polish
(`enhancer.cpp`: give it the styles, or bar findings on uncaptured states); the review after plan polish amended the brief without the card that implements it
(`planner_review.cpp`: apply such an amendment only with its card revision). The dark and narrow captures (rows 336 to 338) are not yet proved against a real judge.

## Left from the run-fault classes

Recorded 2026-12-24 and 2026-12-25 with their evidence and the case for and against ([the brief](https://github.com/CraigHutchinson/Sub0Squad/blob/4d4bdec0/docs/sessions/run-fault-classes-2026-12-24.md)); not re-checked
since, so check the code first.

- **Now in the [harness plan](../architecture/harness-plan.md#3-open-faults-by-class)**: one reader of source text (I), silent drops (J, but for unreadable or large screenshots), checks that judged nothing (E).
- **A test that weakens after it earned credit** (`covers:` credit, `intent: guard`, audit `sys-*` tests replaced without comparison).
- **Roles not shown the kit brief or signatures:** the node reviewer and the architect's arbitrate, answer and revise modes; brief errata and binding
  decisions are appended unchecked.
- **Refusals:** fork section workers and `llm_agent` write refusals directly and do not stop on a repeat; several readers stop at the first fault.
- **No form to disagree:** a rewritten card cannot keep the card; a worker cannot dispute a failed gate by finding; a designer division has no "do not divide".
- **Smaller:** enhancement routes a concern to the first plan file it mentions; a design `Check:` line can ask a module for a test of the page another item
  writes; the reset time of a spent subscription limit is not read; finding caps in the plan prompts are not enforced; concerns by an accepted code's author
  only reach the inbox.

## Proofs that need a model (each on the owner's request)

A module-planned run since the planner changes of 2026-12-23; qwen elements E2 to E7 ([qwen-element-tests](../proving/qwen-element-tests.md)); real `iterative`
runs and T0, S0 to S4 ([experiments](../proving/experiments.md)), with planner push-back (GW22) on; a short T0 on `half-written` and `undeclared-member`, a viewer
trace of several turns, and real compiler diagnostics in place of Sub0Canvas's golden fixtures; the scope lever's three levels; the list in [status.md](status.md#2-not-yet-verified-on-a-real-model).

## Programmes with their own briefs

- Phase order and groundwork items: [unified-workflow](../sessions/unified-workflow.md). Loop increments B and C: [loop-core](../architecture/loop-core.md).
- [design-first](../sessions/design-first.md), [verification-shape](../sessions/verification-shape.md), [on-demand-context](../sessions/on-demand-context.md),
  [visual-evidence](../sessions/visual-evidence.md), [delivery assurance](../sessions/generalised-delivery-assurance.md),
  [many writers](../sessions/many-writers-after-backbone.md),
  [multi-engine](../sessions/multi-engine-backbone.md), [portal access](../sessions/portal-access.md),
  [engine registry](../sessions/engine-registry-integration.md), [3D production](../sessions/3d-production/production-roadmap.md).

## Kits (owner, 2026-12-14)

Kits are data over built-in runners ([kit-core.md](../architecture/kit-core.md), [kits and parts](../architecture/kits-and-parts.md)). In order: planning with
kits and parts (per node, reusing work); a terminal app kit (pseudo-terminal, with the OS sandbox and `cpp/library`); more web app kits;
kit versions side by side. External kits and parts need an explicit flag and user-defined trust
([rules](../architecture/tool-box.md#in-house-first-owner-2026-12-14)). Then: [Windows verification](../sessions/windows-verification.md) and the
[kit designer](../architecture/kit-designer.md) follow-ons; the Three.js names in the `es-module` part's `hostCalls` (moving them to `web/3d` alters what `web/app` resolves to, so it needs a replay of the calculator corpus's plans of its own).

**[Kit parts catalogue](../architecture/parts-catalogue.md)**.
Follow the [programme roadmap](../sessions/kit-parts/roadmap.md) for dependencies and end-to-end proof.

- In house, [KP2 plan and consume](../sessions/kit-parts/plan-and-consume.md)
  and [KP3 continue and extend](../sessions/kit-parts/continue-and-extend.md) prove reuse across projects and safe upgrades.
- [KP4 trust and sharing](../sessions/kit-parts/trust-and-sharing.md) can start alongside KP2. It governs
  [KP5 third-party libraries](../sessions/kit-parts/third-party-libraries.md) and
  [KP6 GitHub publication](../sessions/kit-parts/github-publication.md). External operations stay off pending their prerequisites.

**A contrast helper for page tests** (from intervention 355). The drive measures a text's contrast with every translucent layer composited and gives none over an
image or gradient (`controlsAt`, `runner_node.cpp`); a test that wants the number writes its own arithmetic and can drop the alpha. Supply that one measure
from the browser helper, shared with the drive.

**Kit evolution and extension** (owner, 2026-12-24). A kit's rules may not fit a project, so kits must be able to change and to be extended. Today the only
sharing is `parts` (helpers written once, `registry/parts/`); everything else is copied: `web/app@1` and `web/3d@1` have the same `kit.json` fields with 17
of 26 values identical (`facts`, `planBrief`, `judge`, the briefs among them) and identical `roles.json`, and `Plan::amended`'s kit inheritance is a field
copy. Wanted: (1) a kit that extends another kit or a plug-in and overrides briefs, facts, parts, helpers, judge rules and roles instead of copying them,
with the resolved kit still one hashed snapshot; (2) a route from run evidence to a kit change: a contest of a kit fact the owner did not reject becomes a
kit change proposal with its evidence from each run ([requirements layer](../sessions/requirements-layer-2026-12-24.md#kit-origin-items-that-do-not-fit-a-project-owner-addition));
(3) the kit-creation kit (`kit/designer@1`, [kit-designer](../architecture/kit-designer.md)) authoring and proving such changes and extensions (its
fixtures plus the corpus replay of recorded runs). Kit facts stay fixed within a run.

**Sculta as a 3D modelling package for the asset kits** (owner, 2026-12-26). <https://github.com/wrong-nebula/sculta>: a headless engine for agents,
scripted CSG/polyhedral modelling in Rust with a CLI, an MCP server and a WASM/npm package; GLB, STEP, STL and more, with renders and geometric checks.
Evaluate it for `3d/mesh@1` and `web/3d@1`. Settle first: its licence reads GPL-3.0 (run it as a separate tool or bundle it?), the in-house-first and
user-trust rules for external packages, and its release and maintenance state (only its repository page has been read, and its benchmarks are its own).
It models solids and parts, not organic shapes.

**Agent-owned kit selection with ranked suggestions & missing-kit escalation** (owner, 2027-01-02). Like a bug tracker surfacing similar threads before filing,
`triage` should present ranked kit suggestions alongside the compact catalogue rather than locking in a single heuristic guess pre-`frame`. The designer agent
makes the final choice (already partly live at `frame` via `# Available Kits` and `Kit: <id>`) and gains an explicit structured escape hatch
(`Kit: new <family>/<name>` / `missing-kit`) to report that no installed kit fits and either raise an owner request or propose authoring/extending a kit via
`kit/designer@1`.

## Later

- **Polish, ideation & enhancement prompt patterns (owner, 2026-12-26; [issue #16](https://github.com/CraigHutchinson/Sub0Squad/issues/16)):** Phases 1–3 of [polish-enhancement-cycle-design.md](../sessions/polish-enhancement-cycle-design.md) landed in `28b474dc` (decoupled `--polish none|standard|high|max`, Layer 4 active fresh-context craft critic with kit craft rubrics and `REBUILD PERMITTED`, persisted `minor` visual findings, multi-frame `burst` contact sheets + `goto` multi-stage journeys, and 3D `craft` telemetry). Next: a paired A/B `enhance` proof on Emberwake (the Lylat Wars runs used the brief it replaced, so none of them is a baseline).
- **Workflow:** carry a slice's findings, decisions and requirements into the next; guidance that changes behaviour amends the card; concerns on a passing
  attempt are read; disputes of one clause are capped; a reply with no file says so on retry; repeated replies are detected and a retry sees a short pass
  history; an end marker may be implied; the planner triages a node that keeps failing.
- **Plan repair (from `outside_reach`):** a run whose scaffold cannot be built stops and says so. Next: a planner job given the recorded fault (`OutsideReach`:
  files, writers, reason, the gate's located errors) that may change only the scaffold files at fault and add edges; the plan's own checks judge the amended
  plan, it is journalled like `workflowPlanWaits`, the plan-tier `fail` is voided and the held items' gates run again at the same pass. One repair per fault;
  a second meeting of the same fault stops as now. Accepted items whose closure includes a changed file are judged again.
- **A card against its gate (from calc-haiku-full-9):** the worker reported the contradiction on nearly every pass and three planner jobs could not settle it: a
  revision cannot change an item's `files`. Next: let a revision drop a file no other item needs.
- **A concern about accepted work (from calc-haiku-full-10):** a worker said on six passes that `src/app-main.js`, another item's accepted file, was at fault; the
  `answer` job may change only the asker's own card, so it declined twice and the ladder went on. Next: a developer's concern that names a source file of an
  accepted item it depends on, and that the planner declined, disputes that item once per pair (`disputed`, as `reviseTests` does for tests); the asker
  waits, and its draft is judged again at the same pass.
- **A design's extras against the request (from calc-haiku-full-10):** an expansion made the same operator button clear the choice, so dividing twice running
  answers `choose an operator`; no review and no journey does the request's main action twice on one page. Next: a journey that repeats it with new values,
  and a review question whether an expansion changes what the request's own steps do; both are prompt changes, to be proved in paired iterations.
- **Contradicting extras (from calc-haiku-full-11):** one added requirement made the operator buttons one Tab stop, another had a page test tab to every operator.
  The page passed its gate by undoing the first, the validator's tests failed on it, and two repairs moved nothing (4 failures to 4). The plan review had named
  the conflict as a *minor* finding, so no author had to act. To weigh: a repair that cannot fix system tests without breaking accepted item tests is a dispute
  between those tests and goes to their authors; the review rates a contradicting check as blocking (a prompt change: paired model iterations first).
- **Items per module (from calc-haiku-full-10, emberwake-haiku-full-1):** a module estimated under half the divide lever is now built whole
  (`DesignLimits::wholeUnder`); on emberwake's saved design that keeps 4 of 14 divisions from happening (86 modules to 70). Prove it on a real run, and weigh a
  higher floor if modules are still mostly a few hundred tokens. Reviewers also ask for tests of a source's wording (imports, names absent), which the testers'
  own rule forbids.
- **Card examples against their own formula (emberwake-haiku-full-1, `springStep`):** `contradictedExample` compares one call's value across a card's text and
  examples only; nothing evaluates a formula. No sound general check is known.
- **Qwen bridge support for `qwen-image-3.5` (owner, 2026-12-30):** evaluate adding `qwen-image-3.5` to
  `validation/antigravity_sandbox/qwen_bridge.py` for improved text-to-image generation and image-to-text support on the Qwen bridge backend.
  Today `qwen_bridge.py` serves only `qwen4-35b-a3b` on `/v1/chat/completions` (refusing other models and endpoints); adding `qwen-image-3.5`
  would cover multi-model routing, per-model pricing/metering in `Meter` and the shared spend bucket, and the image request/response paths
  needed for asset generation and visual inspection ([E6](../proving/qwen-element-tests.md#e6-visual-inspection-blocked)).
- **Tooling:** `sub0squad metrics`, `--json` on `project wait`, agents raising inbox requests; a portal view for the human-engine inbox; remote portal remainder.
- **Capability:** drive and look at a running app during review; a sandboxed browser distribution; an asset library; the
  [tool box](../architecture/tool-box.md); the [prompt composer](../architecture/prompt-composer.md) (awaits the owner).
- **Hygiene:** `snprintf` into buffers to `std::format`; prompt prose still in code ([inventory](../proving/prompt-remnants-2026-12-21.md)); CI toolchain
  update and a declared compiler floor (owner decision, issue #19); a `test_planner` flake, not reproduced in 25 runs (record the failing check when it
  next happens); code still read by hand lexing or raw regular expressions rather than the syntax tree (`code_names.hpp`): `returnedMembers` in
  `supplied.cpp` skips strings by their quotes (a quote in a regular expression hides a factory's `return`), and the plan's scaffold checks
  (`checkWebScaffoldImports`, `plan_checks.cpp`) find imports, exports and loops by regular expression.
- **Sibling repositories:** Sub0Canvas gaps ([unified-workflow](../sessions/unified-workflow.md), its own `docs/sessions/canvas-front-door.md`);
  `Sub0Platform#1`; `Sub0LlmEngine`, `Sub0Pub` and `Sub0Llm` CI failures.
