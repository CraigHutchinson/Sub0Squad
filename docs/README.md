# Sub0Squad Documentation Index

Organized into focused folders for small (16k-context) workers: every document is self-contained and compact (~1–11 KB). **Read only the folder/doc your task needs.** Reference docs (such as `CLI_REFERENCE.md`) use unique headings and 1-line summaries so Sub0Canvas folding exposes a compact API card with on-demand `READ ... SYMBOL` zoom-in.

Done work lives in `git log`; retired docs live in [ARCHIVE.md](ARCHIVE.md).

## `core/` — Orientation, Rules & State

| Document | Holds |
|---|---|
| [core/PROJECT.md](core/PROJECT.md) | Goals, scope, squad method, codified-platform & folded-API principles |
| [core/RESUME.md](core/RESUME.md) | Current state, top priorities, standing browser-OS request, proving ladder, engine |
| [core/STATUS.md](core/STATUS.md) | Proven tests, **all open owner decisions**, **complete standing rules**, host safety |
| [core/BACKLOG.md](core/BACKLOG.md) | Active open work (Now / Next / Experiments / Later / Sibling repos) |
| [core/DECISIONS.md](core/DECISIONS.md) | Active technical ADRs, `std::format` rule (#25), rename checklist |

## `tooling/` — Focused CLI & Agent Tooling (API Card + Foldable Reference)

| Document | Holds |
|---|---|
| [tooling/CLI_CARD.md](tooling/CLI_CARD.md) | **Compact CLI API card** (~600 tokens) for a CLI agent worker |
| [tooling/CLI_REFERENCE.md](tooling/CLI_REFERENCE.md) | **Foldable CLI reference**: every `sub0squad` command, flag, env var, exit code, engine spec |
| [tooling/TOOL_SURFACE.md](tooling/TOOL_SURFACE.md) | 5-op tool surface design + operator runbook for `validation/tiers/` exercises |
| [tooling/PROMPTS.md](tooling/PROMPTS.md) | 8-term glossary, cache-first prompt ordering, stances, `CONCERN` channel |

## `architecture/` — Codebase Structure & Subsystems

| Document | Holds |
|---|---|
| [architecture/COMPONENTS.md](architecture/COMPONENTS.md) | Layer stack (`Sub0Platform` + L0–L6), downward-only checks, new-unit checklist |
| [architecture/PROCESS_DESIGN.md](architecture/PROCESS_DESIGN.md) | As-built workflows: stages, predicates, mends, gate exit codes, clarify, wizard |
| [architecture/CANVAS.md](architecture/CANVAS.md) | Sub0Canvas integration, `session`/`canvas`/`fork` executors, `READ`, issues layer |
| [architecture/PORTAL_WORK_OVERVIEW.md](architecture/PORTAL_WORK_OVERVIEW.md) | Cross-project work-overview registry, state invariants, slices 3–4 |

## `dev/` — Build, Engine & Operations

| Document | Holds |
|---|---|
| [dev/DEV_SETUP.md](dev/DEV_SETUP.md) | Toolchains, CPM (`CPM_Sub0Canvas_SOURCE`), Basalt engine, test tiers, CI, T0/T1 session |

## `proving/` — Verification, Metrics & Self-Mending

| Document | Holds |
|---|---|
| [proving/EXPERIMENTS.md](proving/EXPERIMENTS.md) | Experimental method, clean-slate invariant, Issue #7 case, campaign tools, queue E1–E10 |
| [proving/BLOCK_PROVING_GROUNDS.md](proving/BLOCK_PROVING_GROUNDS.md) | Blocks 0–12, T0–T5 tiers, T0 DAG layers, `t0_sandbox.py` runbook, release gate |
| [proving/SCENARIOS.md](proving/SCENARIOS.md) | `sub0squad scenario` 6×3 fixture matrix & Wilson bar |
| [proving/METRICS.md](proving/METRICS.md) | Engine tick model, 5-level KPIs, Craft Score, fork rule, unbuilt instrumentation |
| [proving/INTERVENTIONS.md](proving/INTERVENTIONS.md) | Self-mending rule, built mends/diagnostics, open/unverified rows (next row: `107`) |

## `sessions/` & `requests/` — Active Briefs & Reference

| Document | Holds |
|---|---|
| [sessions/README.md](sessions/README.md) | Index of 13 active follow-up session briefs |
| [requests/browser-os.txt](requests/browser-os.txt) | Verbatim standing example request |
| [ARCHIVE.md](ARCHIVE.md) | Retired documents and historical sections, by git permalink |
