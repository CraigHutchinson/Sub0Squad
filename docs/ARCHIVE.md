# Archive: Retired Documents by Permalink

Retired and superseded documents are removed from the live tree so small (16k-context) agents stay focused on current truth. Git preserves every file verbatim; code comments citing retired documents or old section numbers resolve via the permalinks below.

## 2026-12-11 Consolidation (commit [`9902b38`](https://github.com/CraigHutchinson/Sub0Squad/tree/9902b38/docs))

Consolidated 44 docs (~1.09 MB) into a compact 16k-friendly set. All retired files and historical logs/tables from trimmed docs remain at commit `9902b38`:

| Retired Document | What it was | Where live content went |
|---|---|---|
| [CLEAN_SLATE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/CLEAN_SLATE.md) | Clean-slate principle, Nov 15 probes, JSON plan format | [EXPERIMENTS.md](EXPERIMENTS.md) (principle + Issue #7) |
| [CONTEXT_AND_PLANNING.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/CONTEXT_AND_PLANNING.md) | Pre-design context levels L0–L5, failure classes P1–P6 | [PROMPTS.md](PROMPTS.md), [EXPERIMENTS.md](EXPERIMENTS.md), [sessions/unified-workflow.md](sessions/unified-workflow.md) |
| [LAYERED_DOCUMENT.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/LAYERED_DOCUMENT.md) | Slice 1–2 issues-layer build logs & Nov 17–18 A/B tables | [CANVAS.md](CANVAS.md) (switches & v0.5.0 format); Sub0Canvas `docs/LAYERED_DOCUMENT.md` |
| [T0_ITERATIVE_SANDBOX.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/T0_ITERATIVE_SANDBOX.md) | `t0_sandbox.py`, Nov 18 Q8_0 hardware logs, `t0_tools.py` | [BLOCK_PROVING_GROUNDS.md](BLOCK_PROVING_GROUNDS.md) (`t0_sandbox.py`), [TOOL_SURFACE.md](TOOL_SURFACE.md) (`t0_tools.py`) |
| [T0_LAYERS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/T0_LAYERS.md) | T0 30-node DAG design + Nov 18–20 experiment logs | [BLOCK_PROVING_GROUNDS.md](BLOCK_PROVING_GROUNDS.md) (DAG model & flags) |
| [TOOL_EXERCISES.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/TOOL_EXERCISES.md) | Tool-call exercise runbook | [TOOL_SURFACE.md](TOOL_SURFACE.md) |
| [sessions/generic-harness.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/generic-harness.md) | Topic inventory, daemon workflow mistakes, T0 ceiling | [sessions/unified-workflow.md](sessions/unified-workflow.md) |
| [sessions/living-delivery.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/living-delivery.md) | Fault classes, deficiencies, salvage, micro-delegation ladder | [sessions/unified-workflow.md](sessions/unified-workflow.md) |
| [sessions/plan-decomposition.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/plan-decomposition.md) | Plan limits inventory, consolidation harness, shootout design | [sessions/unified-workflow.md](sessions/unified-workflow.md) |
| [sessions/engine-capacity-discovery.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/engine-capacity-discovery.md) | `/slots` capacity discovery reconciliation | [sessions/unified-workflow.md](sessions/unified-workflow.md) (U1) |
| [sessions/section-write-claims.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/section-write-claims.md) | Per-section write claims design + Opus corrections | [sessions/many-writers-after-backbone.md](sessions/many-writers-after-backbone.md) (K2) |
| [sessions/contradicting-suites.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/contradicting-suites.md) | Static contradicting-suites check + Opus corrections | [sessions/design-first.md](sessions/design-first.md) (D5) |
| [sessions/platform-unification.md](https://github.com/CraigHutchinson/Sub0Squad/blob/9902b38/docs/sessions/platform-unification.md) | Cross-repo Sub0Platform migration (Squad side done 2026-11-19) | `Sub0Platform#1`; `campaign.py` memory guard in [BACKLOG.md](BACKLOG.md) |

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
| [DESIGN.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/DESIGN.md) | Original design (2026-11-09) | [COMPONENTS.md](COMPONENTS.md), [PROCESS_DESIGN.md](PROCESS_DESIGN.md) |
| [M1_PLAN.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/M1_PLAN.md), [PLAN_REVIEW.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/PLAN_REVIEW.md) | M1 plan & review (done) | — |
| [ROADMAP.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/ROADMAP.md) | Milestones M0–M7 | [STATUS.md](STATUS.md), [BACKLOG.md](BACKLOG.md) |
| [HANDOFF.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/HANDOFF.md), [NEXT_SESSION_PROMPT.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/NEXT_SESSION_PROMPT.md) | Early handoffs | [STATUS.md](STATUS.md) |
| [ITERATION_BRIEF.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/ITERATION_BRIEF.md), [ITERATION_PROGRESS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/ITERATION_PROGRESS.md) | Fable iteration brief & log | [STATUS.md](STATUS.md), [BACKLOG.md](BACKLOG.md) |
| [WORK_GRAPH.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/WORK_GRAPH.md), [DESIGN_AUDIT.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/DESIGN_AUDIT.md), [OPTIMIZATION.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/OPTIMIZATION.md), [FEEDBACK_LOOPS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/FEEDBACK_LOOPS.md) | Early workflow/ladder/feedback designs | [PROCESS_DESIGN.md](PROCESS_DESIGN.md), [BACKLOG.md](BACKLOG.md) |
| [SQUAD_UX_AND_HARNESS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/SQUAD_UX_AND_HARNESS.md), [RUNNING_PROJECTS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/RUNNING_PROJECTS.md) | Early UX & running-projects docs | [README.md](../README.md), [EXPERIMENTS.md](EXPERIMENTS.md) |
| [BUILDING_BLOCKS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/BUILDING_BLOCKS.md), [PROVING_GROUND.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/PROVING_GROUND.md), [CAMPAIGN.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/CAMPAIGN.md), [WORKER_PROBE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/WORKER_PROBE.md) | Early proving grounds, campaign, Haiku probe | [BLOCK_PROVING_GROUNDS.md](BLOCK_PROVING_GROUNDS.md), [EXPERIMENTS.md](EXPERIMENTS.md) |
| [KNOWLEDGE_STORE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/KNOWLEDGE_STORE.md), [KNOWLEDGE_STORE_SCOPE.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/KNOWLEDGE_STORE_SCOPE.md) | Larger sandbox project (design only) | [BACKLOG.md](BACKLOG.md) |
| [PROMPT_REVIEW.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/PROMPT_REVIEW.md), [PLAN_FORMAT.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/PLAN_FORMAT.md), [FOLDED_VIEWS.md](https://github.com/CraigHutchinson/Sub0Squad/blob/96a17c925fb82feff086fc5106bc0a79915be3e8/docs/FOLDED_VIEWS.md) | Prompt costs, plan format, folded views | [PROMPTS.md](PROMPTS.md), [CANVAS.md](CANVAS.md) |
| [RESUME.md (2026-11-20)](https://github.com/CraigHutchinson/Sub0Squad/blob/f1103529d20626081ff88f47ca5582f93040e52f/docs/RESUME.md), [PLATFORM.md](https://github.com/CraigHutchinson/Sub0Squad/blob/f1b3e47a8a054265e695de692827b86a03472968/docs/PLATFORM.md), [sessions/layered-document.md](https://github.com/CraigHutchinson/Sub0Squad/blob/f1b3e47a8a054265e695de692827b86a03472968/docs/sessions/layered-document.md), [sessions/portal-work-overview.md](https://github.com/CraigHutchinson/Sub0Squad/blob/f1b3e47a8a054265e695de692827b86a03472968/docs/sessions/portal-work-overview.md) | Older resume, pre-Sub0Platform OS layer, closed briefs | [RESUME.md](RESUME.md), `Sub0Platform`, [CANVAS.md](CANVAS.md), [PORTAL_WORK_OVERVIEW.md](PORTAL_WORK_OVERVIEW.md) |

Earlier still: tag `parked-v1` holds the version parked on 2026-11-12 before the Fable iteration.
