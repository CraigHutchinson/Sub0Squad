# Archive: Retired Documents by Permalink

Retired and superseded documents are removed from the live tree so small (16k-context) agents stay focused on current truth. Git preserves every file verbatim; code comments citing retired documents or old section numbers resolve via the permalinks below.

## Renamed, Still Live

Pre-consolidation flat names (all formerly directly under `docs/`) whose content is still live; cite the current path. `test_cli_docs` fails on an unqualified flat citation.

| Was | Now |
|---|---|
| `ARCHIVE.md` | [archive.md](archive.md) |
| `BACKLOG.md`, `DECISIONS.md`, `STATUS.md` | [core/backlog.md](core/backlog.md), [core/decisions.md](core/decisions.md), [core/status.md](core/status.md) |
| `CANVAS.md`, `COMPONENTS.md`, `PLATFORM.md`, `PORTAL_WORK_OVERVIEW.md`, `PROCESS_DESIGN.md`, `SANDBOX.md`, `PLAN_FORMAT.md` | [architecture/canvas.md](architecture/canvas.md), [architecture/components.md](architecture/components.md) (incl. the Sub0Platform layer rule), [architecture/portal-work-overview.md](architecture/portal-work-overview.md), [architecture/process-design.md](architecture/process-design.md) |
| `DEV_SETUP.md` | [dev/dev-setup.md](dev/dev-setup.md) |
| `BLOCK_PROVING_GROUNDS.md`, `CLEAN_SLATE.md`, `EXPERIMENTS.md`, `INTERVENTIONS.md`, `METRICS.md`, `SCENARIOS.md`, `T0_LAYERS.md` | [proving/block-proving-grounds.md](proving/block-proving-grounds.md), [proving/experiments.md](proving/experiments.md), [proving/interventions.md](proving/interventions.md), [proving/metrics.md](proving/metrics.md), [proving/scenarios.md](proving/scenarios.md) |
| `PROMPTS.md`, `TOOL_SURFACE.md`, `T0_ITERATIVE_SANDBOX.md` (tool-use probe) | [tooling/prompts.md](tooling/prompts.md), [tooling/tool-surface.md](tooling/tool-surface.md) |

## Closed Briefs, 2026-12-27 (at [`0cd50da2`](https://github.com/CraigHutchinson/Sub0Squad/tree/0cd50da2/docs/sessions))

| Brief | Outcome | Where live content went |
|---|---|---|
| [sessions/canvas-planning-layers.md](https://github.com/CraigHutchinson/Sub0Squad/blob/0cd50da2/docs/sessions/canvas-planning-layers.md) | Built: planning artefacts as items, plan findings with a lifecycle on the `issues` layer, `project bundle` | [core/status.md](core/status.md) |
| [sessions/canvas-front-door.md](https://github.com/CraigHutchinson/Sub0Squad/blob/0cd50da2/docs/sessions/canvas-front-door.md) | Built (F1 to F5) | Owner decisions: [core/decisions.md](core/decisions.md) (19); the shell's own work: Sub0Canvas `docs/sessions/canvas-front-door.md` |
| [sessions/canvas-backbone-adoption.md](https://github.com/CraigHutchinson/Sub0Squad/blob/0cd50da2/docs/sessions/canvas-backbone-adoption.md) | Built but for what the backlog holds; the journal's move to Sub0Fabric dropped | [core/backlog.md](core/backlog.md) (row 13, proofs that need a model), [core/decisions.md](core/decisions.md) (20) |
| [sessions/canvas-file-path-audit-2026-12-24.md](https://github.com/CraigHutchinson/Sub0Squad/blob/76613b35/docs/sessions/canvas-file-path-audit-2026-12-24.md) | Built: the run's artefacts as items with one writer and one reader | [core/status.md](core/status.md); what stays a file: `run_artefacts.hpp`; what is left: [core/backlog.md](core/backlog.md) (row 12) |

## 2026-12-11 Consolidation (commit [`9902b38`](https://github.com/CraigHutchinson/Sub0Squad/tree/9902b38/docs))

Consolidated 44 flat docs (~1.09 MB) into focused folders (`core/`, `architecture/`, `tooling/`, `dev/`, `proving/`, `sessions/`). All retired files and historical logs/tables from trimmed docs remain at commit `9902b38`:

| Retired Document | What it was | Where live content went |
|---|---|---|
| [CLEAN_SLATE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/CLEAN_SLATE.md) | Clean-slate principle, Nov 15 probes, JSON plan format | [proving/experiments.md](proving/experiments.md) (principle + Issue #7) |
| [CONTEXT_AND_PLANNING.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/CONTEXT_AND_PLANNING.md) | Pre-design context levels L0–L5, failure classes P1–P6 | [tooling/prompts.md](tooling/prompts.md), [proving/experiments.md](proving/experiments.md), [sessions/unified-workflow.md](sessions/unified-workflow.md) |
| [LAYERED_DOCUMENT.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/LAYERED_DOCUMENT.md) | Slice 1–2 issues-layer build logs & Nov 17–18 A/B tables | [architecture/canvas.md](architecture/canvas.md) (switches & `layered-doc-1`); Sub0Canvas `docs/LAYERED_DOCUMENT.md` |
| [T0_ITERATIVE_SANDBOX.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/T0_ITERATIVE_SANDBOX.md) | `t0_sandbox.py`, Nov 18 Q8_0 hardware logs, `t0_tools.py` | [proving/block-proving-grounds.md](proving/block-proving-grounds.md) (`t0_sandbox.py`), [tooling/tool-surface.md](tooling/tool-surface.md) (`t0_tools.py`) |
| [T0_LAYERS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/T0_LAYERS.md) | T0 30-node DAG design + Nov 18–20 experiment logs | [proving/block-proving-grounds.md](proving/block-proving-grounds.md) (DAG model & flags) |
| [TOOL_EXERCISES.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/TOOL_EXERCISES.md) | Tool-call exercise runbook | [tooling/tool-surface.md](tooling/tool-surface.md) |
| [sessions/generic-harness.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/generic-harness.md) | Topic inventory, daemon workflow mistakes, T0 ceiling | [sessions/unified-workflow.md](sessions/unified-workflow.md) |
| [sessions/living-delivery.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/living-delivery.md) | Fault classes, deficiencies, salvage, micro-delegation ladder | [sessions/unified-workflow.md](sessions/unified-workflow.md) |
| [sessions/plan-decomposition.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/plan-decomposition.md) | Plan limits inventory, consolidation harness, shootout design | [sessions/unified-workflow.md](sessions/unified-workflow.md) |
| [sessions/engine-capacity-discovery.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/engine-capacity-discovery.md) | `/slots` capacity discovery reconciliation | [sessions/unified-workflow.md](sessions/unified-workflow.md) (U1) |
| [sessions/section-write-claims.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/section-write-claims.md) | Per-section write claims design + Opus corrections | [sessions/many-writers-after-backbone.md](sessions/many-writers-after-backbone.md) (K2) |
| [sessions/contradicting-suites.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/contradicting-suites.md) | Static contradicting-suites check + Opus corrections | [sessions/design-first.md](sessions/design-first.md) (D5) |
| [sessions/platform-unification.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/platform-unification.md) | Cross-repo Sub0Platform migration (Squad side done 2026-11-19) | `Sub0Platform#1`; `campaign.py` memory guard in [core/backlog.md](core/backlog.md) |

**Full pre-consolidation versions of trimmed live docs (at `9902b38`):**
- [PROCESS_DESIGN.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/PROCESS_DESIGN.md) (full Rev 2 / Slice 1 history, §§0–12)
- [INTERVENTIONS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/INTERVENTIONS.md) (complete historical rows 1–106)
- [CANVAS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/CANVAS.md) (run-v8/v9 postmortems)
- [EXPERIMENTS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/EXPERIMENTS.md) (Nov 2026 v8–v12 & Haiku probe logs)
- [BLOCK_PROVING_GROUNDS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/BLOCK_PROVING_GROUNDS.md) (Nov 18–19 T0 experiment logs)
- [sessions/unified-workflow.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/unified-workflow.md) (full 119 KB original design & local1/local2 traces)
- [sessions/canvas-front-door.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/canvas-front-door.md) (Dec 1 code-audit tables & pre-answer draft)
- [sessions/design-first.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/design-first.md) (verbatim quotes & as-built journals)
- [sessions/canvas-reasoning-workflow.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/canvas-reasoning-workflow.md) (Nov 2026 Windows T0 replay & GDB logs)

## 2026-11-16 Consolidation (commit [`96a17c9`](https://github.com/CraigHutchinson/Sub0Squad/tree/96a17c925fb82feff086fc5106bc0a79915be3e8/docs))

| Document | What it was | Where live content went |
|---|---|---|
| [DESIGN.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/DESIGN.md) | Original design (2026-11-09) | [architecture/components.md](architecture/components.md), [architecture/process-design.md](architecture/process-design.md) |
| [M1_PLAN.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/M1_PLAN.md), [PLAN_REVIEW.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/PLAN_REVIEW.md) | M1 plan & review (done) | — |
| [ROADMAP.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/ROADMAP.md) | Milestones M0–M7 | [core/status.md](core/status.md), [core/backlog.md](core/backlog.md) |
| [HANDOFF.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/HANDOFF.md), [NEXT_SESSION_PROMPT.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/NEXT_SESSION_PROMPT.md) | Early handoffs | [core/status.md](core/status.md) |
| [ITERATION_BRIEF.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/ITERATION_BRIEF.md), [ITERATION_PROGRESS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/ITERATION_PROGRESS.md) | Fable iteration brief & log | [core/status.md](core/status.md), [core/backlog.md](core/backlog.md) |
| [WORK_GRAPH.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/WORK_GRAPH.md), [DESIGN_AUDIT.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/DESIGN_AUDIT.md), [OPTIMIZATION.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/OPTIMIZATION.md), [FEEDBACK_LOOPS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/FEEDBACK_LOOPS.md) | Early workflow/ladder/feedback designs | [architecture/process-design.md](architecture/process-design.md), [core/backlog.md](core/backlog.md) |
| [SQUAD_UX_AND_HARNESS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/SQUAD_UX_AND_HARNESS.md), [RUNNING_PROJECTS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/RUNNING_PROJECTS.md) | Early UX & running-projects docs | [README.md](../README.md), [proving/experiments.md](proving/experiments.md) |
| [BUILDING_BLOCKS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/BUILDING_BLOCKS.md), [PROVING_GROUND.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/PROVING_GROUND.md), [CAMPAIGN.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/CAMPAIGN.md), [WORKER_PROBE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/WORKER_PROBE.md) | Early proving grounds, campaign, Haiku probe | [proving/block-proving-grounds.md](proving/block-proving-grounds.md), [proving/experiments.md](proving/experiments.md) |
| [KNOWLEDGE_STORE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/KNOWLEDGE_STORE.md), [KNOWLEDGE_STORE_SCOPE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/KNOWLEDGE_STORE_SCOPE.md) | Larger sandbox project (design only) | [core/backlog.md](core/backlog.md) |
| [PROMPT_REVIEW.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/PROMPT_REVIEW.md), [PLAN_FORMAT.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/PLAN_FORMAT.md), [FOLDED_VIEWS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/FOLDED_VIEWS.md) | Prompt costs, plan format, folded views | [tooling/prompts.md](tooling/prompts.md), [architecture/canvas.md](architecture/canvas.md) |
| [RESUME.md (2026-11-20)](https://github.com/CraigHutchinson/Sub0Squad/blob/f1103529d20626081ff88f47ca5582f93040e52f/docs/RESUME.md), [PLATFORM.md](https://github.com/CraigHutchinson/Sub0Squad/blob/f1b3e47a8a054265e695de692827b86a03472968/docs/PLATFORM.md), [sessions/layered-document.md](https://github.com/CraigHutchinson/Sub0Squad/blob/f1b3e47a8a054265e695de692827b86a03472968/docs/sessions/layered-document.md), [sessions/portal-work-overview.md](https://github.com/CraigHutchinson/Sub0Squad/blob/f1b3e47a8a054265e695de692827b86a03472968/docs/sessions/portal-work-overview.md) | Older resume, pre-Sub0Platform OS layer, closed briefs | [core/resume.md](core/resume.md), `Sub0Platform`, [architecture/canvas.md](architecture/canvas.md), [architecture/portal-work-overview.md](architecture/portal-work-overview.md) |

Earlier still: tag `parked-v1` holds the version parked on 2026-11-12 before the Fable iteration.
