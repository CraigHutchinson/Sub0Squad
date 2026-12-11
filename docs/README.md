# Sub0Squad Documentation Index

Structured for small (16k-context) workers: every document is self-contained and compact (~2–9 KB). **Read only the doc your task needs.** Done work lives in `git log`; retired docs live in [ARCHIVE.md](ARCHIVE.md).

## 1. Orientation & Governance

| Document | Holds |
|---|---|
| [PROJECT.md](PROJECT.md) | Goals, scope, squad method, development principles |
| [RESUME.md](RESUME.md) | Current state, top priorities, standing browser-OS request, proving ladder, engine |
| [STATUS.md](STATUS.md) | Proven tests, **all open owner decisions**, **complete standing rules**, host safety |
| [BACKLOG.md](BACKLOG.md) | Active open work (Now / Next / Experiments / Later / Sibling repos) |

## 2. Build & Architecture

| Document | Holds |
|---|---|
| [DEV_SETUP.md](DEV_SETUP.md) | Toolchains, CPM (`CPM_Sub0Canvas_SOURCE`), Basalt engine, test tiers, CI, T0/T1 session |
| [COMPONENTS.md](COMPONENTS.md) | Layer stack (`Sub0Platform` + L0–L6), downward-only checks, new-unit checklist |
| [DECISIONS.md](DECISIONS.md) | Active technical ADRs, `std::format` rule (#25), rename checklist |
| [PROCESS_DESIGN.md](PROCESS_DESIGN.md) | As-built workflows: stages, predicates, mends, gate exit codes, clarify, wizard |
| [CANVAS.md](CANVAS.md) | Sub0Canvas integration, `session`/`canvas`/`fork` executors, `READ`, issues layer |

## 3. Prompts, Tools & Portal

| Document | Holds |
|---|---|
| [PROMPTS.md](PROMPTS.md) | 8-term glossary, cache-first prompt ordering, stances, `CONCERN` channel |
| [TOOL_SURFACE.md](TOOL_SURFACE.md) | 5-op tool surface design + operator runbook for `validation/tiers/` tool exercises |
| [PORTAL_WORK_OVERVIEW.md](PORTAL_WORK_OVERVIEW.md) | Cross-project work-overview registry, state invariants, slices 3–4 |

## 4. Proving, Metrics & Self-Mending

| Document | Holds |
|---|---|
| [EXPERIMENTS.md](EXPERIMENTS.md) | Experimental method, clean-slate invariant, Issue #7 case, campaign tools, queue E1–E10 |
| [BLOCK_PROVING_GROUNDS.md](BLOCK_PROVING_GROUNDS.md) | Blocks 0–12, T0–T5 tiers, T0 DAG layers, `t0_sandbox.py` runbook, release gate |
| [SCENARIOS.md](SCENARIOS.md) | `sub0squad scenario` 6×3 fixture matrix & Wilson bar |
| [METRICS.md](METRICS.md) | Engine tick model, 5-level KPIs, Craft Score, fork rule, unbuilt instrumentation |
| [INTERVENTIONS.md](INTERVENTIONS.md) | Self-mending rule, built mends/diagnostics, open/unverified rows (next row: `107`) |

## 5. Active Briefs & Reference

| Document | Holds |
|---|---|
| [sessions/README.md](sessions/README.md) | Index of 12 active follow-up session briefs |
| [requests/browser-os.txt](requests/browser-os.txt) | Verbatim standing example request |
| [ARCHIVE.md](ARCHIVE.md) | Retired documents and historical sections, by git permalink |
