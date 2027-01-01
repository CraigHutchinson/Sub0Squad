# Sub0Squad Documentation Index

Organized into focused folders for small (16k-context) workers: every document is self-contained and compact (~1–13 KB; single-session briefs `< 6 KB`). **Read only the folder/doc your task needs.** Reference docs (such as `cli-reference.md`) use unique headings and 1-line summaries so Sub0Canvas folding exposes a compact API card with on-demand `READ ... SYMBOL` zoom-in.

Done work lives in `git log`; retired docs live in [archive.md](archive.md).

## `core/` — Orientation, Rules & State

| Document | Holds |
|---|---|
| [core/project.md](core/project.md) | Goals, scope, squad method, codified-platform & folded-API principles |
| [core/resume.md](core/resume.md) | Current state, top priorities, standing browser-OS request, proving ladder, engine |
| [core/status.md](core/status.md) | Proven tests, **all open owner decisions**, **complete standing rules**, host safety |
| [core/backlog.md](core/backlog.md) | Active open work (Now / Next / Experiments / Later / Sibling repos) |
| [core/decisions.md](core/decisions.md) | Active technical ADRs, `std::format` rule (#25), rename checklist |

## `tooling/` — Focused CLI & Agent Tooling (API Card + Foldable Reference)

| Document | Holds |
|---|---|
| [tooling/cli-card.md](tooling/cli-card.md) | **Compact CLI API card** (~600 tokens) for a CLI agent worker |
| [tooling/cli-reference.md](tooling/cli-reference.md) | **Foldable CLI reference**: every `sub0squad` command, flag, env var, exit code, engine spec |
| [tooling/tool-surface.md](tooling/tool-surface.md) | 5-op tool surface design + operator runbook for `validation/tiers/` exercises |
| [tooling/prompts.md](tooling/prompts.md) | 8-term glossary, cache-first prompt ordering, stances, `CONCERN` channel |
| [tooling/anthropic-dev-polish-prompt.md](tooling/anthropic-dev-polish-prompt.md) | Verbatim Anthropic dev polish/critique reference prompt for polish, ideation & enhancement workflows |

## `architecture/` — Codebase Structure & Subsystems

| Document | Holds |
|---|---|
| [architecture/components.md](architecture/components.md) | Layer stack (`Sub0Platform` + L0–L6), downward-only checks, new-unit checklist |
| [architecture/process-design.md](architecture/process-design.md) | As-built workflows: stages, predicates, mends, gate exit codes, clarify, wizard |
| [architecture/canvas.md](architecture/canvas.md) | Sub0Canvas integration, `session`/`canvas`/`fork` executors, `READ`, issues layer |
| [architecture/portal-work-overview.md](architecture/portal-work-overview.md) | Cross-project work-overview registry, state invariants, slices 3–4 |
| [architecture/multi-engine-backbone.md](architecture/multi-engine-backbone.md) | Unified multi-engine & ladder backbone: P1–P5 feasibility gates, two-axis failover, `engine-adapter-1`, M0–M6 milestones |
| [architecture/tool-box.md](architecture/tool-box.md) | Owner's vision for reuse and the in-house-first rule |
| [architecture/kits-and-parts.md](architecture/kits-and-parts.md) | Kit core review and increments for per-node planning and new deliverables |
| [architecture/parts-catalogue.md](architecture/parts-catalogue.md) | Part contracts, ownership, pinning, refinement and publication. [Six work packages](sessions/kit-parts/roadmap.md) and [approved worker checks](proving/kit-parts.md) |
| [architecture/kit-discovery.md](architecture/kit-discovery.md) | Catalogue discovery for operators and planners, plus proof requirements for visual specialisations |
| [architecture/3d-modelling-kits.md](architecture/3d-modelling-kits.md) | 3D world, mesh, volume and character kit proposals, interchange and preview |
| [architecture/prompt-sources.md](architecture/prompt-sources.md) | Every authored prompt as a file under `registry/prompts/`, the strict Mustache subset that renders it, `prompts list\|show`, and the byte-identity census |
| [architecture/prompt-composer.md](architecture/prompt-composer.md) | Design only: fitting prompts to a context window (awaiting the owner) |
| [proving/prompt-review-e2e-2026-12-21.md](proving/prompt-review-e2e-2026-12-21.md) | Ranked prompt changes against the failures of the end-to-end runs (reviewer proposals, not yet applied) |
| [proving/prompt-remnants-2026-12-21.md](proving/prompt-remnants-2026-12-21.md) | Model-facing text still written in code, and where each prompt file is rendered |
| [proving/lylat-slice-flight.md](proving/lylat-slice-flight.md) | The first proving workstream (flight core): request, fixed review criteria, plan gate, record |
| [proving/slice-review.md](proving/slice-review.md) | Scoring by workstream: the slices, their milestone baselines and how a slice run is compared |
| [proving/lylat-combat-plan-review-2026-12-22.md](proving/lylat-combat-plan-review-2026-12-22.md) | Review of the combat slice's plan: not to be built, and why |
| [proving/session-review-2026-12-22.md](proving/session-review-2026-12-22.md) | Independent review of the session's fixes: findings, themes, extensibility, priorities |
| [proving/calculator-clean-run-bar.md](proving/calculator-clean-run-bar.md) | What a clean end-to-end calculator run must pass: the run, a usage test, hands-on use and review |
| [proving/harness-gap-review-2026-12-22.md](proving/harness-gap-review-2026-12-22.md) | Why no agent found the plan faults: the gaps fixed and those still open |
| [sessions/harness-resilience-2026-12-24.md](sessions/harness-resilience-2026-12-24.md) | Design study: the recurring harness fault classes, the invariants that design them out, and a phased plan |
| [proving/lylat-full-plan-audit-2026-12-22.md](proving/lylat-full-plan-audit-2026-12-22.md) | Independent score of the re-planned whole game: 3.9 against the milestone's 3.2 |
| [proving/lylat-flight-slice-audit-2026-12-22.md](proving/lylat-flight-slice-audit-2026-12-22.md) | Independent score of the flight-slice run against the milestone |
| [sessions/requirements-layer-2026-12-24.md](sessions/requirements-layer-2026-12-24.md) | Design: one requirements layer for product and harness rules, each item with an origin, a standing earned from evidence, contests and a record traceable from the canvas; a phased plan |
| [sessions/visual-evidence.md](sessions/visual-evidence.md) | Design: visual checks with meaning, and a seeing reviewer to keep them honest |
| [sessions/polish-enhancement-cycle-design.md](sessions/polish-enhancement-cycle-design.md) | Approved design: decoupled `--polish` lever, active fresh-context craft critique, kit craft rubrics, burst capture, worst-first enhancement rounds, and honest weakness report |
| [sessions/vertical-slices-roadmap.md](sessions/vertical-slices-roadmap.md) | The next phases: plan feedback, then one reviewed vertical slice at a time |
| [../registry/prompt-index.md](../registry/prompt-index.md) | Purpose, remit and call sites of every prompt file |
| [architecture/kit-core.md](architecture/kit-core.md) | Build design for the kit core: types, gate flow, judgement and the ordered steps |
| [architecture/iterative-workflow.md](architecture/iterative-workflow.md) | Design review of one iterative plan, spike, critique and delegate loop (next major planning session) |
| [architecture/kit-designer.md](architecture/kit-designer.md) | Design of a kit for making kits (Kit-Kit), proof by fixtures, and `unity/project@1` as the first project |
| [architecture/loop-core.md](architecture/loop-core.md) | Build design of the loop and acceptance core: nine steps, increment A of the iterative workflow |
| [architecture/findings.md](architecture/findings.md) | One accountable record for everything raised, phase 1 built (reviews, concerns, disputes, trials, validation): a pure core, types as data, and the replay of calc-haiku-full-17 to 22 |
| [architecture/findings-desk.md](architecture/findings-desk.md) | How every role moves onto the findings core: who does its job today, the desk, router and reply reader, the stages, and each open decision with its options scored and its experiment |
| [architecture/harness-plan.md](architecture/harness-plan.md) | **The index of the current plan**: status of every stage and audit item, open faults by class with the shared module for each, the order, the experiments and the owner's outstanding decisions |
| [architecture/context-access.md](architecture/context-access.md) | How every role can ask the run for what it was not given: one scope (who may see what) and one desk (answer, bound, record, replay), both built, the audit of every role, stages and experiments |
| [architecture/development-evidence.md](architecture/development-evidence.md) | Formal obligation coverage, findings, consequences, dispositions and incremental discipline reviews |
| [architecture/concepts.md](architecture/concepts.md) | **The one home of the model**: containment tree, the three axes (kit, process, executor), the term table with the word to use and the words retired, owns/references, the owner's decisions of 2026-12-16 |
| [architecture/concept-review.md](architecture/concept-review.md) | Review of the concept model: containment tree, node types, kit processes, disciplines, term table and the node-types increment |
| [architecture/legacy-audit.md](architecture/legacy-audit.md) | Audit of legacy readers, fallbacks, redundant switches and the healing processes: verdicts, proving tests, placement and order |

## `dev/` — Build, Engine & Operations

| Document | Holds |
|---|---|
| [dev/dev-setup.md](dev/dev-setup.md) | Toolchains, CPM (`CPM_Sub0Canvas_SOURCE`), test tiers, CI, T0/T1 session |
| [dev/model-providers.md](dev/model-providers.md) | **Unified model providers & bridges runbook**: local `:8092`, Qwen Token Plan `:8096` (primary) & PAYG `:8095` (fallback), Claude `:8193`, Gemini `:8195`, budgets, services |

## `proving/` — Verification, Metrics & Self-Mending

| Document | Holds |
|---|---|
| [proving/experiments.md](proving/experiments.md) | Experimental method, clean-slate invariant, Issue #7 case, campaign tools, queue E1–E10 |
| [proving/prompt-review.md](proving/prompt-review.md) | Review of every prompt and kit text before the Qwen smoke tests: criteria, findings and fixes, new checks, what stays |
| [proving/prompt-question-checks.md](proving/prompt-question-checks.md) | Question-list check of every prompt document (answered/partial/unanswered), preliminary fixes applied, open follow-ups |
| [proving/qwen-smoke.md](proving/qwen-smoke.md) | Synthetic Singapore QwenCloud check and local daily request limits |
| [proving/qwen-element-tests.md](proving/qwen-element-tests.md) | Run recipe and elements E1 to E7 for the hosted Qwen smoke tests: checks, caps, record, harness `scripts/element_run.py`, results CSV |
| [proving/shootout/README.md](proving/shootout/README.md) | **Sub0Canvas MCP & multi-agent shootout**: per-version overview, results CSV, scenarios, runners, method |
| [proving/shootout/runners/codex-cli.md](proving/shootout/runners/codex-cli.md) | Codex Terra Low ledger results, MCP failure accounting, and reproduction commands |
| [proving/shootout/failures.md](proving/shootout/failures.md) | Shootout failure catalogue (`F01`–`F18`) and failure layers; per-scenario history under `proving/shootout/history/` |
| [proving/shootout/profiles.md](proving/shootout/profiles.md) | Shootout prompt profiles (`neutral`, `targeted-text`, `prefold`, ...) and server options, with sample prompts |
| [proving/shootout/method.md](proving/shootout/method.md) | Shootout method: metric definitions, validity, versioning, frontier axes |
| [proving/shootout/iterate.md](proving/shootout/iterate.md) | Loop for ranking, fixing and remeasuring harness faults, with measured iterations |
| [proving/shootout/results/columns.md](proving/shootout/results/columns.md) | `arms.csv` column reference (generated) |
| [proving/shootout/trend.md](proving/shootout/trend.md) | Shootout headline change per cell across versions (generated) |
| [proving/shootout/overview/0.6.4.md](proving/shootout/overview/0.6.4.md) | Sub0Canvas 0.6.4 suite results (generated) |
| [proving/shootout/overview/0.6.3.md](proving/shootout/overview/0.6.3.md) | Shootout overview of one Sub0Canvas version; `0.6.2.md` and `0.5.0.md` are the archived ones (generated) |
| [proving/shootout/history/order-ledger.md](proving/shootout/history/order-ledger.md) | Every arm of the order-ledger scenario in date order; `history/report-pipeline.md` for report-pipeline (generated) |
| [proving/shootout/failures-layers.md](proving/shootout/failures-layers.md) | Failure layers from the Antigravity iteration rounds |
| [proving/shootout/scenarios/order-ledger.md](proving/shootout/scenarios/order-ledger.md) | Shootout scenario pages: `scenarios/report-pipeline.md`, `scenarios/helper-composition.md`, `scenarios/text-toolkit.md`, `scenarios/cart-pricing-js.md`, `scenarios/planned.md` |
| [proving/shootout/runners/claude-code.md](proving/shootout/runners/claude-code.md) | Shootout runner pages: `runners/antigravity.md`, `runners/local-8092.md`, plus Codex above |
| [proving/block-proving-grounds.md](proving/block-proving-grounds.md) | Blocks 0–12, T0–T5 tiers, T0 DAG layers, `t0_sandbox.py` runbook, release gate |
| [proving/scenarios.md](proving/scenarios.md) | `sub0squad scenario` 6×3 fixture matrix & Wilson bar |
| [proving/metrics.md](proving/metrics.md) | Engine tick model, 5-level KPIs, Craft Score, fork rule, unbuilt instrumentation |
| [proving/shift-left-failure-review.md](proving/shift-left-failure-review.md) | Targeted shift-left failure evidence, context sizing and recovery priorities |
| [proving/lylat-product-review.md](proving/lylat-product-review.md) | Independent browser product review, diagnostic wiring repairs, and harness validation priorities |
| [proving/lylat-iteration-target.md](proving/lylat-iteration-target.md) | Hand-repaired vertical slice of the run-2 product, remaining gaps, and the checks squad results are reviewed against |
| [proving/lylat-milestone-audit.md](proving/lylat-milestone-audit.md) | Milestone audit of the lylat run-2 end to end: playtest matrix, defect catalogue, review-pass coverage, planner consistency check and scores |
| [proving/g1-delivery-assurance-process.md](proving/g1-delivery-assurance-process.md) | How the generalised delivery-assurance work is run: phase definitions, isolated repeatable reviews (`validation/g1_review.py`), gates and state |
| [proving/interventions.md](proving/interventions.md) | Self-mending rule, built mends/diagnostics, open/unverified rows |

## `sessions/` & `requests/` — Active Briefs & Reference

| Document | Holds |
|---|---|
| [sessions/README.md](sessions/README.md) | Index of active follow-up session briefs |
| [requests/README.md](requests/README.md) | Prompt index, starter specs (`calculator-*.txt`, [browser-os.txt](requests/browser-os.txt)), and `plans/*.plan.json` |
| [archive.md](archive.md) | Retired documents and historical sections, by git permalink |
